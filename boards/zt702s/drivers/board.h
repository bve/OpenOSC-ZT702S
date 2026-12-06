// XEAST XE-702S (ZOYI ZT-702S) board definitions, AT32F403A. Derived from stock firmware V58 by static
// analysis and measuring; pins, display, keys, power hold and the disk chip are confirmed on the device.
#pragma once
#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG8(a)  (*(volatile uint8_t *)(a))

// ---- CRM (clock & reset) ----
#define CRM_CTRL     REG32(0x40021000)
#define CRM_CFG      REG32(0x40021004)
#define CRM_CLKINT   REG32(0x40021008)
#define CRM_AHBEN    REG32(0x40021014)
#define CRM_APB2EN   REG32(0x40021018)
#define CRM_APB1EN   REG32(0x4002101C)
#define CRM_BPDC     REG32(0x40021020)
#define CRM_MISC1    REG32(0x40021030)
#define CRM_MISC3    REG32(0x40021054)
#define PWC_CTRL     REG32(0x40007000)

#define SYST_CSR     REG32(0xE000E010)
#define SYST_RVR     REG32(0xE000E014)
#define SYST_CVR     REG32(0xE000E018)
#define NVIC_ISER(i) REG32(0xE000E100 + 4 * (i))
#define NVIC_ICER(i) REG32(0xE000E180 + 4 * (i))
#define NVIC_ICPR(i) REG32(0xE000E280 + 4 * (i))
#define SCB_VTOR     REG32(0xE000ED08)
#define SCB_AIRCR    REG32(0xE000ED0C)
#define WDT_CMD      REG32(0x40003000)
#define WDT_DIV      REG32(0x40003004)
#define WDT_RLD      REG32(0x40003008)

// ---- Chip identification and protection state (read only) ----
#define FLASH_USD     REG32(0x4002201C)   // bit 1 = access protection (FAP) on
#define USD_EOPB0     REG16(0x1FFFF810)   // bit 0 clear = 224 KiB RAM (the stock firmware programs 0x00)
#define FLASH_SIZE_KB REG16(0x1FFFF7E0)
#define DEBUG_IDCODE  REG32(0xE0042000)
// The stock firmware (0x080032D8) writes these two words here and resets to get the bootloader's USB disk.
#define BOOT_HANDOVER 0x20037FD0u
#define BOOT_MAGIC0   0xA8C30052u
#define BOOT_MAGIC1   0x760380DEu

// ---- GPIO (STM32F1-style) ----
#define GPIOA 0x40010800u
#define GPIOB 0x40010C00u
#define GPIOC 0x40011000u
#define GPIOD 0x40011400u
#define GPIOE 0x40011800u
#define GPIO_CFGLR(p) REG32((p) + 0x00)
#define GPIO_CFGHR(p) REG32((p) + 0x04)
#define GPIO_IDT(p)   REG32((p) + 0x08)
#define GPIO_SCR(p)   REG32((p) + 0x10)
#define GPIO_CLR(p)   REG32((p) + 0x14)

#define CFG_ANALOG   0x0u
#define CFG_IN_FLOAT 0x4u
#define CFG_IN_PULL  0x8u   // pull direction from the output latch (1 = up)
#define CFG_OUT_PP   0x2u   // strength 2, as the stock firmware uses everywhere
#define CFG_AF_PP    0xAu

// ---- USART1 (multimeter chip link, 9600 8N1) ----
#define USART1_STS   REG32(0x40013800)
#define USART1_DT    REG32(0x40013804)
#define USART1_BAUDR REG32(0x40013808)
#define USART1_CTRL1 REG32(0x4001380C)
#define IRQ_USART1   37
#define IRQ_USB_LP   20

// ---- ADC1 (battery on PA1 = channel 1; stock uses ADC3 on the same pin) ----
#define ADC1_STS   REG32(0x40012400)
#define ADC1_CTRL2 REG32(0x40012408)
#define ADC1_SPT2  REG32(0x40012410)
#define ADC1_OSQ3  REG32(0x40012434)
#define ADC1_ODT   REG32(0x4001244C)

// ---- Pin map ----
#define PWR_HOLD_PORT GPIOC   // PC14 high keeps the supply on; the stock power-off routine pulls it low
#define PWR_HOLD_PIN  14
#define LCD_RST_PORT  GPIOD   // PD3
#define LCD_RST_PIN   3
#define BL_PORT       GPIOD   // PD13, low = lit (TMR4 CH2 PWM in the stock firmware; plain low here)
#define BL_PIN        13

#define NUM_KEYS 13
#define KEY_POWER 12          // PE2, active high, no pull; the other twelve are active low with pull-up
#define KEY_SAVE  11          // PE6, "HOLD SAVE"
// On the case (seen on the device): 0 F1, 1 F2, 10 F3, 3 F4, 5 AUTO RANGE, 11 HOLD SAVE, 4 MODE,
// 6 left, 9 right, 2 up, 8 down, 7 MENU, 12 REL/power.
typedef struct { uint32_t port; uint8_t pin; char name[5]; } key_def_t;
extern const key_def_t board_keys[NUM_KEYS];

extern uint32_t SystemCoreClock;
extern int clock_from_hext;      // 1 = 8 MHz crystal x30, 0 = crystal did not start (8 MHz internal)
void power_hold_early(void);     // first thing after reset
void board_init(void);
uint32_t millis(void);
void delay_ms(uint32_t ms);      // SysTick based, reloads the watchdog
void gpio_mode(uint32_t port, unsigned pin, uint32_t cfg);
void keys_init(void);
uint32_t keys_read(void);        // bit i set = key i pressed
extern volatile uint32_t key_inject_mask, key_inject_end;   // keys the monitor holds down until that time (ms)
void backlight(int on);
void power_off(void);
void square_out(uint32_t prescaler, uint32_t reload, uint32_t compare);   // PA8, the 1 kHz terminal: TMR1 at 240 MHz
void square_off(void);           // PA8 held low
__attribute__((noreturn)) void board_restart(void);   // the program from its start, with the power held
void batt_adc_init(void);
uint16_t batt_adc_read(void);    // raw 12-bit
uint16_t temp_adc_read(void);    // the internal sensor's, raw; after batt_adc_init()
void board_tick(uint32_t ms);    // called by the 1 ms interrupt; weak, empty
void uart_init(void);
void uart_receive(int on);                   // the multimeter chip's frames; on empties the ring
int uart_get(uint8_t *b);                    // 1 = one received byte, oldest first
int uart_send(const uint8_t *p, uint32_t n); // to the multimeter chip; bytes sent
extern volatile uint32_t uart_bytes, uart_overruns;   // overruns: the UART's own and bytes the full ring dropped
