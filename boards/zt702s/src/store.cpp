// The frame readers see (store.hpp). The one copy, a Roll snapshot of at most 14 KiB, is made by the CPU.
#include "openosc/acquisition/store.hpp"
#include <cstring>

namespace openosc::scope {
bool FrameStore::unpublish() {
    if (mailbox_.state() == FrameMailbox::State::Capturing) mailbox_.cancel();
    if (mailbox_.state() == FrameMailbox::State::Ready) {
        FrameLease pending;
        if (mailbox_.acquire(pending)) pending.release();
    }
    return mailbox_.state() == FrameMailbox::State::Idle;
}
bool FrameStore::adopt(const FrameView &frame, uint8_t region) {
    if (!frame.valid() || !region || !unpublish()) return false;
    if (hasFrame_ && region_ != region) arena_.release(region_);
    latest_ = frame; region_ = region; hasFrame_ = true; consumed_ = inspected_ = false;
    if (!mailbox_.begin() || !mailbox_.publish(latest_)) { mailbox_.cancel(); status_ = DataStatus::InvalidArgument; return true; }
    status_ = DataStatus::Ok;
    return true;
}
bool FrameStore::drop() {
    if (mailbox_.state() == FrameMailbox::State::Leased || !unpublish()) return false;
    if (region_) arena_.release(region_);
    region_ = 0; hasFrame_ = consumed_ = false;
    return true;
}
bool FrameStore::detach(FrameView &frame, uint8_t &region) {
    if (!hasFrame_ || !unpublish()) return false;
    frame = latest_; region = region_;
    region_ = 0; hasFrame_ = consumed_ = false;
    return true;
}
void FrameStore::service(uint32_t) {}
bool FrameStore::beginLinear(const FrameView &source, uint32_t) {
    const auto &from = source.metadata();
    if (!writable() || !source.valid() || from.layout != Layout::Linear || from.samples > AcquisitionArena::RollWindow ||
        source.bank(0) == AcquisitionArena::rollSnapshot() || !linearPlan_.begin(from.origin, from.ring, from.samples)) return false;
    if (hasFrame_ && region_ != AcquisitionArena::RollSnapshot) {
        if (!unpublish()) return false;
        arena_.release(region_); region_ = 0; hasFrame_ = consumed_ = false;
    }
    const bool reuse = hasFrame_;
    if (!reuse && !arena_.claim(AcquisitionArena::RollSnapshot)) return false;
    if (!unpublish() || !mailbox_.begin()) { if (!reuse) arena_.release(AcquisitionArena::RollSnapshot); return false; }
    region_ = AcquisitionArena::RollSnapshot;
    auto *to = reinterpret_cast<uint8_t *>(AcquisitionArena::rollSnapshot());
    LinearCopyPlan::Span span;
    while (linearPlan_.next(span)) std::memcpy(to + span.destination, source.bytes() + span.source, span.count);
    auto metadata = from; metadata.ring = metadata.samples; metadata.origin = 0;
    const uint16_t *banks[] = {AcquisitionArena::rollSnapshot(), nullptr, nullptr, nullptr};
    latest_ = FrameView(metadata, banks, AcquisitionArena::RollWindow / 2);
    hasFrame_ = mailbox_.publish(latest_); consumed_ = inspected_ = false;
    if (!hasFrame_) mailbox_.cancel();
    status_ = hasFrame_ ? DataStatus::Ok : DataStatus::InvalidArgument;
    return true;
}
bool FrameStore::acquireLatest(FrameLease &lease, bool consume) {
    if (lease.valid()) return false;
    if (mailbox_.acquire(lease)) { consumed_ = consumed_ || consume; return true; }
    if (!hasFrame_ || !mailbox_.begin()) return false;
    if (mailbox_.publish(latest_) && mailbox_.acquire(lease)) { consumed_ = consumed_ || consume; return true; }
    mailbox_.cancel();
    return false;
}
bool FrameStore::acquireUninspected(FrameLease &lease) {
    if (inspected_ || !acquireLatest(lease, false)) return false;
    inspected_ = true;
    return true;
}
} // namespace openosc::scope
