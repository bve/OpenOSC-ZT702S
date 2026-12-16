#pragma once
#include "openosc/acquisition/background_reader.hpp"
#include "openosc/scpi/engine.hpp"
#include "openosc/usb/clock_policy.hpp"
#include "openosc/usb/enumeration_quiet.hpp"
#include "openosc/usb/host_presence.hpp"

namespace openosc {
// The USB serial port (drivers/usbcdc.c) as the SCPI session, with upstream's interface. A line that starts
// with '!' goes to the monitor (drivers/mon.c) instead: screenshots, key presses and the way into the
// bootloader's USB disk for the tools on the PC. USB's small packet memory holds one serial port, so there is
// no USBTMC interface.
class InstrumentUsb : public scope::BackgroundReader {
public:
    explicit InstrumentUsb(scpi::Engine &serial) : engine_(serial) {}
    void revoke() override { engine_.yieldFrame(); }
    InstrumentUsb(const InstrumentUsb &) = delete;
    InstrumentUsb &operator=(const InstrumentUsb &) = delete;
    void followClock(uint32_t) {}
    void enable(bool on, uint32_t now);
    bool enabled() const { return enabled_; }
    bool allowed() const { return enabled_; }
    bool clockAllows() const { return true; }
    void quietWith(usb::QuietClient *) {}       // Interrupts serve the bus: captures need not stop for it.
    bool start();
    void stop();
    void poll(uint32_t now);
    void reattach(uint32_t now) { if (enabled_) { stop(); reattachAt_ = now + 200; pending_ = true; } }
    // One session across SYST:MODE and the MODE key: no re-enumeration, and the SCPI engine keeps the session
    // (scpi/engine.cpp). The OpenOSC Panel relies on it (it switches in place over USB on the ZT702S).
    void profileChanged(uint32_t) {}
    bool attached() const { return active_ || pending_; }
    bool onBus() const { return active_; }
    bool connected() const;
    bool enumerating(uint32_t) const { return false; }
    bool hostActive(uint32_t) const { return connected(); }
    // A computer by its SOFs (usb::HostPresence over the frame number), as the AutoPolicy expects: a saved
    // configuration outlives the cable, and PE3 stays high from the D+ pull-up (GitHub #12).
    bool hostPresent() const { return hostPresent_; }
    bool cdcOpen() const;
    // The wireless link borrows the engine while no program has the port open.
    bool takeCompanionSerial();
    void releaseCompanionSerial();
private:
    void background();
    void receive(uint32_t now);
    void transmit();
    scpi::Engine &engine_;
    uint32_t reattachAt_ = 0;
    usb::HostPresence host_;
    bool hostPresent_ = false;
    bool active_ = false, pending_ = false, enabled_ = true, open_ = false, polling_ = false, companionSerial_ = false;
    enum class Line : uint8_t { Start, Scpi, Monitor } line_ = Line::Start;
    uint16_t monitorBytes_ = 0;
    uint8_t held_ = 0, heldAt_ = 0, input_[64];
    static char monitor_[600];
};
} // namespace openosc
