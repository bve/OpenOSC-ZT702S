#pragma once
#include <cstdint>

// The module's own update, from a file on the instrument or online. ModuleUpdate request {Query} asks for
// the state ({Query, model (2 bytes)} also gives the instrument's model, for the online links), {Install}
// installs what was found, {CheckOnline} looks for the module file online, {FetchFirmware} loads the
// instrument's firmware file online into /openosc/UPDATE, {SetChannel, channel} picks the online links
// (Channel). The reply is {result, state, percent, channel, version}; OnlineFlag in the state byte
// marks a version found online.
// A module without it answers Failed.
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
enum class State : uint8_t { Unknown, Checking, None, Available, Staging, Failed, Fetching, CheckingOnline };
enum Request : uint8_t { Query, Install, CheckOnline, FetchFirmware, SetChannel };
enum class Channel : uint8_t { Release, Dev, Custom }; // The online links: presets for the model, or the user's own.
inline constexpr uint8_t OnlineFlag = 0x80;
}
