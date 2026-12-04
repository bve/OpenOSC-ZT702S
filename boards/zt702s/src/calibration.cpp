// The ZT702S has no factory record in OpenOSC's layout. The range table measured on the device (scope.c:
// codes per volt and the zero line's PWM) takes its place, as a record the decoder accepts: the user's zero,
// gain and PWM profiles work on top of it and are bound to its CRC.
#include "openosc/acquisition/ranges.hpp"
#include "openosc/calibration/record.hpp"
#include "openosc/data/crc16.hpp"
#include <cmath>
#include <cstring>
extern "C" {
#include "scope.h"
}

namespace openosc {
namespace {
constexpr unsigned GainWords = 168;
double pixelsPerCode(unsigned range) { // 20 pixels per division.
    return 20.0 / (double(scope_ranges[range].codes_per_volt) * scope::VoltageRanges::millivolts(range) / 1000.0);
}
}
uint16_t CalibrationRecord::value(unsigned channel, unsigned row, unsigned column) const {
    if (channel >= Channels || row >= Rows || column >= Columns) return 0;
    const unsigned range = row < SCOPE_RANGES ? row : SCOPE_RANGES - 1;
    const int position = 20 + 20 * int(column);
    const double code = 128 + (80 - position) / pixelsPerCode(range);
    const double compare = scope_zero_steps(int(range), float(code)) * 5.0 / 3.0; // 6000 PWM steps as 0..9999.
    return uint16_t(compare < 0 ? 0 : compare > 9999 ? 9999 : std::lround(compare));
}
uint16_t CalibrationRecord::word(unsigned offset) const {
    if (offset >= RecordBytes || (offset & 1)) return 0;
    const unsigned index = offset / 2;
    if (index < GainWords) return value(index / (Rows * Columns), index / Columns % Rows, index % Columns);
    return index < GainWords + 2 ? CalibrationData::DefaultGainWord : 0; // No interleave correction.
}
bool CalibrationRecord::load(CalibrationData &output, FactoryRecordPolicy) const {
    uint8_t bytes[RecordBytes];
    for (unsigned i = 0; i < RecordBytes; i += 2) {
        const uint16_t w = word(i);
        bytes[i] = uint8_t(w); bytes[i + 1] = uint8_t(w >> 8);
    }
    const uint16_t crc = Crc16::compute(bytes, RecordBytes - 2);
    bytes[RecordBytes - 2] = uint8_t(crc); bytes[RecordBytes - 1] = uint8_t(crc >> 8);
    return output.load(bytes, sizeof bytes, FactoryRecordPolicy::Long);
}
bool CalibrationData::scopeScale(unsigned channel, uint32_t millivolts, int position, double &volts, double &zero,
                                 double displayGain) const {
    return factoryScale(channel) && transfer(this->displayGain(channel), millivolts, position, displayGain, volts, zero);
}
// As the factory's transfer, with each range's own measured codes per volt in place of one gain.
bool CalibrationData::transfer(double gain, uint32_t millivolts, int position, double displayGain, double &volts, double &zero) {
    unsigned range;
    if (!(gain >= 1.0 && gain <= 1.99) || position < 0 || position > 160 || !scope::VoltageRanges::index(millivolts, range) ||
        !(displayGain == 0 || (displayGain >= 1.0 && displayGain <= 1.99))) return false;
    volts = 1.0 / scope_ranges[range].codes_per_volt;
    zero = (80 - position) / pixelsPerCode(range);
    return true;
}
} // namespace openosc
