#include "Thermistor.h"

#include <math.h>

namespace rumsnod {

int16_t thermistorTenthsC(uint32_t raw, uint32_t adcMax, float beta, float seriesOhm, float nominalOhm) {
    // Readings pinned to either rail mean a broken wire or a short.
    if (raw <= adcMax / 100 || raw >= adcMax - adcMax / 100) return kInvalidTemperature;

    float r = seriesOhm * static_cast<float>(raw) / static_cast<float>(adcMax - raw);
    float kelvin = 1.0f / (1.0f / 298.15f + logf(r / nominalOhm) / beta);
    float c = kelvin - 273.15f;
    if (c < -40.0f || c > 85.0f) return kInvalidTemperature;
    return static_cast<int16_t>(lroundf(c * 10.0f));
}

}  // namespace rumsnod
