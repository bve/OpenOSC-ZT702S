// USB serial port for the AT32F403A's full-speed device. Taken from the FNIRSI DSO-510 firmware by
// Jacob Rossel (MIT, see LICENSE-DSO510-MIT.txt): fw/common/usbd.c and fw/core/usb_std.c, with the
// mass-storage interface removed. USB clock: the internal 48 MHz oscillator, trimmed to the host's SOF.
#include "usbcdc.h"
#include "board.h"
#include "bytefifo.h"

/* OpenOSC's ids and strings: PC programs find the instrument by them. */
#define USB_VID 0x0483
#define USB_PID 0x572A
#define UID ((const volatile uint32_t *)0x1FFFF7E8u)

#define USB_BASE   0x40005C00u
#define USB_EPR(n) REG32(USB_BASE + 4u * (n))
#define USB_CNTR   REG32(USB_BASE + 0x40)
#define USB_ISTR   REG32(USB_BASE + 0x44)
#define USB_FNR    REG32(USB_BASE + 0x48)
#define USB_DADDR  REG32(USB_BASE + 0x4C)
#define USB_BTABLE REG32(USB_BASE + 0x50)
#define USB_CFG    REG32(USB_BASE + 0x60)      /* AT32: bit 1 = 1 disables the D+ pull-up */
#define PMA(off)   (*(volatile uint32_t *)(0x40006000u + 2u * (off)))
#define ACC_CTRL1  REG32(0x40015804)
#define ACC_C1     REG32(0x4001580C)
#define ACC_C2     REG32(0x40015810)
#define ACC_C3     REG32(0x40015814)

#define ISTR_CTR   0x8000u
#define ISTR_SUSP  0x0800u
#define ISTR_WKUP  0x1000u
#define ISTR_RESET 0x0400u
#define ISTR_SOF   0x0200u
#define EP_CTR_RX  0x8000u
#define EP_SETUP   0x0800u
#define EP_CTR_TX  0x0080u
#define EP_MASK    0x8F8Fu                      /* non-toggle bits: CTR_RX SETUP TYPE KIND CTR_TX EA */
#define EP_CONTROL 0x0200u
#define EP_KIND    0x0100u                      /* on a bulk endpoint: double-buffered */
#define SW_BUF     0x4000u                      /* DTOG_RX of a double-buffered IN endpoint (RM0008 23.4.3) */
#define EP_INTERRUPT 0x0600u
#define ST_STALL 1u
#define ST_NAK   2u
#define ST_VALID 3u

/* PMA layout (byte offsets): BTABLE 0x00 (entries at 0, 8, 16, 24), then the packet buffers. */
#define EP0_RX 0x40u
#define EP0_TX 0x80u
#define EP1_RX 0xC0u
#define EP2_TX0 0x140u
#define EP2_TX1 0x180u
#define EP3_TX 0x1C0u
#ifndef CDC_TX_SIZE
#define CDC_TX_SIZE 8192u
#endif
#define CDC_RX_SIZE 256u
#define RX64   0x8400u                          /* COUNT_RX: BL_SIZE=1, NUM_BLOCK=1 -> 64 bytes */
#define CNTR_IRQS  0x8400u                      /* CTRM RESETM */
#define USB_IRQ_BIT (1u << 20)                  /* IRQ20: USBFS low priority */

typedef enum { USB_STALL = 0, USB_DATA_IN, USB_STATUS_IN, USB_DATA_OUT } usb_act_t;
typedef struct {
    usb_act_t act;
    const uint8_t *data;
    uint16_t len;
    uint8_t set_address, new_address, configured_changed, clear_halt_ep, dtr_changed;
} usb_resp_t;

