#pragma once
#include "openosc/companion/uart_samples.hpp"

namespace openosc::companion {
// The module's UART on the SWD pins of the ZT702S, with upstream's interface. TMR7 and DMA2 channel 3 do
// both directions in turn: PA14 sends a bit a timer period, then PA13 is sampled four times a bit. The
// buffers are a part of the display's strip while the module is on.
class Uart {
public:
    enum class Result { Idle, Busy, Done, Interrupted, Fault, PinConflict };
    bool open();
    bool probeOwnsClock() const;
    static constexpr bool debugAllowed() { return false; } // The flash is read protected.
    void close();
    void wake(bool high);
    bool waking() const { return wakeHigh_; }
    uint32_t wakeChangedAt() const { return wakeChangedAt_; }
    bool supports(unsigned baud) const;
    bool speed(unsigned baud);
    unsigned baud() const { return baud_; }
    static constexpr unsigned capacity() { return Capacity; }
    static unsigned capacityAt(unsigned baud); // Keeps a long frame's time bounded at slow rates.
    bool begin();
    uint8_t *area(unsigned bytes); // The frames' place, at the end of the buffer.
    bool send(unsigned bytes, bool collectReply);
    void cancel() { begun_ = false; }
    Result poll(Frame &reply);
    static void yieldBus();
    static void interrupt();
private:
    static constexpr unsigned Capacity = LongWire::Bytes + Wire::Bytes;
    static constexpr unsigned FastestBaud = 2000000; // 30 timer clocks a sample.
    static constexpr unsigned RingSamples = 1024;    // Its halves: interrupts.
    static constexpr unsigned PartCharacters = 11, PartBits = PartCharacters * CharacterBits;
    struct Buffers {
        union {
            uint8_t ring[RingSamples];      // Receiving.
            uint32_t bits[2][PartBits];     // Sending: a word for GPIOA's set/clear register a bit.
        };
        uint8_t encoded[Capacity];
        UartSamples decoder;
    };
    unsigned expand(unsigned part);
    void sendPart();
    void startReceiving();
    void advance();
    void collect();
    void stopHardware();
    void finish(Result result);
    inline static Uart *owner_ = nullptr;
    Buffers *buffers_ = nullptr;
    uint32_t started_ = 0, limit_ = 0, wakeChangedAt_ = 0;
    unsigned baud_ = Baud, rxSamples_ = 0, halves_ = 0;
    uint16_t next_ = 0, partBits_[2]{};
    uint8_t part_ = 0;
    volatile Result result_ = Result::Idle; // The interrupts end a transaction.
    Frame reply_{};
    bool begun_ = false, sending_ = false, receiving_ = false, wakeHigh_ = false;
};
}
