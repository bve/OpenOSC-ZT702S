#pragma once
#include "openosc/measurement/dmm/function.hpp"

namespace openosc::dmm {
// The four input jacks in their order on the instrument, left to right (the ZT-702S has the same order:
// 10A, mA/µA, COM, VΩHz). None: no jack (an unknown function).
enum class Jack : uint8_t { TenAmps, Milliamps, Common, Volts, None };
// The leads a function measures through: COM and one live jack. A function that is not recognised
// names no jack at all: nothing may be shown as in use on a guess.
class Terminals {
public:
    static constexpr unsigned Jacks = 4;
    // The jack the red lead belongs in (the black one is always in COM); None for Unknown.
    static constexpr Jack live(Function function) {
        if (function == Function::CurrentDc || function == Function::CurrentAc) return Jack::TenAmps;
        if (function == Function::MilliampsDc || function == Function::MilliampsAc || function == Function::CurrentLoop)
            return Jack::Milliamps;
        return function < Function::Unknown ? Jack::Volts : Jack::None;
    }
    // In use by `function`: COM and its live jack; no jack of an unknown function.
    static constexpr bool used(Function function, Jack jack) {
        const Jack red = live(function);
        return red != Jack::None && jack != Jack::None && (jack == Jack::Common || jack == red);
    }
    // A jack's name as printed beside it (never translated).
    static constexpr const char *name(Jack jack) {
        switch (jack) {
        case Jack::TenAmps: return "10A";
        case Jack::Milliamps: return "mA";
        case Jack::Common: return "COM";
        case Jack::Volts: return "V\xCE\xA9";
        default: return "";
        }
    }
    static const char *forFunction(Function function) {
        switch (live(function)) {
        case Jack::TenAmps: return "COM+10A";
        case Jack::Milliamps: return "COM+mA";
        case Jack::Volts: return "COM+V";
        default: return "";
        }
    }
};
static_assert(Terminals::live(Function::Unknown) == Jack::None && !Terminals::used(Function::Unknown, Jack::Common),
              "an unknown function uses no jack");
static_assert(Terminals::used(Function::MilliampsDc, Jack::Milliamps) && !Terminals::used(Function::MilliampsDc, Jack::Volts) &&
              !Terminals::used(Function::VoltageAc, Jack::TenAmps) && Terminals::used(Function::Temperature, Jack::Volts),
              "only COM and the function's own jack are in use");
} // namespace openosc::dmm
