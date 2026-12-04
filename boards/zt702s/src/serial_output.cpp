// The meter's readings as serial text (115200 8N1) on the probe terminal. PA8 has no UART: TMR1 makes one PWM period
// per bit, and DMA1 channel 5 hands it each period's level (0: low, above the period: high).
#include "at32.hpp"
#include "openosc/measurement/dmm/diagnostic_format.hpp"
#include "openosc/measurement/dmm/serial_output.hpp"

namespace openosc::dmm {
namespace {
constexpr unsigned Prescaler = 9, Reload = 207, TextBytes = 64; // 240 MHz / 10 / 208 = 115385 baud.
constexpr uint8_t High = Reload + 1;
constexpr uint32_t OverflowRequest = 0x37;
uint8_t bits[1 + 10 * TextBytes];
at32::Timer *const tmr1 = reinterpret_cast<at32::Timer *>(0x40012C00);
at32::DmaChannel *const dma = reinterpret_cast<at32::DmaChannel *>(0x40020058);
auto &select = *reinterpret_cast<volatile uint32_t *>(0x400200A4);
constexpr uint32_t Flags = 0xF << 16, Error = 1U << 19;
void idle() {
    tmr1->iden = 0;
    dma->ctrl = 0;
    at32::dmaClear = Flags;
}
} // namespace
bool SerialOutput::start(uint32_t sequence) {
    if (enabled()) return true;
    if (!resources_.acquire(PeripheralResources::OutputJack, lease_)) { status_ = DataStatus::Busy; return false; }
    CRM_AHBEN |= 1;
    select = (select & ~0xFFU) | 1U << 24 | OverflowRequest;
    square_out(Prescaler, Reload, High);
    idle();
    sequence_ = sequence;
    busy_ = sent_ = false;
    status_ = DataStatus::Ok;
    return true;
}
bool SerialOutput::stop() {
    if (!enabled()) return true;
    idle();
    square_off();
    lease_.release();
    busy_ = false;
    status_ = DataStatus::Ok;
    return true;
}
void SerialOutput::service(const Result &result, uint32_t now) {
    if (!enabled()) return;
    if (busy_) {
        if (at32::dmaStatus & Error) { stop(); status_ = DataStatus::HardwareError; return; }
        if (dma->dtcnt) {
            if (uint32_t(now - sentAt_) >= 100) { stop(); status_ = DataStatus::Timeout; }
            return;
        }
        idle(); // The last level is a stop bit: the line stays high.
        busy_ = false;
    }
    if (result.sequence == sequence_ || (sent_ && uint32_t(now - sentAt_) < 333)) return;
    sequence_ = result.sequence;
    char text[TextBytes];
    const size_t bytes = DiagnosticFormat::format(result, text, sizeof text);
    if (!bytes) return;
    uint8_t *out = bits;
    *out++ = High;
    for (size_t i = 0; i < bytes; ++i)
        for (unsigned frame = uint8_t(text[i]) << 1 | 0x200, bit = 0; bit < 10; ++bit) *out++ = frame >> bit & 1 ? High : 0;
    dma->paddr = reinterpret_cast<uint32_t>(&tmr1->c1dt);
    dma->maddr = reinterpret_cast<uint32_t>(bits);
    dma->dtcnt = out - bits;
    __asm volatile("dmb");
    dma->ctrl = 2U << 12 | 1U << 8 | 1U << 7 | 1U << 4 | 1; // High priority, halfwords from bytes, memory counts up, to the timer.
    tmr1->iden = 1U << 8;
    busy_ = sent_ = true;
    sentAt_ = now;
}
} // namespace openosc::dmm
