#pragma once
#include <stdint.h>

/* Text monitor on the USB serial port: one command per line, every answer ends with "ok" or "err ...". */
void mon_line(char *line);                                        /* run one command, without its line end */
void mon_poll(void);                                              /* main loop: run the lines received */
void mon_frame(uint32_t t_ms, const uint8_t *f, int n, int ok);   /* a multimeter frame, for the "u 1" stream */
int mon_fault(uint32_t *frame);                                   /* fault handler: 1 = the monitor caused it, return */

/* main.c */
void shut_down(const char *why);
void to_bootloader(void);
