// The multimeter chip's display frames (USART1, 18 bytes, about three a second) as a reading.
#pragma once
#include <stdint.h>

#define DMM_FRAME 18
enum { DMM_AC = 1, DMM_DC = 2, DMM_AUTO = 4, DMM_MANUAL = 8, DMM_HOLD = 16, DMM_REL = 32, DMM_CONT = 64, DMM_DIODE = 128 };

typedef struct {
    char text[8];           // main display as shown: sign, digits, point, "0.L"
    char unit[6];           // "mV", "kOhm", "nF", ...
    char second[12];        // second display with its unit ("49.99Hz"), empty when the chip shows none
    uint8_t flags;
    uint8_t raw[DMM_FRAME];
} dmm_reading_t;

int dmm_checksum_ok(const uint8_t *f);
void dmm_decode(const uint8_t *f, dmm_reading_t *r);    // f: a frame whose checksum is right
// Byte stream -> frames. Returns 1 when `out` holds a new frame.
int dmm_push(uint8_t byte, uint8_t out[DMM_FRAME]);
extern uint32_t dmm_rejected;
