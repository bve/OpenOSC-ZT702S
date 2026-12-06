// Register values are those the stock firmware V51 runs with, read from the running device:
// TMR3 clocks the ADC on PA7 and requests one DMA transfer per sample, DMA1 channel 2 copies the ADC's
// eight data pins (GPIOB input register) into RAM, TMR4 makes the zero line (PD12) and backlight (PD13) PWM.
#include "scope.h"
#include "board.h"

#define TMR3 0x40000400u
#define TMR4 0x40000800u
#define T_CTRL1(t)  REG32((t) + 0x00)
#define T_CTRL2(t)  REG32((t) + 0x04)
#define T_STCTRL(t) REG32((t) + 0x08)
#define T_IDEN(t)   REG32((t) + 0x0C)
#define T_ISTS(t)   REG32((t) + 0x10)
#define T_SWEVT(t)  REG32((t) + 0x14)
#define T_CM1(t)    REG32((t) + 0x18)
#define T_CM2(t)    REG32((t) + 0x1C)
#define T_CCTRL(t)  REG32((t) + 0x20)
#define T_CVAL(t)   REG32((t) + 0x24)
#define T_DIV(t)    REG32((t) + 0x28)
#define T_PR(t)     REG32((t) + 0x2C)
#define T_C1DT(t)   REG32((t) + 0x34)
#define T_C2DT(t)   REG32((t) + 0x38)
#define T_C3DT(t)   REG32((t) + 0x3C)

#define DMA1_CLR      REG32(0x40020004)
#define DMA1_C2CTRL   REG32(0x4002001C)
#define DMA1_C2DTCNT  REG32(0x40020020)
#define DMA1_C2PADDR  REG32(0x40020024)
#define DMA1_C2MADDR  REG32(0x40020028)
#define DMA1_SRC_SEL0 REG32(0x400200A0)
#define DMA1_SRC_SEL1 REG32(0x400200A4)
#define IOMUX_REMAP   REG32(0x40010004)

#define PWM_STEPS 6000
#define ZERO_STEPS 3897.0f          /* zero line PWM at which the zero codes below were measured */
#define STEPS_PER_CODE 9.94f        /* 100.6 codes per 1000 steps, the same in every range */

const scope_range_t scope_ranges[SCOPE_RANGES] = {
    {"20mV", 0.02f, 0, 1, 1315.0f, 135.9f},
    {"40mV", 0.04f, 1, 1, 657.5f, 135.0f},
    {"50mV", 0.05f, 6, 1, 536.0f, 134.9f},
    {"100mV", 0.1f, 7, 1, 261.5f, 134.3f},
    {"200mV", 0.2f, 5, 1, 130.6f, 134.2f},
    {"500mV", 0.5f, 3, 0, 52.51f, 137.8f},
    {"1V", 1.0f, 0, 0, 26.06f, 136.0f},
    {"2V", 2.0f, 1, 0, 13.16f, 134.9f},
    {"2.5V", 2.5f, 6, 0, 10.52f, 134.8f},
    {"5V", 5.0f, 7, 0, 5.260f, 134.4f},
    {"10V", 10.0f, 5, 0, 2.636f, 134.1f},
};

/* Up to 50 us the ADC runs at its 24 MS/s; then 600 samples per division, 100 from 10 ms on. */
const scope_tb_t scope_tbs[SCOPE_TIMEBASES] = {
    {"100ns", 100e-9f, 10, 2.4f, 0}, {"250ns", 250e-9f, 10, 6, 0}, {"500ns", 500e-9f, 10, 12, 0},
    {"1us", 1e-6f, 10, 24, 0}, {"2.5us", 2.5e-6f, 10, 60, 0}, {"5us", 5e-6f, 10, 120, 0},
    {"10us", 10e-6f, 10, 240, 0}, {"25us", 25e-6f, 10, 600, 0}, {"50us", 50e-6f, 10, 1200, 0},
    {"100us", 100e-6f, 40, 600, 0}, {"250us", 250e-6f, 100, 600, 0}, {"500us", 500e-6f, 200, 600, 0},
    {"1ms", 1e-3f, 400, 600, 0}, {"2.5ms", 2.5e-3f, 1000, 600, 0}, {"5ms", 5e-3f, 2000, 600, 0},
    {"10ms", 10e-3f, 24000, 100, 0}, {"25ms", 25e-3f, 60000, 100, 0}, {"50ms", 50e-3f, 120000, 100, 1},
    {"100ms", 100e-3f, 240000, 100, 1}, {"250ms", 250e-3f, 600000, 100, 1}, {"500ms", 500e-3f, 1200000, 100, 1},
};

