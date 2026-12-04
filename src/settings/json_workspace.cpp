#include "openosc/settings/json_workspace.hpp"
#if OPENOSC_BOARD == 702
#include "openosc/platform/scratch.hpp"
#endif

namespace openosc {
namespace {
// SRAM4 (NOLOAD, not zeroed): a document or theme is constructed on every lease.
#ifdef OPENOSC_APPLICATION
#define JSON_WORKSPACE __attribute__((section(".settings_workspace")))
#else
#define JSON_WORKSPACE
#endif
constexpr unsigned ThemeSlots = unsigned(JsonWorkspace::ThemeSlot::Count);
#if OPENOSC_BOARD == 702
// Every lease ends in the call that took it: the whole workspace is in the Scratch.
struct Storage {
    alignas(std::max_align_t) uint8_t document[JsonWorkspace::DocumentBytes];
    alignas(Theme) uint8_t theme[ThemeSlots][sizeof(Theme)];
    alignas(uint32_t) char text[JsonWorkspace::TextCapacity];
};
static_assert(sizeof(Storage) <= Scratch::Bytes);
Storage &storage() {
    Scratch::enter(Scratch::Owner::Json);
    return *reinterpret_cast<Storage *>(Scratch::memory());
}
#define documentStorage storage().document
#define themeStorage storage().theme
#define textStorage storage().text
#else
alignas(std::max_align_t) uint8_t documentStorage[JsonWorkspace::DocumentBytes] JSON_WORKSPACE;
alignas(uint32_t) char textStorage[JsonWorkspace::TextCapacity] JSON_WORKSPACE;
alignas(Theme) uint8_t themeStorage[ThemeSlots][sizeof(Theme)] JSON_WORKSPACE;
#endif
// Foreground only (the main loop and its file operations); no interrupt handler parses JSON.
bool textLeased = false, documentLeased = false, themeLeased[ThemeSlots] = {};
void (*reclaimText)() = nullptr;
}
char *JsonWorkspace::acquireText() {
    if (textLeased) return nullptr;
    if (reclaimText) reclaimText();
    textLeased = true;
    return textStorage;
}
char *JsonWorkspace::borrowText(void (*reclaim)()) {
    if (textLeased || reclaimText) return nullptr;
    reclaimText = reclaim;
    return textStorage;
}
void JsonWorkspace::returnText() { reclaimText = nullptr; }
void JsonWorkspace::releaseText() { textLeased = false; }
void *JsonWorkspace::acquireDocument() {
    if (documentLeased) return nullptr;
    documentLeased = true;
    return documentStorage;
}
void JsonWorkspace::releaseDocument() { documentLeased = false; }
void *JsonWorkspace::acquireTheme(ThemeSlot slot) {
    const unsigned index = unsigned(slot);
    if (index >= ThemeSlots || themeLeased[index]) return nullptr;
    themeLeased[index] = true;
    return themeStorage[index];
}
void JsonWorkspace::releaseTheme(ThemeSlot slot) { themeLeased[unsigned(slot)] = false; }
bool JsonWorkspace::themeHeld(ThemeSlot slot) { return unsigned(slot) < ThemeSlots && themeLeased[unsigned(slot)]; }
bool JsonWorkspace::idle() {
    for (bool held : themeLeased) if (held) return false;
    return !textLeased && !documentLeased;
}
bool JsonWorkspace::textHeld() { return textLeased; }
bool JsonWorkspace::documentHeld() { return documentLeased; }
} // namespace openosc