static const uint8_t dev_desc[18] = {
    18, 1, 0x00, 0x02, 0x02, 0x02, 0x00, 64,          /* class 2 / subclass 2: Windows loads usbser.sys */
    (uint8_t)USB_VID, (uint8_t)(USB_VID >> 8), (uint8_t)USB_PID, (uint8_t)(USB_PID >> 8),
    0x02, 0x07, 1, 2, 3, 1,                           /* release 7.02: not the ZT703S's two-interface device */
};
static const uint8_t cfg_desc[67] = {
    9, 2, 67, 0, 2, 1, 0, 0x80, 50,                  /* config: 2 interfaces, bus powered 100 mA */
    9, 4, 0, 0, 1, 0x02, 0x02, 0x00, 0,              /* interface 0: CDC comm, protocol 0: not a modem */
    5, 0x24, 0x00, 0x10, 0x01,                       /* CDC header */
    5, 0x24, 0x01, 0x00, 1,                          /* CDC call management: data iface 1 */
    4, 0x24, 0x02, 0x02,                             /* CDC ACM: line coding + control line */
    5, 0x24, 0x06, 0, 1,                             /* CDC union: master 0, slave 1 */
    7, 5, 0x83, 3, 8, 0, 255,                        /* EP 0x83 IN interrupt 8 */
    9, 4, 1, 0, 2, 0x0A, 0, 0, 0,                    /* interface 1: CDC data */
    7, 5, 0x01, 2, 64, 0, 0,                         /* EP 0x01 OUT bulk 64: 0x82 is double-buffered, so IN only */
    7, 5, 0x82, 2, 64, 0, 0,                         /* EP 0x82 IN bulk 64 */
};
static const uint8_t lc0[7] = {0x00, 0xC2, 0x01, 0x00, 0, 0, 8};   /* 115200 8N1 */

#define STR_CHARS 30 /* a string descriptor in one 64-byte control packet */
static struct {
    uint8_t config, dtr;
    uint8_t tmp[2];
    uint8_t str[4][2 + 2 * STR_CHARS];
    uint8_t line_coding[7];
} dev;

/* Everything below except `lock_depth`, `irq_on` and `detached` is owned by the ISR; main context
   touches it only with the USB IRQ masked. cdc_tx is produced by main and consumed by the ISR,
   cdc_rx the other way round. */
static uint8_t inited, pending_addr, addr, irq_on, detached, lock_depth;
static const uint8_t *ctl_ptr;
static uint16_t ctl_left;
static uint8_t ctl_zlp, ctl_out_left;
static uint8_t cdc_tx_mem[CDC_TX_SIZE], cdc_rx_mem[CDC_RX_SIZE];
static bytefifo_t cdc_tx, cdc_rx;
/* EP2 IN is double-buffered: software fills buffer tx2_sw while the USB sends the other, and hands it
   over by toggling SW_BUF once the USB has finished its own (tx2_busy clear). The USB then goes on
   to it at once; the host meets a NAK only while the interrupt hands over the next one. */
static uint8_t tx2_busy, tx2_full, tx2_sw, tx2_zlp, rx2_held, rx2_len, cdc_dtr;
static uint8_t rx2buf[64], tx2buf[64];

static void usb_lock(void) {
    NVIC_ICER(0) = USB_IRQ_BIT;
    __asm volatile ("dsb\n isb" ::: "memory");
    lock_depth++;
}
static void usb_unlock(void) {
    __asm volatile ("" ::: "memory");
    if (--lock_depth == 0 && irq_on) NVIC_ISER(0) = USB_IRQ_BIT;
}

static void ep_set_tx(int n, uint32_t s) { uint32_t v = USB_EPR(n) & (EP_MASK | 0x0030u); v ^= s << 4; USB_EPR(n) = v | 0x8080u; }
static void ep_set_rx(int n, uint32_t s) { uint32_t v = USB_EPR(n) & (EP_MASK | 0x3000u); v ^= s << 12; USB_EPR(n) = v | 0x8080u; }
static void ep_clr_ctr_rx(int n) { USB_EPR(n) = (USB_EPR(n) & EP_MASK & ~EP_CTR_RX) | EP_CTR_TX; }
static void ep_clr_ctr_tx(int n) { USB_EPR(n) = (USB_EPR(n) & EP_MASK & ~EP_CTR_TX) | EP_CTR_RX; }
static void ep_clr_dtog(int n) { uint32_t v = USB_EPR(n); USB_EPR(n) = (v & EP_MASK) | (v & 0x4040u) | 0x8080u; }
static void ep_clr_dtog_bits(int n, uint32_t m) { uint32_t v = USB_EPR(n); USB_EPR(n) = (v & EP_MASK) | (v & m) | 0x8080u; }

