#pragma once
#include "openosc/companion/protocol.hpp"

namespace openosc::companion {
// The link's restarts after the module stopped answering ordinary traffic (GitHub #363). A Status or
// Exchange that expires while the link is On restarts it as the Wireless Module menu would: the SCPI
// session is released without sending the request again, the wake pulse and Hello go at Baud (where
// the module returns by itself, SpeedRevertMs), Hello closes the module's bridge session, and Link
// agrees the speed again. Other commands, and an expiry with no restarts left, end the link as before.
// A Hello that expires during a restart uses the next one. The restarts come back once the link has
// answered for StableMs after the last of them, or when the user starts the link.
// A link that ends unavailable after such restarts is started again later, first after RetryFirstMs and
// then at twice the delay before, up to RetryMaxMs, until it answers or the user starts or stops it.
// A module that never answered (none fitted) is not woken again.
class LinkRecovery {
public:
    static constexpr unsigned Attempts = 3;
    static constexpr uint32_t StableMs = 30000;
    static constexpr uint32_t RetryFirstMs = 10000, RetryMaxMs = 300000;
    // An ordinary request expired in On: true when the link restarts.
    bool expired(Command command, uint32_t now) {
        // ModuleUpdate: its polls span the module's restarts into Recovery and back. FileExchange: else a
        // file transfer the module stopped answering ended the link for good, with no later start.
        return (command == Command::Status || command == Command::Exchange || command == Command::ModuleUpdate ||
                command == Command::FileExchange) && restart(now);
    }
    // Hello expired while starting: true when the link restarts again.
    bool helloExpired(uint32_t now) { return restarting_ && restart(now); }
    // A reply while On.
    void replied(uint32_t now) {
        restarting_ = false;
        if (used_ && uint32_t(now - restartedAt_) >= StableMs) { used_ = 0; delay_ = 0; }
    }
    // The link ended unavailable after a timeout: plans the next start when restarts led there.
    void unavailable(uint32_t now) {
        restarting_ = false;
        if (!used_) return;
        delay_ = delay_ ? (delay_ >= RetryMaxMs / 2 ? RetryMaxMs : delay_ * 2) : RetryFirstMs;
        retryAt_ = now + delay_;
        retryPending_ = true;
    }
    // True once when the planned start is due; the link then starts as a restart.
    bool retryDue(uint32_t now) const { return retryPending_ && int32_t(now - retryAt_) >= 0; }
    void retrying(uint32_t now) { retryPending_ = false; restartedAt_ = now; restarting_ = true; }
    void cancel() { retryPending_ = false; }
    bool restarting() const { return restarting_; }
    unsigned used() const { return used_; }
private:
    bool restart(uint32_t now) {
        if (used_ >= Attempts) { restarting_ = false; return false; }
        ++used_;
        restartedAt_ = now;
        restarting_ = true;
        return true;
    }
    uint32_t restartedAt_ = 0, retryAt_ = 0, delay_ = 0;
    unsigned used_ = 0;
    bool restarting_ = false, retryPending_ = false;
};
}
