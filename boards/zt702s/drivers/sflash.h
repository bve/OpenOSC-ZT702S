#pragma once
#include <stdint.h>

void sflash_init(void);
uint16_t sflash_id(void);                                           // manufacturer << 8 | device (command 0x90)
void sflash_read(uint32_t addr, uint8_t *buf, uint32_t n);
uint8_t sflash_status(void);                                        // status register 1: bit 0 busy, bit 1 write enabled
enum { SF_BUSY = -1, SF_NO_WEL = -2, SF_TIMEOUT = -3 };             // busy before the command, write enable not taken, not finished
int sflash_erase4k(uint32_t addr);                                  // 0 = done
int sflash_program(uint32_t addr, const uint8_t *buf, uint32_t n);  // within one 256-byte page; 0 = done
