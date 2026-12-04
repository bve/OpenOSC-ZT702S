// Power off, the way into the bootloader's USB disk, and the fault screen. Part 1 of the image.
#include "board.h"
#include "lcd.h"
#include "loader.h"
#include "mon.h"
#include "usbcdc.h"

void shut_down(const char *why) {
    lcd_text(0, 14, why, C_BLACK, C_RED);
    usbcdc_detach();
    delay_ms(600);
    backlight(0);
    power_off();
    for (;;) WDT_CMD = 0xAAAA;      /* power drops when the key is released */
}

/* What the stock firmware does at 0x080032D8 for its USB disk mode: two words in RAM, then a reset. */
void to_bootloader(void) {
    if (USD_EOPB0 & 1) {            /* the words lie above 96 KiB */
        lcd_text(0, 14, " RAM option is 96K: no hand-over        ", C_BLACK, C_RED);
        return;
    }
    lcd_text(0, 14, " reset into the bootloader's USB disk   ", C_BLACK, C_RED);
    usbcdc_detach();
    delay_ms(600);
    __asm volatile ("cpsid i");
    REG32(BOOT_HANDOVER) = BOOT_MAGIC0;
    REG32(BOOT_HANDOVER + 4) = BOOT_MAGIC1;
    SCB_AIRCR = (SCB_AIRCR & 0x700) | 0x05FA0004;
    for (;;) WDT_CMD = 0xAAAA;
}

/* Reached from Default_Handler with the exception frame. Interrupts are dead here, so time is counted
   in loop passes. Switches off on the power key or on two other keys, each seen released first. */
void fault_report(uint32_t *frame) {
    char b[12];
    if (mon_fault(frame)) return;
    if (lcd_ready) {
        backlight(1);
        int c = lcd_text(0, 14, " FAULT ", C_BLACK, C_RED);
        c = lcd_text(c, 14, fmt_u(b, REG32(0xE000ED04) & 0x1FF, 2), C_BLACK, C_RED);
        c = lcd_text(c, 14, " pc ", C_BLACK, C_RED);
        c = lcd_text(c, 14, fmt_x(b, frame[6], 8), C_BLACK, C_RED);
        lcd_text(c, 14, "  hold POWER = off  ", C_BLACK, C_RED);
    }
    keys_init();
    uint32_t seen_up = 0, held = 0;
    for (;;) {
        WDT_CMD = 0xAAAA;
        for (volatile uint32_t i = SystemCoreClock / 8000; i; i--) { }
        uint32_t k = keys_read();
        seen_up |= ~k;
        k &= seen_up;
        uint32_t others = k & ~(1u << KEY_POWER);
        if ((k & (1u << KEY_POWER)) || (others & (others - 1))) held++; else held = 0;
        if (held > 1500) { backlight(0); power_off(); }
    }
}
