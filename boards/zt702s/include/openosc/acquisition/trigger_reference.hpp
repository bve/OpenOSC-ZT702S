#pragma once
#include <cstdint>

namespace openosc::scope {
class TriggerReference {
public:
    // DAC1 (12 bits, 3.3 V) over the comparator's threshold, measured on the device against the ADC:
    // code = (DAC - 0x700) / 6.4 + 25.
    static uint16_t dacCode(int16_t signedLevel) {
        const int dac = 0x700 + (int(signedLevel) + 128 - 25) * 32 / 5;
        return uint16_t(dac < 0 ? 0 : dac > 4095 ? 4095 : dac);
    }
};
} // namespace openosc::scope