static void pma_write(uint32_t off, const uint8_t *b, int n) {
    for (int i = 0; i < n; i += 2) PMA(off + (uint32_t)i) = b[i] | (uint32_t)(i + 1 < n ? b[i + 1] : 0) << 8;
}
static void pma_read(uint32_t off, uint8_t *b, int n) {
    for (int i = 0; i < n; i += 2) {
        uint32_t w = PMA(off + (uint32_t)i);
        b[i] = (uint8_t)w;
        if (i + 1 < n) b[i + 1] = (uint8_t)(w >> 8);
    }
}
static int rx_count(int ep) { return (int)(PMA((uint32_t)ep * 8u + 6u) & 0x3FFu); }

static void make_str(uint8_t *out, const char *s) {
    int n = 0;
    while (s[n] && n < STR_CHARS) { out[2 + 2 * n] = (uint8_t)s[n]; out[3 + 2 * n] = 0; n++; }
    out[0] = (uint8_t)(2 + 2 * n); out[1] = 3;
}

static void std_init(void) {
    dev.config = 0; dev.dtr = 0;
    for (int i = 0; i < 7; i++) dev.line_coding[i] = lc0[i];
    dev.str[0][0] = 4; dev.str[0][1] = 3; dev.str[0][2] = 0x09; dev.str[0][3] = 0x04;
    make_str(dev.str[1], "OpenOSC");
    make_str(dev.str[2], "ZT-702S / XE-702S Instruments");
    char serial[25];                                 /* the chip's number, as in *IDN? */
    for (int i = 0; i < 24; i++) serial[i] = "0123456789ABCDEF"[UID[i / 8] >> (28 - 4 * (i % 8)) & 15];
    serial[24] = 0;
    make_str(dev.str[3], serial);
}

static void in(usb_resp_t *r, const uint8_t *p, uint16_t n, uint16_t wlen) {
    r->act = USB_DATA_IN; r->data = p; r->len = n < wlen ? n : wlen;
}

static void std_setup(const uint8_t s[8], usb_resp_t *r) {
    uint8_t type = s[0], req = s[1];
    uint16_t val = (uint16_t)(s[2] | s[3] << 8), idx = (uint16_t)(s[4] | s[5] << 8);
    uint16_t wlen = (uint16_t)(s[6] | s[7] << 8);
    r->act = USB_STALL; r->data = 0; r->len = 0;
    r->set_address = 0; r->new_address = 0; r->configured_changed = 0; r->clear_halt_ep = 0; r->dtr_changed = 0;

    if ((type & 0x60) == 0x20) {                         /* class: CDC ACM on interface 0 */
        if ((uint8_t)idx != 0) return;
        if (type == 0x21 && req == 0x20) { r->act = USB_DATA_OUT; r->len = wlen < 7 ? wlen : 7; }
        else if (type == 0xA1 && req == 0x21) in(r, dev.line_coding, 7, wlen);
        else if (type == 0x21 && req == 0x22) { dev.dtr = (uint8_t)(val & 1u); r->dtr_changed = 1; r->act = USB_STATUS_IN; }
        else if (type == 0x21 && req == 0x23) r->act = USB_STATUS_IN;
        return;
    }
    if (type & 0x60) return;                             /* vendor: stall */
    switch (req) {
    case 6:                                              /* GET_DESCRIPTOR */
        if (type != 0x80) return;
        switch (val >> 8) {
        case 1: in(r, dev_desc, sizeof dev_desc, wlen); break;
        case 2: in(r, cfg_desc, sizeof cfg_desc, wlen); break;
        case 3: if ((val & 0xFF) < 4) in(r, dev.str[val & 0xFF], dev.str[val & 0xFF][0], wlen); break;
        default: break;
        }
        break;
    case 5: r->act = USB_STATUS_IN; r->set_address = 1; r->new_address = (uint8_t)(val & 0x7F); break;
    case 9:                                              /* SET_CONFIGURATION */
        if (val > 1) return;
        dev.config = (uint8_t)val; dev.dtr = 0; r->act = USB_STATUS_IN; r->configured_changed = 1;
        break;
    case 8: dev.tmp[0] = dev.config; in(r, dev.tmp, 1, wlen); break;
    case 0: dev.tmp[0] = 0; dev.tmp[1] = 0; in(r, dev.tmp, 2, wlen); break;
    case 1: case 3:                                      /* CLEAR_FEATURE / SET_FEATURE */
        r->act = USB_STATUS_IN;
        if (req == 1 && (type & 0x1F) == 2 && val == 0) r->clear_halt_ep = (uint8_t)idx;
        break;
    case 11: if (val == 0) r->act = USB_STATUS_IN; break;
    case 10: dev.tmp[0] = 0; in(r, dev.tmp, 1, wlen); break;
    default: break;
    }
}

