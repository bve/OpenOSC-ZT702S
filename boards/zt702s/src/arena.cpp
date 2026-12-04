#include "openosc/acquisition/arena.hpp"
#include "openosc/acquisition/record_depths.hpp"
#include <cstring>

namespace openosc::scope {
namespace {
alignas(8) uint8_t records[AcquisitionArena::Bytes + AcquisitionArena::TrialBytes] __attribute__((section(".bss.capture_arena")));
uint8_t *const trialArea = records + AcquisitionArena::Bytes;
static_assert(RecordBudget::Maximum == AcquisitionArena::Bytes, "The arena holds the largest budget once");
bool ring(uint8_t *base, uint32_t bytes, uint8_t region, CaptureBuffer &out) {
    CaptureBuffer result;
    result.lanes[0] = reinterpret_cast<uint16_t *>(base);
    result.laneTransfers = result.segmentTransfers = bytes;
    result.region = region;
    out = result;
    return result.valid();
}
} // namespace
uint8_t AcquisitionArena::busy_ = 0;
bool AcquisitionArena::planeWanted_ = false;
AcquisitionArena::Lease AcquisitionArena::leases_[Tenants] = {};
uint8_t *AcquisitionArena::lend(Tenant tenant, void (*lost)(void *), void *context) {
    if (tenant == Plane) {
        if (leases_[Results].lost) return nullptr;
        planeWanted_ = true; // Records stay out of the second slot from now on.
    }
    if (busy_ & (tenant == Plane ? SlotB | Trial | Roll : Trial)) return nullptr;
    if (tenant == Results) evict(Plane);
    leases_[tenant] = {lost, context};
    auto *memory = tenant == Plane ? records + SlotBytes : trialArea;
    std::memset(memory, 0, tenant == Plane ? PlaneBytes : TrialBytes);
    return memory;
}
void AcquisitionArena::giveBack(Tenant tenant) {
    leases_[tenant] = {};
    if (tenant == Plane) planeWanted_ = false;
}
void AcquisitionArena::evict(Tenant tenant) {
    const auto lease = leases_[tenant];
    giveBack(tenant);
    if (lease.lost) lease.lost(lease.context);
}
uint16_t *AcquisitionArena::trialMemory() { return reinterpret_cast<uint16_t *>(trialArea); }
uint16_t *AcquisitionArena::rollHistory() { return reinterpret_cast<uint16_t *>(records + RollRingPoints); }
uint16_t *AcquisitionArena::rollSnapshot() { return reinterpret_cast<uint16_t *>(records + RollRingPoints + RollWindow); }
bool AcquisitionArena::record(uint32_t budget, bool ch1, bool ch2, unsigned slot, CaptureBuffer &out, Geometry, bool interleaved) {
    const unsigned count = slots(budget);
    if (!ch1 || ch2 || interleaved || !RecordBudget::valid(budget) || slot >= count) return false;
    if (planeWanted_) return ring(records, SlotBytes, SlotA, out);
    return count == 1 ? ring(records, Bytes, Slots, out) : ring(records + slot * SlotBytes, SlotBytes, slot ? SlotB : SlotA, out);
}
bool AcquisitionArena::trial(bool ch1, bool ch2, CaptureBuffer &out) {
    return ch1 && !ch2 && ring(trialArea, TrialBytes, Trial, out);
}
bool AcquisitionArena::roll(CaptureBuffer &out, bool interleaved) { return !interleaved && ring(records, RollRingPoints, RollCapture, out); }
bool AcquisitionArena::freeSlot(uint32_t budget, unsigned &slot, Geometry) const {
    if (busy_ & Roll) return false;
    if (slots(budget) == 1) {
        if (busy_ & (planeWanted_ ? uint8_t(SlotA) : Slots)) return false;
        slot = 0;
        return true;
    }
    for (unsigned candidate = 0; candidate < 2; ++candidate)
        if (!(busy_ & (candidate ? SlotB : SlotA))) { slot = candidate; return true; }
    return false;
}
bool AcquisitionArena::claim(uint8_t region) {
    if (!region || (busy_ & region) || ((region & Slots) && (busy_ & Roll)) || ((region & Roll) && (busy_ & Slots))) return false;
    if (region & (SlotB | Trial | Roll)) evict(Plane);
    if (region & Trial) evict(Results);
    busy_ |= region;
    return true;
}
} // namespace openosc::scope
