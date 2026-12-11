// The 16 MiB SPI flash that holds the USB disk. Pins, SPI mode and commands as the stock driver uses them
// (0x0801A280..0x0801A5EC): SPI2 on PB13/PB14/PB15, chip select PB12, mode 3, 3-byte addresses.
// pclk/2 (60 MHz) as stock; the PY25Q128HA's datasheet allows 80 MHz for 0x03 reads. Every wait has a limit,
// so a dead bus cannot hang the probe.
#include "sflash.h"
#include "board.h"

#define SPI2_CTRL1 REG32(0x40003800)
#define SPI2_STS   REG32(0x40003808)
#define SPI2_DT    REG32(0x4000380C)

/* The chip needs its select line high for a while between two commands (tens of ns, more before it
   accepts a write). At 240 MHz two register writes are closer than that, so wait about 2 us each way. */
static void cs_gap(void) { for (volatile uint32_t i = SystemCoreClock / 2000000u + 4; i; i--) { } }
static void CS_LOW(void)  { GPIO_CLR(GPIOB) = 1u << 12; cs_gap(); }
static void CS_HIGH(void) {
    for (uint32_t i = 0; i < 200000 && (SPI2_STS & 0x80); i++) { }   /* the last byte wholly out */
    cs_gap(); GPIO_SCR(GPIOB) = 1u << 12; cs_gap();
}

static uint8_t xfer(uint8_t b) {
    SPI2_DT = b;
    for (uint32_t i = 0; i < 200000 && !(SPI2_STS & 1); i++) { }
    return (uint8_t)SPI2_DT;            /* received: the byte is done. CS_HIGH waits for the bus to go idle. */
}

static void cmd_addr(uint8_t c, uint32_t addr) {
    xfer(c); xfer((uint8_t)(addr >> 16)); xfer((uint8_t)(addr >> 8)); xfer((uint8_t)addr);
}

void sflash_init(void) {
    CRM_APB1EN |= 1u << 14;                          /* SPI2 */
    CS_HIGH();
    gpio_mode(GPIOB, 12, CFG_OUT_PP);
    gpio_mode(GPIOB, 13, CFG_AF_PP);
    gpio_mode(GPIOB, 14, CFG_AF_PP);                 /* as stock sets it, although it is the input */
    gpio_mode(GPIOB, 15, CFG_AF_PP);
    SPI2_CTRL1 = 0x307;                              /* master, CPOL=1 CPHA=1, 8 bit, software select, pclk/2 */
    SPI2_CTRL1 |= 0x40;
}

uint16_t sflash_id(void) {
    CS_LOW();
    cmd_addr(0x90, 0);
    uint16_t id = (uint16_t)(xfer(0xA5) << 8);
    id |= xfer(0xA5);
    CS_HIGH();
    return id;
}

void sflash_read(uint32_t addr, uint8_t *buf, uint32_t n) {
    CS_LOW();
    cmd_addr(0x03, addr);
    while (n--) *buf++ = xfer(0xA5);
    CS_HIGH();
}

uint8_t sflash_status(void) {
    CS_LOW();
    xfer(0x05);
    uint8_t s = xfer(0xA5);
    CS_HIGH();
    return s;
}

static int wait_ready(uint32_t ms) {
    uint32_t t0 = millis();
    while (sflash_status() & 1) {
        WDT_CMD = 0xAAAA;
        if (millis() - t0 > ms) return -1;
    }
    return 0;
}

static int write_enable(void) {
    CS_LOW();
    xfer(0x06);
    CS_HIGH();
    return (sflash_status() & 2) ? 0 : -1;
}

int sflash_erase4k(uint32_t addr) {
    if (wait_ready(1000)) return SF_BUSY;
    if (write_enable()) return SF_NO_WEL;
    CS_LOW();
    cmd_addr(0x20, addr);
    CS_HIGH();
    return wait_ready(3000) ? SF_TIMEOUT : 0;
}

int sflash_program(uint32_t addr, const uint8_t *buf, uint32_t n) {
    if (n == 0 || n > 256 || (addr & 0xFF) + n > 256) return SF_BUSY;
    if (write_enable()) return SF_NO_WEL;
    CS_LOW();
    cmd_addr(0x02, addr);
    while (n--) xfer(*buf++);
    CS_HIGH();
    return wait_ready(1000) ? SF_TIMEOUT : 0;
}