static void cdc_reset_state(void) {
    rx2_held = 0; cdc_dtr = 0; ctl_out_left = 0;
    bf_clear(&cdc_tx);
}

/* Both IN buffers empty and software's (DTOG_TX = SW_BUF = 0: the USB NAKs), status Valid. The
   status is set with double-buffering off, where it reads as it is. */
static void ep2_tx_reset(void) {
    USB_EPR(2) = (USB_EPR(2) & EP_MASK & ~EP_KIND) | 0x8080u;
    ep_set_tx(2, ST_NAK);
    ep_clr_dtog_bits(2, 0x4040u);
    USB_EPR(2) = (USB_EPR(2) & EP_MASK) | EP_KIND | 0x8080u;
    ep_set_tx(2, ST_VALID);
    tx2_busy = tx2_full = tx2_sw = tx2_zlp = 0;
}

static void bus_reset(void) {
    USB_BTABLE = 0;
    PMA(0) = EP0_TX; PMA(2) = 0; PMA(4) = EP0_RX; PMA(6) = RX64;
    PMA(8) = 0; PMA(10) = 0; PMA(12) = EP1_RX; PMA(14) = RX64;
    PMA(16) = EP2_TX0; PMA(18) = 0; PMA(20) = EP2_TX1; PMA(22) = 0;
    PMA(24) = EP3_TX; PMA(26) = 0; PMA(28) = 0; PMA(30) = 0;
    USB_EPR(0) = EP_CONTROL | 0u;
    ep_clr_dtog(0); ep_set_rx(0, ST_VALID); ep_set_tx(0, ST_NAK);
    USB_EPR(1) = 0x0000u | 1u;                          /* bulk OUT, address 1 (CDC data) */
    ep_clr_dtog(1); ep_set_rx(1, ST_VALID);
    USB_EPR(2) = 0x0000u | 2u;                          /* bulk IN, address 2 (CDC data) */
    ep2_tx_reset();
    USB_EPR(3) = EP_INTERRUPT | 3u;                     /* interrupt IN, address 3 (CDC notify, unused) */
    ep_clr_dtog(3); ep_set_tx(3, ST_NAK);
    USB_DADDR = 0x80u;                                  /* enable, address 0 */
    std_init();
    pending_addr = ctl_zlp = 0; ctl_left = 0;
    cdc_reset_state();
}

/* Hand software's filled IN buffer to the USB if the USB has none. */
static void ep2_release(void) {
    if (!tx2_full || tx2_busy) return;
    USB_EPR(2) = (USB_EPR(2) & EP_MASK) | SW_BUF | 0x8080u;
    tx2_sw ^= 1; tx2_full = 0; tx2_busy = 1;
    if (((USB_EPR(2) >> 4) & 3u) != ST_VALID) ep_set_tx(2, ST_VALID);  /* no conflict now: reads as it is */
}

/* Offer a held OUT packet to the RX FIFO; fill software's IN buffer and hand it over. */
static void ep2_pump(void) {
    if (detached || !dev.config) return;
    if (rx2_held && bf_space(&cdc_rx) >= rx2_len) {
        bf_write(&cdc_rx, rx2buf, rx2_len); rx2_held = 0; ep_set_rx(1, ST_VALID);
    }
    ep2_release();                                      /* first: the USB may be waiting for it */
    if (!tx2_full && cdc_dtr && (bf_used(&cdc_tx) || tx2_zlp)) {
        uint32_t n = bf_read(&cdc_tx, tx2buf, 64);
        pma_write(tx2_sw ? EP2_TX1 : EP2_TX0, tx2buf, (int)n); PMA(tx2_sw ? 22 : 18) = n; tx2_full = 1;
        tx2_zlp = (n == 64 && !bf_used(&cdc_tx));       /* end a full-packet burst with a ZLP */
    }
    ep2_release();
}

