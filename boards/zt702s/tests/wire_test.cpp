// build.py --wire-test only. The wireless UART on the real pins with nothing connected: TMR1 and DMA1 channel 5 play
// the module. They record PA14 while the instrument sends, then put a reply on PA13, which is an output meanwhile.
// From the PC: tools/wiretest.py (the monitor's "call"). Restart the instrument afterwards.
#include "openosc/companion/uart.hpp"
#include "openosc/platform/scratch.hpp"
#include "stm32h7xx.h"
#include "../src/at32.hpp"
#include <algorithm>
#include <cstring>

using namespace openosc;
using namespace openosc::companion;
namespace {
at32::Timer *const tmr1 = reinterpret_cast<at32::Timer *>(0x40012C00);
at32::DmaChannel *const dma = reinterpret_cast<at32::DmaChannel *>(0x40020058);
Uart uart;
uint32_t seed = 1;
uint32_t random(uint32_t below) { seed = seed * 1664525U + 1013904223U; return (seed >> 8) % below; }
void run(uint32_t ticks) { tmr1->iden = 0; tmr1->div = 0; tmr1->pr = ticks - 1; tmr1->swevt = 1; tmr1->ctrl1 = 1; }
void pause(uint32_t us) { const uint32_t at = DWT->CYCCNT; while (DWT->CYCCNT - at < us * 240U) {} }
// The bytes PA14 carried (8N2, inverted).
bool sentOk(const uint8_t *samples, uint32_t count, const uint8_t *bytes, unsigned size) {
    const auto high = [&](uint32_t i) { return samples[i] >> 6 & 1; };
    uint32_t at = 1; unsigned got = 0;
    while (got < size && at + 43 < count) {
        if (high(at - 1) || !high(at)) { ++at; continue; }
        if (!high(at + 2) || high(at + 38) || high(at + 42)) return false;
        unsigned byte = 0;
        for (unsigned bit = 0; bit < 8; ++bit) if (!high(at + 6 + 4 * bit)) byte |= 1U << bit;
        if (byte != bytes[got++]) return false;
        at += 39;
    }
    return got == size;
}
} // namespace

struct WireResult { uint32_t runs, txBad, rxBad, faults, quietBad, longestUs, isr; };
extern "C" __attribute__((used)) uint32_t wire_test(uint32_t baud, uint32_t runs, uint32_t skew, uint32_t quiet) {
    static WireResult r;

    r = {};
    Scratch::enter(Scratch::Owner::None);
    uint8_t *const samples = Scratch::memory(), *const copy = samples + Scratch::Bytes - 600;
    if (!uart.open()) return 1;
    if (!uart.speed(baud)) { uart.close(); return 2; }
    gpio_mode(GPIOA, 13, 0x2);
    CRM_APB2EN |= 1U << 11; CRM_AHBEN |= 1;
    auto &select = *reinterpret_cast<volatile uint32_t *>(0x400200A4);
    select = (select & ~0xFFU) | 1U << 24 | 0x37;
    const uint32_t bitTicks = at32::TimerHz / baud;
    for (; r.runs < runs; ++r.runs) {
        WDT_CMD = 0xAAAA;
        Frame request{}, reply{}, got{};
        request.sequence = uint8_t(r.runs); request.command = Command::Exchange; request.size = uint8_t(random(Payload + 1));
        for (unsigned i = 0; i < request.size; ++i) request.data[i] = uint8_t(random(3) ? random(256) : 0);
        reply.sequence = uint8_t(~r.runs); reply.command = Command::Status; reply.size = uint8_t(random(Payload + 1));
        for (unsigned i = 0; i < reply.size; ++i) reply.data[i] = uint8_t(random(3) ? random(256) : 0);
        uint8_t wire[Wire::Bytes];
        unsigned size = unsigned(Wire::encode(request, wire));
        std::memcpy(copy, wire, size);
        for (unsigned extra = random(280); extra; --extra) copy[size++] = uint8_t(random(256)); // A longer transaction.
        if (!uart.begin()) { ++r.faults; break; }
        std::memcpy(uart.area(size), copy, size);
        // Record PA14.
        const uint32_t count = std::min<uint32_t>(size * 44 + size / 11 * (baud / 80000) + 600, Scratch::Bytes - 600);
        dma->ctrl = 0; at32::dmaClear = 0xF << 16;
        dma->paddr = GPIOA + 9; dma->maddr = reinterpret_cast<uint32_t>(samples); dma->dtcnt = count;
        run(bitTicks / 4);
        dma->ctrl = 2U << 12 | 1U << 7 | 1; tmr1->iden = 1U << 8;
        const uint32_t started = DWT->CYCCNT;
        uart.send(size, true);
        while (dma->dtcnt) {}
        tmr1->iden = 0; dma->ctrl = 0;
        if (!sentOk(samples, count, copy, size)) ++r.txBad;
        uint32_t last = count; while (last && !(samples[last - 1] & 0x40)) --last; // The last start or low data bit.
        r.isr = std::max(r.isr, last * 250U / (baud / 1000) - size * 11000U / (baud / 1000));
        // The module answers.
        if (!quiet) {
            const unsigned bytes = unsigned(Wire::encode(reply, wire));
            auto *words = reinterpret_cast<uint32_t *>(samples);
            unsigned n = 0;
            words[n++] = 1U << 13;
            for (unsigned i = 0; i < bytes; ++i)
                for (unsigned frame = unsigned(wire[i]) << 1 | 0x600, bit = 0; bit < 11; ++bit) words[n++] = frame >> bit & 1 ? 1U << 13 : 1U << 29;
            pause(random(200));
            dma->paddr = GPIOA + 0x10; dma->maddr = reinterpret_cast<uint32_t>(words); dma->dtcnt = n;
            run(bitTicks + skew);
            dma->ctrl = 2U << 12 | 2U << 10 | 2U << 8 | 1U << 7 | 1U << 4 | 1; tmr1->iden = 1U << 8;
        }
        Uart::Result result;
        while ((result = uart.poll(got)) == Uart::Result::Busy) {}
        const uint32_t took = (DWT->CYCCNT - started) / 240;
        if (took > r.longestUs) r.longestUs = took;
        tmr1->iden = 0; dma->ctrl = 0; GPIO_SCR(GPIOA) = 1U << 13;
        if (result != Uart::Result::Done) ++r.faults;
        else if (quiet) r.quietBad += got.size != 0;
        else if (got.sequence != reply.sequence || got.command != reply.command || got.size != reply.size ||
                 std::memcmp(got.data, reply.data, reply.size)) ++r.rxBad;
    }
    uart.close();
    return reinterpret_cast<uint32_t>(&r);
}
