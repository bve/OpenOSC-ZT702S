#include "openosc/platform/scratch.hpp"

alignas(8) uint8_t loader_memory[openosc::Scratch::Bytes] __attribute__((used));
namespace openosc { Scratch::Owner Scratch::owner_ = Scratch::Owner::None; }
