#include "board.h"

/* Order = stock key table at 0x0801AC28. */
const key_def_t board_keys[NUM_KEYS] = {
    {GPIOA, 5, "PA5"}, {GPIOA, 15, "PA15"}, {GPIOB, 9, "PB9"}, {GPIOC, 12, "PC12"}, {GPIOC, 13, "PC13"},
    {GPIOD, 2, "PD2"}, {GPIOD, 6, "PD6"}, {GPIOE, 0, "PE0"}, {GPIOE, 1, "PE1"}, {GPIOE, 4, "PE4"},
    {GPIOE, 5, "PE5"}, {GPIOE, 6, "PE6"}, {GPIOE, 2, "PE2"},
};

void gpio_mode(uint32_t port, unsigned pin, uint32_t cfg) {
    volatile uint32_t *r = pin < 8 ? &GPIO_CFGLR(port) : &GPIO_CFGHR(port);
    unsigned sh = (pin & 7) * 4;
    *r = (*r & ~(0xFu << sh)) | (cfg << sh);
}

void power_hold_early(void) {
    CRM_APB2EN |= (1u << 0) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6);   /* IOMUX, GPIOA..E */
    CRM_APB1EN |= (1u << 27) | (1u << 28);          /* BPR, PWC */
    PWC_CTRL |= 1u << 8;                            /* backup domain writable */
    CRM_BPDC &= ~5u;                                /* 32 kHz oscillator off: PC14/PC15 are plain pins (as stock) */
    PWC_CTRL &= ~(1u << 8);
    GPIO_SCR(PWR_HOLD_PORT) = 1u << PWR_HOLD_PIN;
    gpio_mode(PWR_HOLD_PORT, PWR_HOLD_PIN, CFG_OUT_PP);
}

uint32_t SystemCoreClock = 8000000;
int clock_from_hext;
static uint32_t pclk2 = 8000000;
static volatile uint32_t g_ms;
volatile uint32_t key_inject_mask, key_inject_end;   /* keys held for the monitor's "key" command */

__attribute__((weak)) void board_tick(uint32_t ms) { (void)ms; }
void SysTick_Handler(void) { g_ms++; board_tick(g_ms); }
uint32_t millis(void) { return g_ms; }

void delay_ms(uint32_t ms) {
    uint32_t t0 = g_ms;
    while (g_ms - t0 < ms) WDT_CMD = 0xAAAA;
}

/* Stock values: 8 MHz crystal x30 = 240 MHz, APB1 and APB2 at 120 MHz. */
static void clock_init(void) {
    CRM_CTRL |= 1;
    while (!(CRM_CTRL & 2)) { }
    CRM_CFG &= ~3u;
    while (CRM_CFG & 0xC) { }
    CRM_CTRL &= 0xFEF2FFFFu;
    CRM_CFG &= 0xE8FF000Cu;
    CRM_CFG &= 0x1700FFFFu;
    CRM_MISC1 &= 0xFEFEFF00u;
    CRM_CLKINT = 0x009F0000;

    CRM_CTRL |= 1u << 16;                                 /* crystal on */
    for (uint32_t t = 0; !(CRM_CTRL & (1u << 17)); t++)
        if (t > 400000) return;                           /* no crystal: stay on the internal 8 MHz */
    CRM_CFG = (CRM_CFG & ~(7u << 11)) | (4u << 11);       /* APB2 / 2 */
    CRM_CFG = (CRM_CFG & ~(7u << 8)) | (4u << 8);         /* APB1 / 2 */
    CRM_CFG = (CRM_CFG & 0x1FC0FFFFu) | 0xA0350000u;      /* PLL from the crystal, x30, range > 72 MHz */
    CRM_CTRL |= 1u << 24;
    while (!(CRM_CTRL & (1u << 25))) { }
    CRM_MISC3 |= 0x30;                                    /* auto step for the switch to 240 MHz */
    CRM_CFG = (CRM_CFG & ~3u) | 2;
    while ((CRM_CFG & 0xC) != 8) { }
    CRM_MISC3 &= ~0x30u;
    SystemCoreClock = 240000000;
    pclk2 = 120000000;
    clock_from_hext = 1;
}