static void ctl_send(void) {
    uint16_t n = ctl_left > 64 ? 64 : ctl_left;
    pma_write(EP0_TX, ctl_ptr, n);
    PMA(2) = n;
    ctl_ptr += n; ctl_left = (uint16_t)(ctl_left - n);
    if (n < 64) ctl_zlp = 0;
    ep_set_tx(0, ST_VALID);
}

static void ep0_setup(void) {
    uint8_t s[8];
    usb_resp_t r;
    pma_read(EP0_RX, s, 8);
    ep_clr_ctr_rx(0);
    ctl_left = 0; ctl_zlp = 0; ctl_out_left = 0;
    std_setup(s, &r);
    if (r.clear_halt_ep == 0x82) ep2_tx_reset();
    else if (r.clear_halt_ep == 0x01) { ep_clr_dtog_bits(1, 0x4000u); ep_set_rx(1, ST_VALID); }
    if (r.configured_changed) {
        ep_clr_dtog_bits(1, 0x4000u); ep_set_rx(1, ST_VALID);
        ep2_tx_reset();
        cdc_reset_state();
    }
    if (r.dtr_changed) {
        cdc_dtr = dev.dtr;
        bf_clear(&cdc_tx);
        tx2_full = 0; tx2_zlp = 0;
        if (tx2_busy) PMA(tx2_sw ? 18 : 22) = 0;        /* the packet the USB holds goes as a ZLP: keeps the toggle */
    }
    if (r.set_address) { pending_addr = 1; addr = r.new_address; }
    switch (r.act) {
    case USB_DATA_IN: {
        uint16_t wlen = (uint16_t)(s[6] | s[7] << 8);
        ctl_ptr = r.data; ctl_left = r.len;
        ctl_zlp = (uint8_t)(r.len < wlen && (r.len % 64) == 0);
        ctl_send();
        ep_set_rx(0, ST_VALID);
        break;
    }
    case USB_STATUS_IN:
        PMA(2) = 0; ep_set_tx(0, ST_VALID); ep_set_rx(0, ST_VALID);
        break;
    case USB_DATA_OUT:
        ctl_out_left = (uint8_t)r.len;
        if (ctl_out_left == 0) { PMA(2) = 0; ep_set_tx(0, ST_VALID); }
        ep_set_rx(0, ST_VALID);
        break;
    default:
        ep_set_tx(0, ST_STALL); ep_set_rx(0, ST_VALID);
        break;
    }
}

static void service_ctr(void) {
    while (USB_ISTR & ISTR_CTR) {
        int ep = (int)(USB_ISTR & 0xFu);
        uint32_t v = USB_EPR(ep);
        if (ep == 0) {
            if (v & EP_CTR_TX) {
                ep_clr_ctr_tx(0);
                if (pending_addr) { USB_DADDR = 0x80u | addr; pending_addr = 0; }
                if (ctl_left || ctl_zlp) ctl_send();
            }
            if (v & EP_CTR_RX) {
                if (v & EP_SETUP) ep0_setup();
                else {
                    ep_clr_ctr_rx(0);
                    if (ctl_out_left) {                  /* SET_LINE_CODING data stage */
                        uint8_t b[64]; int n = rx_count(0); if (n > 64) n = 64;
                        pma_read(EP0_RX, b, n);
                        for (int i = 0; i < n && i < 7; i++) dev.line_coding[i] = b[i];
                        ctl_out_left = (uint8_t)(n >= ctl_out_left ? 0 : ctl_out_left - n);
                        if (!ctl_out_left) { PMA(2) = 0; ep_set_tx(0, ST_VALID); }
                    }
                    ep_set_rx(0, ST_VALID);
                }
            }
        } else if (ep == 1) {
            ep_clr_ctr_rx(1);
            int n = rx_count(1); if (n > 64) n = 64;
            pma_read(EP1_RX, rx2buf, n);
            rx2_len = (uint8_t)n; rx2_held = 1;
            ep2_pump();
        } else if (ep == 2) {
            ep_clr_ctr_tx(2); tx2_busy = 0;
            ep2_pump();
        } else if (ep == 3) {
            ep_clr_ctr_tx(3); ep_clr_ctr_rx(3);
        } else {
            USB_EPR(ep) = 0;
        }
    }
}

