// English alone, with its glyphs built in: no font pack.
#include "openosc/ui/external_fonts/external_fonts.hpp"

namespace openosc::fonts {
bool ExternalFonts::needs(uint8_t) { return false; }
bool ExternalFonts::activate(Filesystem &) { return true; }
void ExternalFonts::suspend() {}
void ExternalFonts::release() {}
bool ExternalFonts::ready() { return false; }
ExternalFonts::State ExternalFonts::state() { return State::Absent; }
bool ExternalFonts::service(uint32_t) { return false; }
} // namespace openosc::fonts
