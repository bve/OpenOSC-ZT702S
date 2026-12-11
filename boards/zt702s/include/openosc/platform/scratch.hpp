#pragma once
#include <cstddef>
#include <cstdint>

extern "C" uint8_t loader_memory[]; // The Scratch's bytes: the firmware's loader also uses them, before the application starts.
namespace openosc {
// One block for work that begins and ends within a single call of the main loop: the JSON files, the FFT, the glow,
// a piece of a screenshot, putting a record above 24 MS/s in order.
// Each enters it before use; an owner that finds another one was there since has lost what it kept.
class Scratch {
public:
    enum class Owner : uint8_t { None, Json, Spectrum, Glow, Screenshot, Capture, Update };
    static constexpr size_t Bytes = 26624;
    static bool enter(Owner owner) { // True when the owner's bytes are still there.
        const bool kept = owner_ == owner;
        owner_ = owner;
        return kept;
    }
    static uint8_t *memory() { return loader_memory; }
private:
    static Owner owner_;
};
} // namespace openosc
