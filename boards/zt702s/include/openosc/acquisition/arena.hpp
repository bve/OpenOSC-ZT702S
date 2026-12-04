#pragma once
#include "openosc/acquisition/frame.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc::scope {
// The ZT702S has one 8-bit ADC: a record is one ring of consecutive bytes (lanes[0]).
enum class SampleFormat : uint8_t { Words, Bytes, InterleavedWords };
struct CaptureBuffer {
    uint16_t *lanes[4]{};               // Only lane 0: the ring's bytes.
    uint32_t laneTransfers = 0, segmentTransfers = 0; // The ring in bytes (points), both the same.
    SampleFormat format = SampleFormat::Bytes;
    Channel byteChannel = Channel::Ch1;
    uint8_t region = 0;
    uint8_t *bytes() const { return reinterpret_cast<uint8_t *>(lanes[0]); }
    static constexpr bool split() { return false; }
    static constexpr bool words() { return false; }
    static constexpr uint32_t pointsPerTransfer() { return 1; }
    uint32_t transferRing() const { return laneTransfers; }
    uint32_t ringPoints() const { return laneTransfers; }
    uint32_t capacityTransfers() const { return laneTransfers; }
    uint32_t capacityPoints() const { return laneTransfers; }
    uint32_t segments() const { return segmentTransfers ? 1 : 0; }
    size_t wordsPerLane() const { return laneTransfers / 2; }
    static constexpr Layout layout() { return Layout::FourByteBanks; }
    bool valid() const { return lanes[0] && laneTransfers >= 8 && laneTransfers <= 65535 && laneTransfers == segmentTransfers && !(laneTransfers & 3); }
};
// 32 KiB of record memory and a trial area of 16 KiB. Budgets up to 8K have two slots of 16 KiB, so a new
// capture never writes the frame on show; 16K and 32K take both slots as one ring. Roll uses the slots as
// its DMA ring (4 KiB), its history and its snapshot. AutoSetup, the zero calibration, screenshots and
// compressed exports use the trial area. Between their uses
// the persistence plane and the decoder's results lie there (lend).
class AcquisitionArena {
public:
    static constexpr uint32_t Bytes = 32768, SlotBytes = Bytes / 2;
    static constexpr uint32_t TrialBytes = 16384;
    static constexpr uint32_t MaximumSegment = Bytes, MaximumLaneTransfers = Bytes;
    static constexpr uint32_t FullSpeedHeadroom = 1024; // Points: 30 us at 34 MS/s for a late freeze.
    static constexpr uint32_t RollRingPoints = 4096, RollWindow = (Bytes - RollRingPoints) / 2;
    enum Region : uint8_t { SlotA = 1, SlotB = 2, RollCapture = 4, RollSnapshot = 8, Trial = 16 };
    static constexpr uint8_t Slots = SlotA | SlotB, Roll = RollCapture | RollSnapshot;
    enum class Geometry : uint8_t { Standard, Balanced, Split, Compact };
    static unsigned slots(uint32_t budget, Geometry = Geometry::Standard) { return !planeWanted_ && budget <= SlotBytes / 2 ? 2 : 1; }
    // Two tenants borrow record memory while they need it. The persistence plane has the second slot and the trial
    // area: records then stay in the first slot. The decoder's results have the trial area, and go before the plane.
    // Roll (the plane only) and a user of the trial area take it back: `lost` is called.
    enum Tenant : uint8_t { Plane, Results, Tenants };
    static constexpr uint32_t PlaneBytes = SlotBytes + TrialBytes;
    static uint8_t *lend(Tenant tenant, void (*lost)(void *), void *context); // Null while the memory is in use.
    static void giveBack(Tenant tenant);
    static Geometry geometry(uint32_t, bool, bool, bool) { return Geometry::Standard; }
    static Geometry interleavedGeometry(uint32_t) { return Geometry::Standard; }
    static bool record(uint32_t budget, bool ch1, bool ch2, unsigned slot, CaptureBuffer &out,
                       Geometry geometry = Geometry::Standard, bool interleaved = false);
    static bool fullRate(const CaptureBuffer &) { return true; }
    static bool trial(bool ch1, bool ch2, CaptureBuffer &out);
    static bool roll(CaptureBuffer &out, bool interleaved = false);
    static uint16_t *rollHistory();  // RollWindow bytes.
    static uint16_t *rollSnapshot(); // RollWindow bytes.
    bool freeSlot(uint32_t budget, unsigned &slot, Geometry geometry = Geometry::Standard) const;
    bool claim(uint8_t region);
    void release(uint8_t region) { busy_ &= uint8_t(~region); }
    uint8_t busy() const { return busy_; }
    static uint16_t *trialMemory();

private:
    static uint8_t busy_; // Claimed and released by the foreground only.
    static void evict(Tenant tenant);
    static bool planeWanted_;
    struct Lease { void (*lost)(void *); void *context; };
    static Lease leases_[Tenants];
};
static_assert(!(AcquisitionArena::RollWindow & 3), "A Roll window is whole groups of four points");
} // namespace openosc::scope
