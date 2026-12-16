#pragma once
#include <stdint.h>

namespace rumsnod {

// 10k NTC (B = 3950) on the low side of a divider with a 10k resistor to 3.3 V.
// Returns tenths of a degree C, or kInvalid for an open or shorted sensor.
constexpr int16_t kInvalidTemperature = INT16_MIN;

int16_t thermistorTenthsC(uint32_t raw, uint32_t adcMax = 4095, float beta = 3950.0f,
                          float seriesOhm = 10000.0f, float nominalOhm = 10000.0f);

}  // namespace rumsnod
