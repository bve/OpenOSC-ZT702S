// The wireless module's UART. PA13 and PA14 have none: a timer paces DMA to and from the port's registers.
#include "openosc/companion/uart.hpp"
#include "openosc/platform/board.hpp"
#include "stm32h7xx.h"
#include "at32.hpp"
#include "openosc/ui/lvgl_display.hpp"
#include <algorithm>
#include <new>
#ifdef OPENOSC_FAKE_MODULE
#include "../tests/fake_module.hpp"
static openosc::companion::FakeModule fakeModule;
static unsigned fakeBytes;
#endif

extern "C" void DMA2_Channel3_IRQHandler(void) { openosc::companion::Uart::interrupt(); }

namespace openosc::companion {
namespace {
constexpr unsigned TxPin = 14, RxPin = 13;
constexpr uint32_t High = 1U << TxPin, Low = High << 16;
constexpr unsigned ReplyWindowUs = 4800; // The module's answer and a slow loop pass of it.
constexpr uint32_t Tmr7Request = 0x67, OverflowDma = 1U << 8;
constexpr unsigned Irq = 58;
at32::Timer *const timer = reinterpret_cast<at32::Timer *>(0x40001400);
at32::DmaChannel *const dma = reinterpret_cast<at32::DmaChannel *>(0x40020430);
auto &dmaStatus2 = *reinterpret_cast<volatile uint32_t *>(0x40020400);
constexpr uint32_t Full = 1U << 9, Half = 1U << 10, Error = 1U << 11, Flags = 0xF << 8;
auto &remap = *reinterpret_cast<volatile uint32_t *>(0x40010004);
void debugPins(uint32_t mode) { remap = (remap & ~(7U << 24)) | mode << 24; } // 2: SWD alone, 4: none.
void pace(uint32_t ticks) {
    timer->iden = 0;
    timer->pr = ticks - 1;
    timer->swevt = 1; // The period starts anew.
    timer->ists = 0;
}
} // namespace

bool Uart::probeOwnsClock() const { return GPIO_IDT(GPIOA) >> TxPin & 1; }

bool Uart::open() {
    if (owner_ == this) return true;
    if (owner_ || probeOwnsClock()) return false;
    static_assert(sizeof(Buffers) <= LvglDisplay::SpareBytes && alignof(Buffers) <= 8);
    void *memory = LvglDisplay::borrowSpare();
    if (!memory) return false;
    buffers_ = new (memory) Buffers;
    CRM_APB1EN |= 1U << 5;
    CRM_AHBEN |= 1U << 1;
    *reinterpret_cast<volatile uint32_t *>(0x400204A4) |= 1U << 24;
    auto &select = *reinterpret_cast<volatile uint32_t *>(0x400204A0);
    select = (select & ~(0xFFU << 16)) | Tmr7Request << 16;
    timer->div = 0;
    timer->ctrl1 = 1;
    baud_ = Baud;
    result_ = Result::Idle;
    begun_ = false;
    owner_ = this;
    wake(false);
    gpio_mode(GPIOA, TxPin, 0x2); // Push-pull.
    GPIO_SCR(GPIOA) = 1U << RxPin;
    gpio_mode(GPIOA, RxPin, 0x8); // Pull-up.
    debugPins(4);
    at32::enable(Irq, 3);
    return true;
}
bool Uart::supports(unsigned baud) const {
    for (unsigned s : Speeds) if (s == baud) return baud <= FastestBaud;
    return false;
}
bool Uart::speed(unsigned baud) {
    if (!supports(baud)) return false;
    baud_ = baud;
    return true;
}
void Uart::close() {
    if (owner_ != this) return;
    yieldBus();
    at32::disable(Irq);
    timer->ctrl1 = 0;
    gpio_mode(GPIOA, TxPin, 0x4);
    debugPins(2);
    owner_ = nullptr;
    LvglDisplay::returnSpare();
    buffers_ = nullptr;
    result_ = Result::Idle;
    baud_ = Baud;
}
void Uart::wake(bool high) {
    GPIO_SCR(GPIOA) = high ? High : Low;
    if (wakeHigh_ != high) wakeChangedAt_ = Board::milliseconds();
    wakeHigh_ = high;
}
unsigned Uart::capacityAt(unsigned baud) { return std::min<unsigned>(Capacity, uint64_t(Capacity) * baud / Speeds[1]); }
bool Uart::begin() {
    if (owner_ != this || result_ != Result::Idle || begun_) return false;
    return begun_ = true;
}
uint8_t *Uart::area(unsigned bytes) { return begun_ && bytes <= Capacity ? buffers_->encoded + Capacity - bytes : nullptr; }

// 8N2 with every level inverted: idle and stop low, start high.
unsigned Uart::expand(unsigned part) {
    uint32_t *out = buffers_->bits[part];
    for (unsigned n = 0; n < PartCharacters && next_ < Capacity; ++n) {
        const uint32_t levels = uint32_t(uint8_t(~buffers_->encoded[next_++])) << 1 | 1;
        for (unsigned bit = 0; bit < CharacterBits; ++bit) *out++ = levels >> bit & 1 ? High : Low;
    }
    return unsigned(out - buffers_->bits[part]);
}
// Whole characters: the time the interrupt takes between two parts only lengthens a stop bit.
void Uart::sendPart() {
    timer->iden = 0;
    dma->ctrl = 0;
    dma->paddr = GPIOA + 0x10;
    dma->maddr = reinterpret_cast<uint32_t>(buffers_->bits[part_]);
    dma->dtcnt = partBits_[part_];
    timer->swevt = 1;
    __asm volatile("dmb");
    dma->ctrl = 3U << 12 | 2U << 10 | 2U << 8 | 1U << 7 | 1U << 4 | 1U << 3 | 1U << 1 | 1;
    timer->iden = OverflowDma;
}
void Uart::startReceiving() {
    sending_ = false;
    new (&buffers_->decoder) UartSamples();
    halves_ = 0;
    dma->ctrl = 0;
    dma->paddr = GPIOA + 0x08 + RxPin / 8;
    dma->maddr = reinterpret_cast<uint32_t>(buffers_->ring);
    dma->dtcnt = RingSamples;
    pace(at32::TimerHz / baud_ / UartSamples::PerBit);
    __asm volatile("dmb");
    dma->ctrl = 3U << 12 | 1U << 7 | 1U << 5 | 1U << 3 | 1U << 2 | 1U << 1 | 1;
    timer->iden = OverflowDma;
}
bool Uart::send(unsigned bytes, bool collectReply) {
    if (!begun_ || result_ != Result::Idle || !bytes || bytes > Capacity) return false;
    receiving_ = collectReply;
#ifdef OPENOSC_FAKE_MODULE
    fakeBytes = bytes;
#endif
    reply_.size = 0;
    next_ = uint16_t(Capacity - bytes);
    partBits_[0] = uint16_t(expand(0));
    partBits_[1] = uint16_t(expand(1));
    part_ = 0;
    rxSamples_ = uint32_t(uint64_t(baud_) * UartSamples::PerBit * ReplyWindowUs / 1000000U);
    // The bits, the reply window and a slow interrupt's margin.
    const uint32_t microseconds = uint32_t(uint64_t(bytes) * CharacterBits * 1000000U / baud_) +
                                  (receiving_ ? ReplyWindowUs : 0) + 4000U;
    limit_ = SystemCoreClock / 1000000U * microseconds;
    pace(at32::TimerHz / baud_);
    at32::dma2Clear = Flags;
    result_ = Result::Busy;
    sending_ = true;
    started_ = DWT->CYCCNT;
    sendPart();
    return true;
}
void Uart::interrupt() { if (owner_) owner_->advance(); }
void Uart::advance() {
    const uint32_t flags = dmaStatus2;
    at32::dma2Clear = flags & Flags;
    if (result_ != Result::Busy) return;
    if (flags & Error) { stopHardware(); result_ = Result::Fault; return; }
    if (sending_) {
        if (!(flags & Full)) return;
        const unsigned sent = part_;
        part_ ^= 1;
        if (partBits_[part_]) {
            sendPart();
            partBits_[sent] = uint16_t(expand(sent));
        } else if (receiving_) startReceiving();
        else { stopHardware(); result_ = Result::Done; }
        return;
    }
    // Each flag is one more half of the ring complete (both: this interrupt came late).
    halves_ += (flags & Half ? 1U : 0U) + (flags & Full ? 1U : 0U);
    const uint32_t sampled = halves_ * (RingSamples / 2);
    if (buffers_->decoder.advance(buffers_->ring, RingSamples - 1, sampled, 1U << (RxPin & 7), reply_) || sampled >= rxSamples_) {
        stopHardware();
        result_ = Result::Done;
    }
}
void Uart::stopHardware() {
    timer->iden = 0;
    dma->ctrl = 0;
    at32::dma2Clear = Flags;
    NVIC_ICPR(Irq / 32) = 1U << (Irq % 32);
    wake(false);
}
void Uart::finish(Result result) {
    at32::disable(Irq);
    const auto observed = result_;
    if (observed == Result::Busy) stopHardware();
    else if (observed == Result::Done || observed == Result::Fault) result = observed;
    if (result != Result::Done) reply_.size = 0;
    begun_ = false;
    result_ = result;
    at32::enable(Irq, 3);
}
void Uart::collect() {
    if (!begun_) return;
    const Result now = result_;
    if (now == Result::Done || now == Result::Fault) finish(now);
    else if (now == Result::Busy && uint32_t(DWT->CYCCNT - started_) >= limit_) finish(Result::Fault);
}
void Uart::yieldBus() {
    if (!owner_) return;
    owner_->collect(); // A reply that is complete stays.
    if (owner_->result_ == Result::Busy) owner_->finish(Result::Interrupted);
    else if (owner_->begun_) owner_->cancel();
    if (owner_->wakeHigh_) owner_->wake(false);
}
Uart::Result Uart::poll(Frame &reply) {
    collect();
    const auto result = result_;
    if (result == Result::Busy || result == Result::Idle) return result;
    if (begun_) finish(result); // The interrupt came after collect().
#ifdef OPENOSC_FAKE_MODULE
    if (result == Result::Done && receiving_) fakeModule.answer(buffers_->encoded + Capacity - fakeBytes, fakeBytes, reply_);
#endif
    if (result == Result::Done && receiving_) reply = reply_;
    result_ = Result::Idle;
    return result;
}
} // namespace openosc::companion
