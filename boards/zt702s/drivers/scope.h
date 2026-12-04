// Oscilloscope front end and sampling of the XE-702S: range, coupling, zero line, sample clock, capture.
#pragma once
#include <stdint.h>

#define SCOPE_RANGES 11
#define SCOPE_TIMEBASES 21
#ifndef SCOPE_BUF
#define SCOPE_BUF 24000
#endif

typedef struct {
    const char *label;
    float vdiv;             // volts per division at the probe's 1X
    uint8_t sel, relay;     // amplifier select (PC4, PA3, PA6) and input relay position
    float codes_per_volt;   // measured on the device against its multimeter; 20 and 40 mV: nominal
    float zero;             // ADC code at 0 V with the zero line PWM at ZERO_STEPS
} scope_range_t;

typedef struct {
    const char *label;
    float sdiv;             // seconds per division
    uint32_t ticks;         // 240 MHz timer ticks per sample
    float spd;              // samples per division
    uint8_t scan;           // slow: one screen per capture, drawn while it fills
} scope_tb_t;

extern const scope_range_t scope_ranges[SCOPE_RANGES];
extern const scope_tb_t scope_tbs[SCOPE_TIMEBASES];
extern uint8_t scope_buf[SCOPE_BUF];

void scope_init(void);
void scope_set_range(int i);            // blocks about 30 ms when the relay has to move
void scope_set_coupling(int ac);
void scope_set_zero(int range, float code);   // the ADC code 0 V shall give
float scope_zero_steps(int range, float code);  // the zero line's PWM (of 6000) for that
void scope_set_zero_steps(uint32_t steps);
void scope_set_timebase(int i);
void scope_start(uint32_t n);           // capture n samples into scope_buf
uint32_t scope_progress(void);          // samples captured so far
void scope_backlight(int level);        // 0..3
void scope_backlight_permille(unsigned level); // 0 = off .. 1000; scope_init() first
