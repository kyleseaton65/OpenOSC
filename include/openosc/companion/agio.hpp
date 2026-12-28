#pragma once
// OpenAG Meter AG I/O board (the ESP32 built with OPENOSC_AG_IO_BOARD): the outputs the instrument
// wants. Command::AgIo request {flags, NMEA baud index, NMEA rate index (low 4 bits) and fix index (high 4), speed (0.1 km/h, 16 bits),
// heading (0.1 degree, 16 bits), latitude, longitude (1e-7 degree, signed 32 bits)}, little-endian;
// reply {result, flags in force}. A module without the board answers Failed.
#include <cstdint>
#include <cstring>

namespace openosc::companion {
enum AgIoFlag : uint8_t {
    AgAmp = 1,  // Relay to the x2.5 amplifier and its 15 V boost on (off: GEN passes straight to OUT).
    AgNmea = 2, // NMEA 0183 GPS sentences (GGA, RMC, VTG) out of the RS-232 port.
};
inline constexpr unsigned AgIoBytes = 15;
inline constexpr uint32_t AgNmeaBauds[] = {4800, 9600, 19200, 38400, 115200};
inline constexpr unsigned AgNmeaBaudCount = sizeof AgNmeaBauds / sizeof *AgNmeaBauds;
inline constexpr uint8_t AgNmeaRates[] = {1, 5, 10}; // Updates a second.
inline constexpr unsigned AgNmeaRateCount = sizeof AgNmeaRates / sizeof *AgNmeaRates;
// The simulated receiver's fix, as GGA's quality. The first is sent as 0, which a module app from before
// the choice accepts; it refuses the others.
struct AgNmeaFix { const char *name; uint8_t quality; };
inline constexpr AgNmeaFix AgNmeaFixes[] = {{"GPS (1)", 1}, {"DGPS / WAAS (2)", 2}, {"RTK fixed (4)", 4}, {"RTK float (5)", 5}};
inline constexpr unsigned AgNmeaFixCount = sizeof AgNmeaFixes / sizeof *AgNmeaFixes;
inline constexpr double AgAmpGain = 2.5;              // 1 + R12/R13 = 1 + 15k/10k.

struct AgIoRequest {
    uint8_t flags = 0, baud = 0, rate = 0, fix = 0;
    uint16_t speedDeciKmh = 0, headingDeci = 0;
    int32_t latitudeE7 = 450000000, longitudeE7 = -930000000;
    bool operator==(const AgIoRequest &o) const {
        return flags == o.flags && baud == o.baud && rate == o.rate && fix == o.fix && speedDeciKmh == o.speedDeciKmh &&
               headingDeci == o.headingDeci && latitudeE7 == o.latitudeE7 && longitudeE7 == o.longitudeE7;
    }
    bool operator!=(const AgIoRequest &o) const { return !(*this == o); }
    bool valid() const {
        return baud < AgNmeaBaudCount && rate < AgNmeaRateCount && fix < AgNmeaFixCount && headingDeci < 3600 && speedDeciKmh <= 9999 &&
               latitudeE7 >= -900000000 && latitudeE7 <= 900000000 && longitudeE7 >= -1800000000 && longitudeE7 <= 1800000000;
    }
};
inline void writeAgIo(uint8_t *out, const AgIoRequest &r) {
    out[0] = r.flags; out[1] = r.baud; out[2] = uint8_t(r.rate | (r.flags & AgNmea ? r.fix << 4 : 0));
    out[3] = uint8_t(r.speedDeciKmh); out[4] = uint8_t(r.speedDeciKmh >> 8);
    out[5] = uint8_t(r.headingDeci); out[6] = uint8_t(r.headingDeci >> 8);
    const uint32_t lat = uint32_t(r.latitudeE7), lon = uint32_t(r.longitudeE7);
    for (unsigned i = 0; i < 4; ++i) { out[7 + i] = uint8_t(lat >> (8 * i)); out[11 + i] = uint8_t(lon >> (8 * i)); }
}
inline AgIoRequest readAgIo(const uint8_t *in) {
    AgIoRequest r;
    r.flags = in[0]; r.baud = in[1]; r.rate = in[2] & 15; r.fix = in[2] >> 4;
    r.speedDeciKmh = uint16_t(in[3] | in[4] << 8);
    r.headingDeci = uint16_t(in[5] | in[6] << 8);
    uint32_t lat = 0, lon = 0;
    for (unsigned i = 0; i < 4; ++i) { lat |= uint32_t(in[7 + i]) << (8 * i); lon |= uint32_t(in[11 + i]) << (8 * i); }
    r.latitudeE7 = int32_t(lat); r.longitudeE7 = int32_t(lon);
    return r;
}
}
