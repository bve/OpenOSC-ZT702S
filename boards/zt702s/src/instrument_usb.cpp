#include "openosc/usb/instrument_usb.hpp"
#include "openosc/platform/board.hpp"
#include "openosc/platform/cooperative_service.hpp"
extern "C" {
#include "board.h"
#include "mon.h"
#include "usbcdc.h"
}

namespace openosc {
char InstrumentUsb::monitor_[600];
// The bus says nothing when the cable is pulled: PE3 is high while the port has its 5 V.
bool InstrumentUsb::connected() const { return active_ && usbcdc_host() && (GPIO_IDT(GPIOE) >> 3 & 1); }
bool InstrumentUsb::cdcOpen() const { return connected() && usbcdc_open(); }
void InstrumentUsb::enable(bool on, uint32_t now) {
    if (on == enabled_) return;
    enabled_ = on;
    if (on) reattach(now); else stop();
}
bool InstrumentUsb::start() {
    pending_ = false;
    if (!enabled_ || active_) return active_;
    usbcdc_init();
    host_ = usb::HostPresence{}; hostPresent_ = false;
    return active_ = true;
}
void InstrumentUsb::stop() {
    pending_ = false;
    if (!active_) return;
    usbcdc_detach();
    active_ = open_ = hostPresent_ = false;
    host_ = usb::HostPresence{};
    if (!companionSerial_) engine_.reset();
}
bool InstrumentUsb::takeCompanionSerial() {
    if (cdcOpen() || companionSerial_) return false;
    engine_.reset();
    engine_.closeFile();
    engine_.transport(scpi::Engine::Transport::Companion);
    return companionSerial_ = true;
}
void InstrumentUsb::releaseCompanionSerial() {
    if (!companionSerial_) return;
    engine_.reset();
    engine_.closeFile();
    engine_.transport(scpi::Engine::Transport::Usb);
    companionSerial_ = false;
}
void InstrumentUsb::receive(uint32_t now) {
    for (;;) {
        if (heldAt_ == held_) {
            heldAt_ = 0;
            held_ = uint8_t(usbcdc_read(input_, sizeof input_));
            if (!held_) return;
        }
        const uint8_t byte = input_[heldAt_];
        if (line_ == Line::Start) line_ = byte == '!' ? Line::Monitor : Line::Scpi;
        if (line_ == Line::Monitor) {
            if (byte == '\n') {
                monitor_[monitorBytes_] = 0;
                // The bytes after it wait: the command's answer goes first. A command may use the whole port.
                ++heldAt_; line_ = Line::Start; monitorBytes_ = 0;
                mon_line(monitor_ + 1);
                continue;
            }
            if (byte != '\r' && monitorBytes_ < sizeof monitor_ - 1) monitor_[monitorBytes_++] = char(byte);
        } else {
            if (!engine_.feed(byte, now)) return;       // Full: this byte again at the next poll.
            if (byte == '\n' && !engine_.inBlock()) line_ = Line::Start; // An LF in a block's data ends no line.
        }
        ++heldAt_;
    }
}
void InstrumentUsb::transmit() {
    uint8_t out[64];
    while (engine_.available()) {
        const uint32_t room = usbcdc_room();
        if (!room) return;
        const size_t n = engine_.read(out, room < sizeof out ? room : sizeof out);
        if (!n) return;
        usbcdc_write(out, uint32_t(n), 0);
    }
}
void InstrumentUsb::poll(uint32_t now) {
    if (pending_ && int32_t(now - reattachAt_) >= 0) start();
    const uint32_t at = Board::milliseconds(); // The frame number at the tick of its read.
    if (active_) host_.sample(at, usbcdc_frame());
    hostPresent_ = active_ && host_.present(at);
    if (polling_ || companionSerial_) return; // A port opened meanwhile: the link sees it and gives the engine back.
    const bool open = cdcOpen();
    if (open != open_) {
        open_ = open;
        engine_.reset();
        line_ = Line::Start; monitorBytes_ = 0; held_ = heldAt_ = 0;
    }
    if (!connected()) { engine_.idle(now); engine_.closeFile(); return; }
    polling_ = true;
    receive(now);
    engine_.poll(now);
    engine_.refill();
    transmit();
    engine_.refill();
    engine_.closeFile();
    polling_ = false;
}
} // namespace openosc
