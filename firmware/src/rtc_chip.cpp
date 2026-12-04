#include "rtc_chip.h"

#include <Wire.h>

#include "pins.h"
#include "sg_core.h"

namespace rtc_chip {

bool read(int64_t* unixSeconds) {
    Wire.beginTransmission(I2C_ADDR_PCF85063);
    Wire.write(static_cast<uint8_t>(sg::kPcf85063TimeRegister));
    if (Wire.endTransmission(false) != 0) return false;  // no answer

    uint8_t reg[sg::kPcf85063TimeBytes];
    const size_t want = sg::kPcf85063TimeBytes;
    if (Wire.requestFrom(static_cast<uint8_t>(I2C_ADDR_PCF85063), want) != want) return false;
    for (uint8_t& value : reg) value = static_cast<uint8_t>(Wire.read());

    sg::RtcTime t;
    if (!sg::decodePcf85063(reg, &t)) return false;  // clock stopped, or rubbish
    *unixSeconds = sg::unixFromRtc(t);
    return true;
}

bool write(int64_t unixSeconds) {
    uint8_t reg[sg::kPcf85063TimeBytes];
    sg::encodePcf85063(unixSeconds, reg);
    Wire.beginTransmission(I2C_ADDR_PCF85063);
    Wire.write(static_cast<uint8_t>(sg::kPcf85063TimeRegister));
    Wire.write(reg, sizeof(reg));
    return Wire.endTransmission() == 0;
}

}  // namespace rtc_chip
