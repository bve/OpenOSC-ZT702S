// The AT32F403A registers this layer uses beyond the C drivers' board.h.
#pragma once
extern "C" {
#include "board.h"
}
namespace at32 {
// General purpose and advanced timers (the same offsets as on an STM32F1).
struct Timer {
    volatile uint32_t ctrl1, ctrl2, stctrl, iden, ists, swevt, cm1, cm2, cctrl, cval, div, pr, rpr, c1dt, c2dt, c3dt, c4dt, brk;
};
inline Timer *const tmr2 = reinterpret_cast<Timer *>(0x40000000), *const tmr3 = reinterpret_cast<Timer *>(0x40000400),
             *const tmr4 = reinterpret_cast<Timer *>(0x40000800), *const tmr5 = reinterpret_cast<Timer *>(0x40000C00), *const tmr6 = reinterpret_cast<Timer *>(0x40001000),
             *const tmr8 = reinterpret_cast<Timer *>(0x40013400);
struct DmaChannel { volatile uint32_t ctrl, dtcnt, paddr, maddr; };
inline DmaChannel *const scopeDma = reinterpret_cast<DmaChannel *>(0x4002001C); // DMA1 channel 2.
// Above 24 MS/s four channels take turns, in this order: DMA1 and DMA2 channel 1, DMA1 and DMA2 channel 2.
inline DmaChannel *const scopeLanes[4] = {reinterpret_cast<DmaChannel *>(0x40020008), reinterpret_cast<DmaChannel *>(0x40020408),
                                          scopeDma, reinterpret_cast<DmaChannel *>(0x4002041C)};
constexpr unsigned CountedLane = 2; // scopeDma is the one with the interrupt.
// The flexible request mapping: channel 1 and 2's requests. 0x49 = TMR3 channel 2, 0x58 to 0x5B = TMR5 channels 1 to 4.
inline void dmaRequests(unsigned dma, uint32_t channel1, uint32_t channel2) {
    const uint32_t base = 0x40020000 + 0x400 * dma;
    *reinterpret_cast<volatile uint32_t *>(base + 0xA4) |= 1U << 24;
    auto &select = *reinterpret_cast<volatile uint32_t *>(base + 0xA0);
    select = (select & ~0xFFFFU) | channel2 << 8 | channel1;
}
inline volatile uint32_t &dma2Clear = *reinterpret_cast<volatile uint32_t *>(0x40020404);
inline volatile uint32_t &dmaStatus = *reinterpret_cast<volatile uint32_t *>(0x40020000);
inline volatile uint32_t &dmaClear = *reinterpret_cast<volatile uint32_t *>(0x40020004);
constexpr uint32_t DmaFull = 1U << 5, DmaError = 1U << 7, DmaAll = 0xF0; // Channel 2's flags.
struct Exint { volatile uint32_t inten, evten, rising, falling, swtrg, ists; };
inline Exint *const exint = reinterpret_cast<Exint *>(0x40010400);
inline volatile uint32_t &exintPorts(unsigned line) { return reinterpret_cast<volatile uint32_t *>(0x40010008)[line / 4]; }
enum Irq : unsigned { IrqExint0 = 6, IrqDmaChannel2 = 12, IrqExint9_5 = 23, IrqTmr8Overflow = 44, IrqTmr6 = 54 };
inline void enable(unsigned irq, unsigned priority) {
    *reinterpret_cast<volatile uint8_t *>(0xE000E400 + irq) = uint8_t(priority << 4);
    NVIC_ICPR(irq / 32) = 1U << (irq % 32);
    NVIC_ISER(irq / 32) = 1U << (irq % 32);
}
inline void disable(unsigned irq) {
    NVIC_ICER(irq / 32) = 1U << (irq % 32);
    __asm volatile("dsb\n isb");
}
constexpr uint32_t TimerHz = 240000000; // Every timer: both APB buses run at half the core clock.
} // namespace at32
