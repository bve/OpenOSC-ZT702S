// OpenOSC includes this STM32 header for the CMSIS intrinsics and the cycle counter. The AT32F403A is a
// Cortex-M4F with the same DSP instructions; its registers are the board drivers' business.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "cmsis_compiler.h"
typedef struct { volatile uint32_t CTRL, CYCCNT; } DWT_Type;
#define DWT ((DWT_Type *)0xE0001000UL)
#define UID_BASE 0x1FFFF7E8UL
extern uint32_t SystemCoreClock;
uint32_t HAL_GetTick(void);
__attribute__((noreturn)) void board_restart(void); // A real reset would let go of the power hold (board.c).
static inline void NVIC_SystemReset(void) { board_restart(); }
#ifdef __cplusplus
}
#endif