uint8_t scope_buf[SCOPE_BUF];
static int relay_pos = -1;
static uint32_t capture_n;

static void pin(uint32_t port, unsigned n, int level) {
    if (level) GPIO_SCR(port) = 1u << n; else GPIO_CLR(port) = 1u << n;
}

/* Latching relay on the H-bridge PC5..PC8. Idle PC5=1 PC6=0 PC7=1 PC8=0. PC5 low with PC6 high, or PC7 low
   with PC8 high, would short the bridge: each step below keeps clear of both.
   Pause TMR3 (ADC clock) across the 30 ms coil pulse and run a brief 8 MHz burst after release so any
   supply-rail dip from the relay pulse cannot leave the MS9280 latched at a static code at >24 MS/s.
   TMR3's DMA request stays off meanwhile: CaptureDma::start() sets the range before it quiesces, so a rolling
   capture's channel can still be armed here, and the burst's 8 MHz would otherwise write into its ring. */
static void relay(int pos) {
    if (pos == relay_pos) return;
    uint32_t tmr3_iden = T_IDEN(TMR3);
    T_IDEN(TMR3) = 0;
    uint32_t tmr3_ctrl = T_CTRL1(TMR3);
    uint32_t tmr3_div  = T_DIV(TMR3);
    uint32_t tmr3_pr   = T_PR(TMR3);
    uint32_t tmr3_c2   = T_C2DT(TMR3);
    uint32_t tmr3_c3   = T_C3DT(TMR3);
    T_CTRL1(TMR3) = 0;
    if (pos == 0) { pin(GPIOC, 7, 0); pin(GPIOC, 6, 1); }
    else          { pin(GPIOC, 8, 1); pin(GPIOC, 5, 0); }
    delay_ms(30);
    if (pos == 0) { pin(GPIOC, 6, 0); pin(GPIOC, 7, 1); }
    else          { pin(GPIOC, 5, 1); pin(GPIOC, 8, 0); }
    relay_pos = pos;
    delay_ms(2);
    if (tmr3_ctrl & 1u) {
        T_DIV(TMR3) = 0; T_PR(TMR3) = 29; T_C2DT(TMR3) = 15; T_C3DT(TMR3) = 15; /* 8 MHz, 50 % duty */
        T_CVAL(TMR3) = 0; T_SWEVT(TMR3) = 1; T_ISTS(TMR3) = 0;
        T_CTRL1(TMR3) = 1;
        delay_ms(1);
        T_CTRL1(TMR3) = 0;
        T_DIV(TMR3) = tmr3_div; T_PR(TMR3) = tmr3_pr; T_C2DT(TMR3) = tmr3_c2; T_C3DT(TMR3) = tmr3_c3;
        T_CVAL(TMR3) = 0; T_SWEVT(TMR3) = 1; T_ISTS(TMR3) = 0;
        T_CTRL1(TMR3) = tmr3_ctrl;
    }
    T_IDEN(TMR3) = tmr3_iden;
}

void scope_set_range(int i) {
    const scope_range_t *r = &scope_ranges[i];
    pin(GPIOC, 4, r->sel & 1); pin(GPIOA, 3, r->sel & 2); pin(GPIOA, 6, r->sel & 4);
    relay(r->relay);
}

void scope_set_coupling(int ac) { pin(GPIOB, 10, !ac); }

float scope_zero_steps(int range, float code) { return ZERO_STEPS + (code - scope_ranges[range].zero) * STEPS_PER_CODE; }

void scope_set_zero_steps(uint32_t steps) {
    if (steps > PWM_STEPS - 1) steps = PWM_STEPS - 1;
    T_C1DT(TMR4) = PWM_STEPS - steps;               /* PWM mode B: high from the compare value on */
}