void board_init(void) {
    __asm volatile ("cpsid i");
    SYST_CSR = 0;
    for (int i = 0; i < 8; i++) { NVIC_ICER(i) = 0xFFFFFFFFu; NVIC_ICPR(i) = 0xFFFFFFFFu; }
    /* Below the scope's capture and trigger (1) and counter (2): meter link, SysTick, USB (20). */
    REG8(0xE000E400u + IRQ_USART1) = 4u << 4; REG8(0xE000ED23u) = 5u << 4; REG8(0xE000E400u + 20u) = 6u << 4;
    REG32(0xE000ED04) = (1u << 27) | (1u << 25);          /* clear pending PendSV and SysTick */
    SCB_VTOR = 0x08001000;
    clock_init();
    SYST_RVR = SystemCoreClock / 1000 - 1;
    SYST_CVR = 0;
    SYST_CSR = 7;
    __asm volatile ("cpsie i");

    /* Watchdog, as the stock firmware runs one: about 6 s (40 kHz / 64, 4095 counts). A hang then resets
       the MCU instead of leaving the device on with dead keys; a reset also lets go of the power hold. */
    WDT_CMD = 0x5555;
    WDT_DIV = 4;
    WDT_RLD = 0xFFF;
    WDT_CMD = 0xAAAA;
    WDT_CMD = 0xCCCC;

    CRM_APB2EN |= (1u << 9) | (1u << 14);                 /* ADC1, USART1 */
    CRM_AHBEN |= 1u << 8;                                 /* XMC */

    /* Output levels of the stock start-up code. */
    GPIO_CLR(GPIOB) = 1u << 11;
    gpio_mode(GPIOB, 11, CFG_OUT_PP);
    /* PC9 supplies the multimeter chip, which needs 2 to 3 s before its first reading. The stock firmware switches it
       on only at the end of the display's set-up, about 0.4 s later: on here at once. */
    GPIO_CLR(GPIOC) = (1u << 4) | (1u << 6) | (1u << 8);
    GPIO_SCR(GPIOC) = (1u << 5) | (1u << 7) | (1u << 9);
    for (unsigned p = 4; p <= 9; p++) gpio_mode(GPIOC, p, CFG_OUT_PP);
    GPIO_CLR(GPIOA) = (1u << 3) | (1u << 6);
    gpio_mode(GPIOA, 3, CFG_OUT_PP);
    gpio_mode(GPIOA, 6, CFG_OUT_PP);
    GPIO_SCR(GPIOB) = 1u << 10;
    gpio_mode(GPIOB, 10, CFG_OUT_PP);
}

void keys_init(void) {
    for (int i = 0; i < NUM_KEYS; i++) {
        if (i == KEY_POWER) { gpio_mode(board_keys[i].port, board_keys[i].pin, CFG_IN_FLOAT); continue; }
        GPIO_SCR(board_keys[i].port) = 1u << board_keys[i].pin;
        gpio_mode(board_keys[i].port, board_keys[i].pin, CFG_IN_PULL);
    }
}

uint32_t keys_read(void) {
    uint32_t m = 0;
    if (key_inject_mask) {
        if ((int32_t)(g_ms - key_inject_end) < 0) m = key_inject_mask; else key_inject_mask = 0;
    }
    for (int i = 0; i < NUM_KEYS; i++) {
        int level = (GPIO_IDT(board_keys[i].port) >> board_keys[i].pin) & 1;
        if (level == (i == KEY_POWER)) m |= 1u << i;
    }
    return m;
}

void backlight(int on) {
    /* Active low: the stock firmware runs PD13 in PWM mode 2, and a larger compare value (more low time) is brighter. */
    if (on) GPIO_CLR(BL_PORT) = 1u << BL_PIN; else GPIO_SCR(BL_PORT) = 1u << BL_PIN;
    gpio_mode(BL_PORT, BL_PIN, CFG_OUT_PP);
}

void power_off(void) {
    GPIO_CLR(PWR_HOLD_PORT) = 1u << PWR_HOLD_PIN;
}

/* ---- the probe terminal: TMR1 channel 1 on PA8 (stock: divider 239, period 999 = 1 kHz, 50 %) ---- */
#define TMR1(o) REG32(0x40012C00u + (o))
void square_out(uint32_t prescaler, uint32_t reload, uint32_t compare) {
    CRM_APB2EN |= 1u << 11;
    TMR1(0x00) = 0;
    TMR1(0x28) = prescaler;
    TMR1(0x2C) = reload;
    TMR1(0x34) = compare;                           /* above the period: always high; 0: always low */
    TMR1(0x18) = 0x68;                              /* PWM mode A, buffered */
    TMR1(0x20) = 1;
    TMR1(0x44) = 1u << 15;                          /* outputs on */
    TMR1(0x24) = 0;
    TMR1(0x14) = 1;
    TMR1(0x10) = 0;
    gpio_mode(GPIOA, 8, CFG_AF_PP);
    TMR1(0x00) = 0x81;
}

void square_off(void) {
    GPIO_CLR(GPIOA) = 1u << 8;                      /* held low: left open, the terminal stays at about 3 V */
    gpio_mode(GPIOA, 8, CFG_OUT_PP);
    if (CRM_APB2EN & 1u << 11) TMR1(0x00) = 0;
}

/* A reset releases every pin and with PC14 the supply, so: interrupts, DMA and the peripherals off, then as from reset. */
void board_restart(void) {
    __asm volatile ("cpsid i");
    SYST_CSR = 0;
    for (int i = 0; i < 8; i++) { NVIC_ICER(i) = 0xFFFFFFFFu; NVIC_ICPR(i) = 0xFFFFFFFFu; }
    for (uint32_t dma = 0x40020000u; dma <= 0x40020400u; dma += 0x400)
        if (CRM_AHBEN >> (dma == 0x40020000u ? 0 : 1) & 1)
            for (uint32_t ch = 0; ch < 7; ch++) REG32(dma + 8 + 20 * ch) = 0;
    REG32(0x4002100C) = (1u << 9) | (1u << 11) | (1u << 13) | (1u << 14) | (1u << 15);       /* ADC1, TMR1, TMR8, USART1, ADC3 */
    REG32(0x40021010) = 0x3Fu | (1u << 14) | (1u << 23) | (1u << 29);                        /* TMR2 to TMR7, SPI2, USB, DAC */
    WDT_CMD = 0xAAAA;
    REG32(0x4002100C) = 0;
    REG32(0x40021010) = 0;
    const uint32_t *v = (const uint32_t *)0x08001000u;
    __asm volatile ("msr msp, %0\n dsb\n isb\n bx %1" :: "r" (v[0]), "r" (v[1]));
    __builtin_unreachable();
}

