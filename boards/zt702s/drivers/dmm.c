// Frame layout of the XE-702S's multimeter chip, from its stock firmware and from frames watched next to the
// stock display. The framing, the checksum and the segment patterns are the same as on the
// ZT703S; the framer and the pattern table follow OpenOSC's (github.com/bve/OpenOSC, GPL-3.0:
// src/measurement/dmm/packet.cpp, decoder.cpp). The unit and state bits differ and are this device's.
#include "dmm.h"
#include <string.h>

uint32_t dmm_rejected;

int dmm_checksum_ok(const uint8_t *f) {
    if (f[0] != 0xFF) return 0;
    uint32_t s = 0xFF;
    for (int i = 1; i <= 16; i++) {
        s += f[i];
        if (i != 16) s = (s & 0xFF) + (s >> 8);
    }
    return (s & 0xFF) == f[17];
}

int dmm_push(uint8_t byte, uint8_t out[DMM_FRAME]) {
    static uint8_t pending[DMM_FRAME];
    static unsigned count;
    if (!count && byte != 0xFF) return 0;
    pending[count++] = byte;
    if (count != DMM_FRAME) return 0;
    if (dmm_checksum_ok(pending)) {
        memcpy(out, pending, DMM_FRAME);
        count = 0;
        return 1;
    }
    dmm_rejected++;
    unsigned next = 1;                      /* resynchronise on the next 0xFF inside what is there */
    while (next < count && pending[next] != 0xFF) next++;
    count -= next;
    memmove(pending, pending + next, count);
    return 0;
}

static char segment(uint8_t s) {
    static const uint8_t patterns[] = {0, 0x0a, 0x24, 0x2f, 0x4e, 0x61, 0x67, 0x8a, 0x8f, 0xad,
                                       0xc7, 0xcf, 0xe1, 0xe4, 0xe5, 0xe7, 0xeb, 0xee, 0xef};
    static const char chars[] = " 1-d4Lb73259cfe60a8";
    for (unsigned i = 0; i < sizeof patterns; i++)
        if (s == patterns[i]) return chars[i];
    return '-';
}

/* Four digits, the last one first in the frame. Bit 0x10 of digit n (1 = rightmost) is the point left of it;
   on the leftmost digit it is the minus sign. */
static void number(const uint8_t *d, char *o, int sign) {
    if (sign && (d[3] & 0x10)) *o++ = '-';
    for (int n = 3; n >= 0; n--) {
        if (n < 3 && (d[n] & 0x10)) *o++ = '.';
        char c = segment(d[n] & 0xEF);
        if (c != ' ') *o++ = c;
    }
    *o = 0;
}

void dmm_decode(const uint8_t *f, dmm_reading_t *r) {
    memcpy(r->raw, f, DMM_FRAME);
    number(f + 1, r->text, 1);
    char *u = r->unit;
    if (f[11] & 0x02 && f[15] & 0x40) *u++ = 'n';
    if (f[15] & 0x20) *u++ = 'm';
    if (f[15] & 0x10) *u++ = 'u';
    if (f[16] & 0x04) *u++ = 'k';
    if (f[16] & 0x02) *u++ = 'M';
    if (f[15] & 0x80) *u++ = 'V';
    if (f[15] & 0x40) *u++ = 'F';
    if (f[16] & 0x01) *u++ = 'A';
    if (f[16] & 0x08) { *u++ = 'O'; *u++ = 'h'; *u++ = 'm'; }
    if (f[16] & 0x20) *u++ = 'C';
    *u = 0;
    r->second[0] = 0;
    if (f[9] & 0x02) {
        number(f + 5, r->second, 0);
        strcat(r->second, "Hz");
    }
    r->flags = (f[10] & 0x40 ? DMM_AC : 0) | (f[10] & 0x20 ? DMM_DC : 0) | (f[10] & 0x08 ? DMM_AUTO : 0)
             | (f[9] & 0x80 ? DMM_MANUAL : 0) | (f[10] & 0x10 ? DMM_HOLD : 0) | (f[9] & 0x40 ? DMM_REL : 0)
             | (f[9] & 0x10 ? DMM_CONT : 0) | (f[9] & 0x20 ? DMM_DIODE : 0);
}
