#pragma once
#include <cstdint>

// The module's own update, from a file on the instrument: ModuleUpdate request {0} asks for the state,
// {1} installs; the reply is {result, state, percent, version}. A module without it answers Failed.
namespace openosc::companion::module_update {
inline constexpr char File[] = "/openosc/UPDATE/WIRELESS.OSM";
// The file: a Header, then the module application as raw deflate (tools/pack_module.py).
inline constexpr uint32_t Magic = 0x314D534F; // "OSM1"
inline constexpr unsigned VersionBytes = 32;
struct Header {
    uint32_t magic;
    uint16_t chip, reserved;
    uint32_t application, packed, crc; // Bytes of the application and of its deflate; CRC-32 of the deflate.
    char version[VersionBytes];        // The application's version, zero padded.
    uint8_t spare[12];
};
static_assert(sizeof(Header) == 64);
enum class State : uint8_t { Unknown, Checking, None, Available, Staging, Failed };
}