void USB_LP_IRQHandler(void) {
    uint32_t is = USB_ISTR;
    if (is & ISTR_RESET) { USB_ISTR = (uint16_t)~ISTR_RESET; bus_reset(); }
    if (is & ISTR_SOF) USB_ISTR = (uint16_t)~ISTR_SOF;
    if (is & ISTR_SUSP) USB_ISTR = (uint16_t)~ISTR_SUSP;
    if (is & ISTR_WKUP) USB_ISTR = (uint16_t)~ISTR_WKUP;
    USB_ISTR = (uint16_t)~(0x6000u | 0x0100u);          /* clear PMAOVR, ERR, ESOF */
    service_ctr();
}

void usbcdc_init(void) {
    CRM_MISC1 |= 1u << 25;                              /* internal oscillator at 48 MHz for USB */
    CRM_MISC3 |= 0x200u;
    CRM_MISC3 |= 0x100u;
    CRM_APB2EN |= 1u << 22;                             /* ACC: trim it to the USB SOF */
    ACC_C1 = 0x1F2C; ACC_C2 = 8000; ACC_C3 = 0x1F54;
    ACC_CTRL1 |= 2u;
    ACC_CTRL1 |= 1u;
    CRM_APB1EN |= 1u << 23;                             /* USB */
    USB_CNTR = 1u;                                      /* FRES, power up */
    delay_ms(2);
    USB_CNTR = 0u;
    USB_ISTR = 0u;
    bf_init(&cdc_tx, cdc_tx_mem, CDC_TX_SIZE); bf_init(&cdc_rx, cdc_rx_mem, CDC_RX_SIZE);
    bus_reset();
    inited = 1; detached = 0;
    USB_ISTR = 0u;
    USB_CNTR = CNTR_IRQS;
    NVIC_ICPR(0) = USB_IRQ_BIT;
    irq_on = 1;
    NVIC_ISER(0) = USB_IRQ_BIT;
    USB_CFG &= ~2u;                                     /* D+ pull-up on: the host may enumerate */
}

void usbcdc_detach(void) {
    if (!inited || detached) return;
    usb_lock();
    USB_CFG |= 2u;
    irq_on = 0;
    USB_CNTR = 0u;
    detached = 1;
    usb_unlock();
}

uint32_t usbcdc_frame(void) { return inited && !detached ? USB_FNR & 0x7FFu : 0; }
int usbcdc_host(void) { return inited && !detached && *(volatile uint8_t *)&dev.config != 0; }
int usbcdc_open(void) { return usbcdc_host() && *(volatile uint8_t *)&cdc_dtr; }

static void kick(void) { usb_lock(); ep2_pump(); usb_unlock(); }

uint32_t usbcdc_read(uint8_t *p, uint32_t max) {
    if (!inited) return 0;
    uint32_t n = bf_read(&cdc_rx, p, max);
    if (n) kick();                                      /* a held OUT packet may fit now */
    return n;
}

/* Bytes usbcdc_write would take at once. */
uint32_t usbcdc_room(void) { return usbcdc_open() ? bf_space(&cdc_tx) : 0; }

/* Queue n bytes for the host. Waits up to wait_ms for room; returns what was queued. */
uint32_t usbcdc_write(const uint8_t *p, uint32_t n, uint32_t wait_ms) {
    uint32_t done = 0, t0 = millis();
    while (done < n && usbcdc_open()) {
        uint32_t w = bf_write(&cdc_tx, p + done, n - done);
        done += w;
        kick();
        if (w) t0 = millis();
        else if (millis() - t0 >= wait_ms) break;
        WDT_CMD = 0xAAAA;
    }
    return done;
}