void scope_set_zero(int range, float code) {
    float steps = scope_zero_steps(range, code);
    scope_set_zero_steps(steps < 0 ? 0 : (uint32_t)(steps + 0.5f));
}

void scope_set_timebase(int i) {
    uint32_t ticks = scope_tbs[i].ticks;
    T_CTRL1(TMR3) = 0;
    if (ticks <= 131072) { T_DIV(TMR3) = ticks / 2 - 1; T_PR(TMR3) = 1; T_C2DT(TMR3) = 1; T_C3DT(TMR3) = 1; }
    else { T_DIV(TMR3) = ticks / 100 - 1; T_PR(TMR3) = 99; T_C2DT(TMR3) = 50; T_C3DT(TMR3) = 50; }
    T_CVAL(TMR3) = 0;
    T_SWEVT(TMR3) = 1;              /* takes the divider over */
    T_ISTS(TMR3) = 0;
    T_CTRL1(TMR3) = 1;
}

void scope_start(uint32_t n) {
    if (n > SCOPE_BUF) n = SCOPE_BUF;
    capture_n = n;
    DMA1_C2CTRL = 0x2080;           /* off; high priority, memory address counts up, bytes */
    DMA1_C2DTCNT = n;
    DMA1_C2PADDR = GPIOB + 0x08;
    DMA1_C2MADDR = (uint32_t)scope_buf;
    DMA1_CLR = 0xF0;
    DMA1_C2CTRL = 0x2081;
}

uint32_t scope_progress(void) { return capture_n - (DMA1_C2DTCNT & 0xFFFF); }

void scope_backlight(int level) {
    static const uint16_t lit[4] = {1800, 3000, 4800, 5999};     /* low time of 6000: PD13 low = lit */
    T_C2DT(TMR4) = lit[level & 3];
    gpio_mode(GPIOD, 13, CFG_AF_PP);
}

void scope_backlight_permille(unsigned level) {
    T_C2DT(TMR4) = level ? 600 + level * 54 / 10 : 0;            /* 1 permille still glows; 1000 = always low */
    gpio_mode(GPIOD, 13, CFG_AF_PP);
}

void scope_init(void) {
    CRM_APB1EN |= (1u << 1) | (1u << 2);            /* TMR3, TMR4 */
    CRM_AHBEN |= 1u;                                /* DMA1 */
    for (unsigned p = 0; p < 8; p++) gpio_mode(GPIOB, p, CFG_IN_FLOAT);

    IOMUX_REMAP |= 1u << 12;                        /* TMR4 on PD12..PD15 */
    T_CTRL1(TMR4) = 0;
    T_DIV(TMR4) = 1; T_PR(TMR4) = PWM_STEPS - 1;    /* 20 kHz */
    T_CM1(TMR4) = 0x7070;                           /* channels 1 and 2: PWM mode B */
    T_CCTRL(TMR4) = 0x99;
    T_C1DT(TMR4) = PWM_STEPS - (uint32_t)ZERO_STEPS;
    T_C2DT(TMR4) = 3000;
    T_SWEVT(TMR4) = 1;
    T_CTRL1(TMR4) = 1;
    gpio_mode(GPIOD, 12, CFG_AF_PP);

    T_CTRL1(TMR3) = 0;
    T_CTRL2(TMR3) = 0x20;
    T_STCTRL(TMR3) = 0x80;
    T_CM1(TMR3) = 0x7000;                           /* channel 2: PWM mode B = the ADC clock */
    T_CM2(TMR3) = 0x70;
    T_CCTRL(TMR3) = 0x990;
    T_IDEN(TMR3) = 0x400;                           /* DMA request on channel 2's compare */
    gpio_mode(GPIOA, 7, CFG_AF_PP);
    DMA1_SRC_SEL1 |= 1u << 24;                      /* flexible request mapping on */
    DMA1_SRC_SEL0 = (DMA1_SRC_SEL0 & ~0xFF00u) | 0x4900u;   /* channel 2 <- request 0x49 (TMR3 channel 2) */
}