void batt_adc_init(void) {
    CRM_CFG = (CRM_CFG & ~((3u << 14) | (1u << 28))) | (2u << 14);   /* ADC clock = APB2 / 6 */
    gpio_mode(GPIOA, 1, CFG_ANALOG);
    ADC1_SPT2 |= 7u << 3;                           /* channel 1: longest sample time */
    ADC1_OSQ3 = 1;
    ADC1_CTRL2 = (7u << 17) | (1u << 20) | 1u;      /* software trigger, ADC on */
    delay_ms(2);
    ADC1_CTRL2 |= 1u << 3;
    for (uint32_t t = 0; (ADC1_CTRL2 & (1u << 3)) && t < 1000000; t++) { }
    ADC1_CTRL2 |= 1u << 2;
    for (uint32_t t = 0; (ADC1_CTRL2 & (1u << 2)) && t < 1000000; t++) { }
}

uint16_t batt_adc_read(void) {
    ADC1_STS = 0;
    ADC1_CTRL2 |= 1u << 22;
    for (uint32_t t = 0; !(ADC1_STS & 2u); t++) if (t > 100000) return 0xFFFF;
    return (uint16_t)ADC1_ODT;
}

/* ADC1's internal temperature sensor, channel 16; leaves the sequence on the battery again. */
uint16_t temp_adc_read(void) {
    REG32(0x4001240C) |= 7u << 18;                  /* SPT1: channel 16, longest sample time */
    ADC1_CTRL2 |= 1u << 23;                         /* sensor and reference on */
    ADC1_OSQ3 = 16;
    (void)batt_adc_read();                          /* the first one after the switch */
    uint16_t v = batt_adc_read();
    ADC1_OSQ3 = 1;
    return v;
}

/* ---- USART1 receive ring ---- */
/* 512 bytes hold about 530 ms of the chip's 9600 baud: a main loop held up by a write to the storage chip loses
   nothing. A byte that finds the ring full is dropped and counted with the UART's own overruns, so the reader
   sees the loss (DataAccess resets the framer and reports Overflow) instead of a silent gap. */
#ifndef RING
#define RING 512        /* bytes; a power of two */
#endif
static volatile uint8_t ring_b[RING];
static volatile uint32_t ring_w, ring_r;
volatile uint32_t uart_bytes, uart_overruns;

void USART1_IRQHandler(void) {
    uint32_t s = USART1_STS;
    uint8_t d = (uint8_t)USART1_DT;                 /* reading STS then DT clears the flags */
    if (s & 8u) uart_overruns++;
    if (s & 0x20u) {
        uint32_t w = ring_w;
        uart_bytes++;
        if (w - ring_r >= RING) { uart_overruns++; return; }
        ring_b[w % RING] = d;
        ring_w = w + 1;
    }
}

void uart_init(void) {
    gpio_mode(GPIOA, 10, CFG_IN_FLOAT);             /* RX */
    gpio_mode(GPIOA, 9, CFG_AF_PP);                 /* TX idles high; only the monitor's "t" command sends */
    USART1_BAUDR = pclk2 / 9600;
    USART1_CTRL1 = (1u << 13) | (1u << 3);          /* transmitter only: uart_receive() turns the receiver on */
    NVIC_ISER(IRQ_USART1 / 32) = 1u << (IRQ_USART1 % 32);
}

/* The chip sends about three frames a second whatever the mode: receive only while the multimeter reads them,
   so the ring does not fill and drop bytes in the scope. On, the ring starts empty. */
void uart_receive(int on) {
    if (!on) { USART1_CTRL1 &= ~((1u << 5) | (1u << 2)); return; }
    USART1_CTRL1 &= ~((1u << 5) | (1u << 2));
    ring_r = ring_w;
    (void)USART1_STS; (void)USART1_DT;              /* clears a stale overrun */
    USART1_CTRL1 |= (1u << 5) | (1u << 2);
}

int uart_send(const uint8_t *p, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint32_t t0 = g_ms;
        while (!(USART1_STS & 0x80u)) if (g_ms - t0 > 20) return (int)i;
        USART1_DT = p[i];
    }
    return (int)i;
}

int uart_get(uint8_t *b) {
    uint32_t r = ring_r;
    if (r == ring_w) return 0;
    *b = ring_b[r % RING];
    ring_r = r + 1;                                 /* after the read: the interrupt may then use the slot */
    return 1;
}
