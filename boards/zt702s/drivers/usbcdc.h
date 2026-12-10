#pragma once
#include <stdint.h>

/* USB full-speed serial port (CDC-ACM): EP0 control, EP2 bulk data (0x82 IN / 0x02 OUT), EP3 notify.
   Interrupt driven (IRQ20). */
void usbcdc_init(void);                            /* clocks, peripheral reset, IRQ on, D+ pull-up on */
void usbcdc_detach(void);                          /* D+ pull-up off, IRQ off */
uint32_t usbcdc_frame(void);                       /* the last SOF's frame number, 11 bits */
int usbcdc_host(void);                             /* configured by a host */
int usbcdc_open(void);                             /* configured and the host has the port open (DTR) */
uint32_t usbcdc_read(uint8_t *p, uint32_t max);    /* main context: bytes received */
uint32_t usbcdc_room(void);                        /* free bytes of the send queue, 0 with the port closed */
uint32_t usbcdc_write(const uint8_t *p, uint32_t n, uint32_t wait_ms);   /* main context: bytes queued */
