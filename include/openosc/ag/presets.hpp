#pragma once
// AG mode (agricultural technicians): the MODE cycle and the scope presets it offers. Pure settings,
// no hardware: the controller applies them (ApplicationController::applyAgSetup).
#include <cstdint>
#include "openosc/instrument/mode.hpp"
#include "openosc/acquisition/request.hpp"
#include "openosc/acquisition/ranges.hpp"
#include "openosc/acquisition/timebases.hpp"
#include "openosc/acquisition/readouts.hpp"
#include "openosc/acquisition/measurements.hpp"
#include "openosc/decode/settings.hpp"

namespace openosc::ag {
// The four places MODE taps through: Scope -> DMM -> GEN -> AG -> Scope. AG runs on the scope hardware
// (later also the generator); it is not a MeasurementMode of its own, so the themes, settings files,
// SCPI and USB profiles keep their three modes.
struct ModeStop {
    MeasurementMode mode = MeasurementMode::Oscilloscope;
    bool ag = false;
};
constexpr ModeStop tap(MeasurementMode mode, bool ag) {
    if (ag) return {MeasurementMode::Oscilloscope, false};
    switch (mode) {
    case MeasurementMode::Oscilloscope: return {MeasurementMode::Multimeter, false};
    case MeasurementMode::Multimeter: return {MeasurementMode::Generator, false};
    default: return {MeasurementMode::Oscilloscope, true}; // From GEN: AG.
    }
}
// MODE held: straight to the multimeter from anywhere.
constexpr ModeStop hold(MeasurementMode, bool) { return {MeasurementMode::Multimeter, false}; }

// Sensor test: the supply sets the scale, the type the time and the readouts.
enum class Supply : uint8_t { V5, V12, V24, Count };
enum class SensorType : uint8_t { Sweep, Temperature, Pressure, Count };
inline const char *supplyName(Supply s) { return s == Supply::V5 ? "5V" : s == Supply::V12 ? "12V" : s == Supply::V24 ? "24V" : ""; }
inline const char *sensorName(SensorType t) {
    return t == SensorType::Sweep ? "Sweep / pot" : t == SensorType::Temperature ? "Temp" : t == SensorType::Pressure ? "Pressure" : "";
}
constexpr uint32_t supplyMillivolts(Supply s) { return s == Supply::V5 ? 5000 : s == Supply::V12 ? 12000 : 24000; }
// V/div so the supply fits with a division to spare: 5 V at 1, 12 V at 2, 24 V at 5.
constexpr uint32_t supplyMillivoltsPerDivision(Supply s) { return s == Supply::V5 ? 1000 : s == Supply::V12 ? 2000 : 5000; }
// Roll timebases (rolling needs 200 ms/div or slower): a sweep 2 s on screen, pressure 5 s, temperature 10 s.
constexpr uint64_t sensorTimebaseNs(SensorType t) {
    return t == SensorType::Sweep ? 200000000ULL : t == SensorType::Pressure ? 500000000ULL : 1000000000ULL;
}

// The V/div at the probe tip, as the nearest range at or above it for the channel's probe ratio.
inline unsigned rangeFor(uint32_t millivoltsAtTip, const ScopeRequest &request, unsigned channel) {
    const double ratio = request.probeDenominator[channel] ? double(request.probeNumerator[channel]) / request.probeDenominator[channel] : 1;
    const double atInput = ratio > 0 ? millivoltsAtTip / ratio : millivoltsAtTip;
    for (unsigned i = 0; i < scope::VoltageRanges::Count; ++i)
        if (scope::VoltageRanges::Values[i] + 1e-6 >= atInput) return i;
    return scope::VoltageRanges::Count - 1;
}
// The channel's zero line `divisionsUp` above the bottom of the 8-division plot (position 0..160 runs
// from the top to the bottom, 20 a division).
constexpr int positionAbove(double divisionsUp) { return int(160 - divisionsUp * 20 + .5); }
// A level's line as cursors take it (thousandths of the plot from the top) on the 8-division plot.
inline uint16_t levelPermille(int32_t millivolts, uint32_t millivoltsPerDivision, int position) {
    const double zero = position * 1000.0 / 160;
    const double line = zero - double(millivolts) / millivoltsPerDivision * 125;
    return uint16_t(line < 0 ? 0 : line > 1000 ? 1000 : line + .5);
}

struct PresetSetup {
    ScopeRequest scope;
    decoding::Settings decoder;
    int32_t triggerMillivolts = 0;         // At the probe tip; the controller turns it into the trigger's code.
    bool readouts = false;                 // Set the CH1 readouts below.
    uint32_t readout[scope::ReadoutSelection::PerChannel]{};
    bool guides = false;                   // Level cursor lines at guideMillivolts on CH1.
    int32_t guideMillivolts[2]{};
    const char *hint = "";                 // Shown once applied: how to connect.
    bool smooth = false;                   // Samples Auto (HD mean on noise around a slow signal), else Peak.
};

// CAN: both lines overlaid at 0.5 V/div, 0 V half a division above the bottom: -0.25..3.75 V shows
// recessive 2.5 V and dominant CAN-H 3.5 V / CAN-L 1.5 V. A frame starts with CAN-H rising.
// `current`: the scope and decoder in force, whose other fields (probe ratios, record memory, the
// decoder's other protocols) the preset keeps.
inline PresetSetup canSetup(uint32_t bitrate, const ScopeRequest &current, const decoding::Settings &decoder) {
    PresetSetup s;
    s.scope = current; s.decoder = decoder;
    auto &f = s.scope.frontend;
    auto &t = s.scope.trigger;
    for (unsigned c = 0; c < 2; ++c) {
        f.enabled[c] = true;
        f.coupling[c] = scope::Coupling::Dc;
        f.range[c] = rangeFor(500, s.scope, c);
        f.position[c] = positionAbove(.5);
    }
    f.interleave = false; f.rangeBoost = false; // Both channels: no interleave.
    s.scope.timebaseNs = scope::Timebases::nearest(bitrate <= 250000 ? 50000 : 20000); // A whole frame across.
    t.type = scope::TriggerType::Edge;
    t.channel = scope::Channel::Ch1;
    t.reject = true;
    t.edge = scope::Edge::Rising;
    t.mode = scope::TriggerMode::Auto; // A dead bus still shows its levels.
    t.position = 100;                   // 10 % pre-trigger: the frame runs across the screen.
    s.triggerMillivolts = 3000;
    s.decoder.enabled = 1;
    s.decoder.protocol = decoding::Protocol::Can;
    s.decoder.view = decoding::View::Split;
    s.decoder.can.source = decoding::CanSource::Difference;
    s.decoder.can.bitrate = bitrate;
    s.decoder.can.samplePointPermille = 875; // J1939-11 / ISO 11783 bit timing.
    s.decoder.can.differenceMv = 700;
    s.hint = "CH1 = CAN-H, CH2 = CAN-L, grounds to chassis";
    return s;
}

// Sensor test: CH1 alone, 0 V a division above the bottom, rolling; guide lines at 10 % and 90 % of the
// supply (0.5 / 4.5 V on 5 V) and min / max / average readouts. The decoder goes off.
inline PresetSetup sensorSetup(Supply supply, SensorType type, const ScopeRequest &current, const decoding::Settings &decoder) {
    PresetSetup s;
    s.scope = current; s.decoder = decoder;
    auto &f = s.scope.frontend;
    auto &t = s.scope.trigger;
    const uint32_t perDivision = supplyMillivoltsPerDivision(supply);
    f.enabled[0] = true; f.enabled[1] = false;
    f.coupling[0] = scope::Coupling::Dc;
    f.range[0] = rangeFor(perDivision, s.scope, 0);
    f.position[0] = positionAbove(1);
    s.scope.timebaseNs = sensorTimebaseNs(type);
    s.scope.rollAuto = true;
    t.type = scope::TriggerType::Edge;
    t.channel = scope::Channel::Ch1;
    t.reject = true;
    t.edge = scope::Edge::Falling;
    t.mode = scope::TriggerMode::Auto; // Auto at 200 ms/div and slower: roll.
    t.position = 500;
    const int32_t low = int32_t(supplyMillivolts(supply) / 10), high = int32_t(supplyMillivolts(supply) * 9 / 10);
    s.triggerMillivolts = low;
    s.decoder.enabled = 0;
    using M = scope::Measurement;
    const M order[3][4] = {{M::Minimum, M::Maximum, M::Mean, M::PeakToPeak},  // Sweep: the dropouts first.
                           {M::Mean, M::Minimum, M::Maximum, M::Off},         // Temperature: the reading first.
                           {M::Mean, M::Minimum, M::Maximum, M::PeakToPeak}}; // Pressure.
    s.readouts = true;
    for (unsigned i = 0; i < scope::ReadoutSelection::PerChannel; ++i) s.readout[i] = unsigned(order[unsigned(type) % 3][i]);
    s.guides = true;
    s.smooth = true;
    s.guideMillivolts[0] = high; s.guideMillivolts[1] = low;
    s.hint = "CH1 = sensor signal, ground clip to sensor ground";
    return s;
}

// Sensor simulation (AG > Simulation > Sensor simulation > 5V sensor sweep): the generator's Arbitrary
// table, a triangle 0.5 V -> 4.5 V -> 0.5 V that a pot or pressure sensor would give, played slowly.
// The ZT706S module plays bytes (code * 255 / 4095). Measured on Kyle's ZT706S with GEN calibration
// steps (2026-12-14, CH1, no load, CSV means): byte 0 -> -0.017 V, 51 -> 1.287, 102 -> 2.573, 153 -> 3.895, and
// 204 and 255 both clip at about 5.13 V. Between the points the table is linear; above 153 it keeps
// the 102..153 slope, which 4.5 V (about byte 176) stays under the clip with.
struct SweepSim {
    static constexpr unsigned Points = 255;                 // The ZT706S module's most.
    static constexpr uint32_t LowMillivolts = 500, HighMillivolts = 4500;
    static constexpr uint32_t SamplesPerSecond = 26;         // 255 points: one sweep up and down in ~9.8 s.
    static constexpr unsigned CalPoints = 4;
    static constexpr double CalByte[CalPoints] = {0, 51, 102, 153};
    static constexpr double CalMillivolts[CalPoints] = {-17, 1287, 2573, 3895};
    static double byteFor(double mv) {
        unsigned k = 0;
        while (k + 2 < CalPoints && mv > CalMillivolts[k + 1]) ++k; // The segment, the last one extended.
        const double t = (mv - CalMillivolts[k]) / (CalMillivolts[k + 1] - CalMillivolts[k]);
        return CalByte[k] + t * (CalByte[k + 1] - CalByte[k]);
    }
    static uint16_t code(unsigned index) {
        const unsigned half = Points / 2;                    // 127: up over 0..127, down over 128..254.
        const double t = index <= half ? double(index) / half : double(Points - 1 - index) / (Points - 1 - half);
        double byte = byteFor(LowMillivolts + t * (HighMillivolts - LowMillivolts));
        byte = byte < 0 ? 0 : byte > 255 ? 255 : byte;
        return uint16_t(byte * 4095.0 / 255 + .5);           // The code whose byte is the nearest one.
    }
};

// Generator calibration steps: six flat levels across the module's whole range (bytes 0, 51, ..., 255),
// 2 s each, to measure its volts per byte where the sweep needs them.
struct CalibrationSteps {
    static constexpr unsigned Points = 252, Steps = 6, PerStep = Points / Steps; // 42 points a step.
    static constexpr uint32_t SamplesPerSecond = 21;                              // 2 s a step, 12 s a cycle.
    static constexpr uint8_t byteOf(unsigned step) { return uint8_t(step * 51); }
    static uint16_t code(unsigned index) {
        const unsigned step = index / PerStep < Steps ? index / PerStep : Steps - 1;
        return uint16_t(byteOf(step) * 4095u / 255u); // Exactly that byte (round(code * 255 / 4095)).
    }
};
} // namespace openosc::ag
