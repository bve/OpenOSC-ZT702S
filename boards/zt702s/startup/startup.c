// Reset, vectors and the C library's low end. Everything here is in part 1 of the image.
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include "board.h"
#include "loader.h"

extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss;
extern char end, _heap_limit;
int main(void);
void __libc_init_array(void);

__attribute__((section(".text.reset"), used))
void Reset_Handler(void) {
    __asm volatile ("cpsid i");                       /* the bootloader may have left interrupts set up */
    power_hold_early();                               /* uses no globals */
    *(volatile uint32_t *)0xE000ED88 |= 0xFu << 20;   /* CPACR: enable the FPU */
    __asm volatile ("dsb\n isb");
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss; ) *dst++ = 0;
    uint32_t *sp;
    __asm volatile ("mov %0, sp" : "=r"(sp));
    for (dst = (uint32_t *)&_heap_limit; dst < sp - 16; ) *dst++ = 0xA5A5A5A5;   /* tools can see how deep it gets */
    board_init();
    loader_run();                                     /* returns once part 2 is in place and verified */
    __libc_init_array();                              /* C++ constructors: some are in part 2's reach */
    main();
    for (;;) { }
}

void _init(void) { }
void _fini(void) { }

/* newlib's heap: between the end of .bss and the stack. */
void *_sbrk(ptrdiff_t n) {
    static char *brk = &end;
    if (brk + n > &_heap_limit) { errno = ENOMEM; return (void *)-1; }
    char *p = brk;
    brk += n;
    return p;
}

/* Any fault or unexpected interrupt: report it and keep the power key working (fault_report, sys.c). */
__attribute__((naked)) void Default_Handler(void) {
    __asm volatile ("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n b fault_report");
}

#define WEAK __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK;
void HardFault_Handler(void) WEAK;
void MemManage_Handler(void) WEAK;
void BusFault_Handler(void) WEAK;
void UsageFault_Handler(void) WEAK;
void SVC_Handler(void) WEAK;
void DebugMon_Handler(void) WEAK;
void PendSV_Handler(void) WEAK;
void SysTick_Handler(void) WEAK;
void USB_LP_IRQHandler(void) WEAK;
void USART1_IRQHandler(void) WEAK;
void EXINT0_IRQHandler(void) WEAK;
void DMA1_Channel2_IRQHandler(void) WEAK;
void EXINT9_5_IRQHandler(void) WEAK;
void TMR8_OVF_IRQHandler(void) WEAK;
void TMR6_IRQHandler(void) WEAK;
void DMA2_Channel3_IRQHandler(void) WEAK;

#pragma GCC diagnostic ignored "-Woverride-init"
/* 16 + 60 entries = 0x130 bytes, the size of the stock table. */
__attribute__((section(".isr_vector"), used))
const void *const vectors[16 + 60] = {
    [0] = &_estack,
    [1] = Reset_Handler,
    [2] = NMI_Handler,
    [3] = HardFault_Handler,
    [4] = MemManage_Handler,
    [5] = BusFault_Handler,
    [6] = UsageFault_Handler,
    [11] = SVC_Handler,
    [12] = DebugMon_Handler,
    [14] = PendSV_Handler,
    [15] = SysTick_Handler,
    [16 ... 16 + 59] = Default_Handler,
    [16 + 6] = EXINT0_IRQHandler,
    [16 + 12] = DMA1_Channel2_IRQHandler,
    [16 + IRQ_USB_LP] = USB_LP_IRQHandler,
    [16 + 23] = EXINT9_5_IRQHandler,
    [16 + IRQ_USART1] = USART1_IRQHandler,
    [16 + 44] = TMR8_OVF_IRQHandler,
    [16 + 54] = TMR6_IRQHandler,
    [16 + 58] = DMA2_Channel3_IRQHandler,
};
