#pragma once
#include "openosc/board/capabilities.hpp"
#include "openosc/board/gpio.hpp"
#include <cstdint>

namespace openosc::board {
struct Zt702sIdentity {
    static constexpr const char *Name = "ZT702S";
    static constexpr const char *RecoveryProduct = "ZT702S Recovery";
    static constexpr const char *InstrumentProduct = "ZT702S Instruments";
    static constexpr const char *AboutText = "ZT-702S / XE-702S / AT32F403A";
    static constexpr uint32_t ImageBoardId = 0x37303253;
    static constexpr uint32_t FlashEnd = 0x080C0000;
};
// ZOYI ZT-702S / XEAST XE-702S: AT32F403AVGT7 (Cortex-M4F, 224 KiB RAM), one input channel, a
// square generator on the probe terminal (1 kHz while it is off). Its drivers are not the STM32 ones: see boards/zt702s.
struct Zt702s : Zt702sIdentity {
    static constexpr InputPin PowerKey{{Port::E, 2}, Pull::None};
    static constexpr Pin ChargeStatus{Port::C, 11};
    static constexpr bool Pe10LowInGenerator = false;
    // DMM: four digits, 9999 counts. Diode tones through a Wireless Module wired to the buzzer, as on the ZT703S.
    // Equivalent time: Ets's 2048 cells of the 240 MHz timer's period (boards/zt702s/src/ets.cpp).
    static constexpr Capabilities Features{GeneratorDriver::Dac, true, false, DmmCounts::Counts9999, false, true, 8533};
    static constexpr uint16_t BootPowerControlWord = 0;
    static constexpr uint16_t GeneratorControlBits = 0;
};
} // namespace openosc::board
