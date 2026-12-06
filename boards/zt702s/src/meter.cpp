// The XE-702S's multimeter link: the command port, and the frames of its chip as OpenOSC's readings. Frame
// layout and how it was found: drivers/dmm.c. It differs from the ZT703S's in the unit and state bits only.
#include "openosc/measurement/dmm/function.hpp"
#include "openosc/measurement/dmm/packet.hpp"
#include "openosc/measurement/dmm/result.hpp"
#include "openosc/measurement/dmm/uart_dma.hpp"
#include "openosc/platform/board.hpp"
#include <cstdio>
#include <cstring>
extern "C" {
#include "board.h"
#include "dmm.h"
}

namespace openosc::dmm {
namespace {
// The group key sent last. The chip has two voltage functions (V and mV) and two sets of current functions
// with the same units, told apart in a frame by nothing: the F1 and F3 functions show two digits after the
// point at their coarse ranges.
enum class Group : uint8_t { None, Coarse, Fine } lastGroup;
}
bool UartDma::start() {
    uart_receive(1);
    overflowsAt_ = uart_overruns;
    status_ = DataStatus::Ok;
    txStatus_ = DataStatus::NoData;
    return true;
}
bool UartDma::read(uint8_t &byte) {
    return status_ == DataStatus::Ok && uart_get(&byte);
}
bool UartDma::stop() {
    uart_receive(0);
    status_ = txStatus_ = DataStatus::NoData;
    return true;
}
uint32_t UartDma::overflows() const { return uart_overruns - overflowsAt_; }
bool UartDma::send(CommandGroup group, uint32_t now) {
    uint8_t pair[2];
    if (status_ != DataStatus::Ok || txStatus_ == DataStatus::Busy || !Command::encode(group, pair)) return false;
    if (uart_send(pair, 2) != 2) { txStatus_ = DataStatus::Timeout; return false; }
    if (pair[0] == 0x50 || pair[0] == 0x80) lastGroup = Group::Coarse;
    if (pair[0] == 0x40 || pair[0] == 0x60 || pair[0] == 0x90) lastGroup = Group::Fine;
    txStatus_ = DataStatus::Busy;
    txAt_ = now;
    return true;
}
void UartDma::service(uint32_t now) {
    if (txStatus_ == DataStatus::Busy && uint32_t(now - txAt_) >= 3) txStatus_ = DataStatus::Ok; // Two bytes at 9600 baud.
}

bool Decoder::decode(const uint8_t *packet, size_t bytes, Result &output) {
    if (!Packet::valid(packet, bytes)) return false;
    dmm_reading_t r;
    dmm_decode(packet, &r);
    Result out;
    std::strncpy(out.mainText, r.text, sizeof out.mainText - 1);
    if (std::strchr(out.mainText, 'L')) std::strcpy(out.mainText, "OL");
    std::strncpy(out.unit, r.unit, sizeof out.unit - 1);
    // The raw unit in the letters upstream's decoder uses: K and M before '&' for the ohm sign.
    const size_t length = std::strlen(r.unit);
    const char last = length ? r.unit[length - 1] : 0;
    const char *ohm = std::strstr(r.unit, "Ohm");
    if (ohm) {
        char *o = out.rawUnit;
        if (ohm != r.unit) *o++ = r.unit[0] == 'k' ? 'K' : r.unit[0];
        *o++ = '&'; *o = 0;
    } else if (!std::strcmp(r.unit, "C")) {
        std::strcpy(out.unit, "degC"); std::strcpy(out.rawUnit, "degC");
    } else std::strncpy(out.rawUnit, r.unit, sizeof out.rawUnit - 1);
    const bool ac = r.flags & DMM_AC;
    out.kind = r.flags & DMM_CONT ? Kind::Continuity : r.flags & DMM_DIODE ? Kind::Diode : ohm ? Kind::Resistance
               : last == 'F' ? Kind::Capacitance : ac ? Kind::Ac : r.flags & DMM_DC ? Kind::Dc : Kind::Unknown;
    out.trueRms = ac;
    out.packetHold = r.flags & DMM_HOLD;
    out.peerRelative = r.flags & DMM_REL;
    out.coarseKey = lastGroup == Group::Coarse;
    out.currentInput = last == 'A';
    const char *point = std::strchr(r.text, '.');
    out.decimals = point ? uint8_t(std::strlen(point + 1)) : 0;
    for (const char *c = r.text; *c; ++c)
        if (*c >= '0' && *c <= '9') out.rawMagnitude = out.rawMagnitude * 10 + unsigned(*c - '0');
    classify(out.mainText, out.rawUnit, digits(out.mainText), out.primary);
    if (out.primary.status == DataStatus::Overload) out.rawMagnitude = 66000;
    if (*r.second) {
        std::strncpy(out.secondaryText, r.second, sizeof out.secondaryText - 1);
        char number[16];
        std::strncpy(number, r.second, sizeof number - 1);
        number[sizeof number - 1] = 0;
        if (char *unit = std::strpbrk(number, "kKH")) *unit = 0;
        if (!UnitParser::parse(number, std::strpbrk(r.second, "kK") ? "KHz" : "Hz", out.secondary)) out.secondary.status = DataStatus::Unsupported;
    }
    out.range = range(r.flags & DMM_AUTO, r.flags & DMM_MANUAL, out);
    output = out;
    return true;
}
} // namespace openosc::dmm
