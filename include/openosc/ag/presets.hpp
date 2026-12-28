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
// Sensor test: the supply sets the scale, the type the time and the readouts.
enum class Supply : uint8_t { V5, V12, V24, Count };
enum class SensorType : uint8_t { Sweep, Temperature, Pressure, Seed, Radar, Flow, Count };
// Seed, radar and flow sensors switch between 0 V and the supply: a triggered square, not a rolling level.
constexpr bool pulseSensor(SensorType t) { return t == SensorType::Seed || t == SensorType::Radar || t == SensorType::Flow; }
inline const char *supplyName(Supply s) { return s == Supply::V5 ? "5V" : s == Supply::V12 ? "12V" : s == Supply::V24 ? "24V" : ""; }
inline const char *sensorName(SensorType t) {
    return t == SensorType::Sweep ? "Sweep / pot" : t == SensorType::Temperature ? "Temp" : t == SensorType::Pressure ? "Pressure"
         : t == SensorType::Seed ? "Seed" : t == SensorType::Radar ? "Radar / speed" : t == SensorType::Flow ? "Flow meter" : "";
}
constexpr uint32_t supplyMillivolts(Supply s) { return s == Supply::V5 ? 5000 : s == Supply::V12 ? 12000 : 24000; }
// V/div so the supply fits with a division to spare: 5 V at 1, 12 V at 2, 24 V at 5.
constexpr uint32_t supplyMillivoltsPerDivision(Supply s) { return s == Supply::V5 ? 1000 : s == Supply::V12 ? 2000 : 5000; }
// Roll timebases (rolling needs 200 ms/div or slower): a sweep 2 s on screen, pressure 5 s, temperature 10 s.
constexpr uint64_t sensorTimebaseNs(SensorType t) {
    return t == SensorType::Sweep ? 200000000ULL : t == SensorType::Pressure ? 500000000ULL : 1000000000ULL;
}
// Pulse sensors, a few cycles across at their usual rates: radar 5 ms/div (44..300 Hz, 1..5+ mph),
// seed 50 ms/div (5..50 seeds/s), flow 100 ms/div (about 1..20 Hz: 20 gpm at 10 PPG is 3.3 Hz).
constexpr uint64_t pulseTimebaseNs(SensorType t) {
    return t == SensorType::Radar ? 5000000ULL : t == SensorType::Seed ? 50000000ULL : 100000000ULL;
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

// NMEA GPS: CH1 on a receiver's serial output, decoded as text, a row a sentence.
struct NmeaPort {
    uint32_t baud = 0;        // 0: measured (the detecting record), then set.
    uint8_t dataBits = 8, parity = 0, stopHalfBits = 2; // As decoding::UartSettings.
    bool ttl = false;         // 0..3.3 / 5 V logic, idle high, else RS-232 (idle negative).
    static constexpr uint64_t DetectTimebaseNs = 5000000; // 24 characters at 4800 baud, 5 points a bit at 115200.
    unsigned bits() const { return 1u + dataBits + (parity ? 1 : 0) + stopHalfBits / 2u; }
};
// Triggered where a burst starts: the end of an idle longer than any run of 1 bits. 300 characters fit
// (GGA, RMC and VTG are about 200), at a dozen points a bit. Normal: a burst stays until the next one.
inline PresetSetup nmeaSetup(const NmeaPort &port, const ScopeRequest &current, const decoding::Settings &decoder) {
    PresetSetup s;
    s.scope = current; s.decoder = decoder;
    auto &f = s.scope.frontend;
    auto &t = s.scope.trigger;
    f.enabled[0] = true; f.enabled[1] = false;
    f.coupling[0] = scope::Coupling::Dc;
    f.range[0] = rangeFor(port.ttl ? 1000 : 5000, s.scope, 0);
    f.position[0] = port.ttl ? positionAbove(1) : 80;
    s.scope.recordPoints = scope::RecordBudget::Default;
    const bool detect = !port.baud;
    const uint32_t baud = detect ? 4800 : port.baud;
    if (detect) s.scope.timebaseNs = NmeaPort::DetectTimebaseNs;
    else {
        const uint64_t perDivision = uint64_t(300) * port.bits() * 1000000000ULL / baud / 9;
        s.scope.timebaseNs = scope::Timebases::nearest(double(perDivision));
        if (s.scope.timebaseNs < perDivision) s.scope.timebaseNs = scope::Timebases::step(s.scope.timebaseNs, 1);
    }
    t.type = scope::TriggerType::Width;
    t.condition = scope::TriggerCondition::Greater;
    t.minimumNs = detect ? 3000000 : uint32_t(30ULL * 1000000000ULL / baud); // Detecting: over a character at 4800 baud.
    t.channel = scope::Channel::Ch1;
    t.reject = true;
    t.edge = port.ttl ? scope::Edge::Rising : scope::Edge::Falling; // The idle pulse's first edge.
    t.mode = scope::TriggerMode::Normal;
    t.position = detect ? 60 : 100;
    s.triggerMillivolts = port.ttl ? 1500 : 0;
    s.decoder.enabled = 1;
    s.decoder.protocol = port.ttl ? decoding::Protocol::Uart : decoding::Protocol::Rs232;
    s.decoder.view = decoding::View::Table;
    s.decoder.channel = 0;
    s.decoder.hysteresis = decoding::Hysteresis::Auto;
    s.decoder.minPulseNs = 0;
    s.decoder.thresholdMv[0] = 1500;
    auto &u = s.decoder.uart;
    u.baud = baud; u.dataBits = port.dataBits; u.parity = port.parity; u.stopHalfBits = port.stopHalfBits;
    u.msbFirst = 0; u.inverted = 0; u.ascii = 1; u.rs232ThresholdMv = 0;
    s.hint = detect ? "GPS: measuring the baud rate..." : "CH1 = GPS TX, ground clip to GPS ground";
    return s;
}
// A measured rate as the standard one within 4 % of it, else as measured.
inline uint32_t standardBaud(uint32_t measured) {
    for (uint32_t b : {2400u, 4800u, 9600u, 14400u, 19200u, 38400u, 57600u, 115200u, 230400u, 460800u})
        if (measured > b - b / 25 && measured < b + b / 25) return b;
    return measured;
}

// Sensor test: CH1 alone, 0 V a division above the bottom, rolling; guide lines at 10 % and 90 % of the
// supply (0.5 / 4.5 V on 5 V) and min / max / average readouts. The decoder goes off.
inline PresetSetup pulseSetup(Supply supply, SensorType type, const ScopeRequest &current, const decoding::Settings &decoder);
inline PresetSetup sensorSetup(Supply supply, SensorType type, const ScopeRequest &current, const decoding::Settings &decoder) {
    if (pulseSensor(type)) return pulseSetup(supply, type, current, decoder);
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
// Seed / radar / flow: CH1 alone, 0 V a division above the bottom, triggered on the rising edge at half
// the supply; frequency, duty, max and min readouts; guide lines at 10 % and 90 % of the supply (a good
// sensor swings past both).
inline PresetSetup pulseSetup(Supply supply, SensorType type, const ScopeRequest &current, const decoding::Settings &decoder) {
    PresetSetup s;
    s.scope = current; s.decoder = decoder;
    auto &f = s.scope.frontend;
    auto &t = s.scope.trigger;
    f.enabled[0] = true; f.enabled[1] = false;
    f.coupling[0] = scope::Coupling::Dc;
    f.range[0] = rangeFor(supplyMillivoltsPerDivision(supply), s.scope, 0);
    f.position[0] = positionAbove(1);
    s.scope.timebaseNs = pulseTimebaseNs(type);
    t.type = scope::TriggerType::Edge;
    t.channel = scope::Channel::Ch1;
    t.reject = true;
    t.edge = scope::Edge::Rising;
    t.mode = scope::TriggerMode::Auto; // Waits a record (up to 1 s) for a pulse; a dead sensor shows its flat level.
    t.position = 200; // 20 % pre-trigger.
    s.triggerMillivolts = int32_t(supplyMillivolts(supply) / 2);
    s.decoder.enabled = 0;
    using M = scope::Measurement;
    const M order[4] = {M::Frequency, M::Duty, M::Maximum, M::Minimum};
    s.readouts = true;
    for (unsigned i = 0; i < scope::ReadoutSelection::PerChannel; ++i) s.readout[i] = unsigned(order[i]);
    s.guides = true;
    s.smooth = false;
    s.guideMillivolts[0] = int32_t(supplyMillivolts(supply) * 9 / 10); s.guideMillivolts[1] = int32_t(supplyMillivolts(supply) / 10);
    s.hint = "CH1 = sensor signal, ground clip to sensor ground";
    return s;
}

// Flow meter / encoder test: the bare part on the bench, powered from OUT (Power) or from elsewhere.
enum class BenchPart : uint8_t { Flow, Encoder, EncoderAB, Count };
enum class BenchPower : uint8_t { V5, V12, Off, Count };
struct BenchTest { BenchPart part = BenchPart::Flow; BenchPower power = BenchPower::V5; }; // 5 V first: 12 V can kill a 5 V part.
inline const char *benchPartName(BenchPart p) {
    return p == BenchPart::Flow ? "Flow meter" : p == BenchPart::Encoder ? "Encoder" : p == BenchPart::EncoderAB ? "Encoder A + B (2 channels)" : "";
}
inline const char *benchPowerName(BenchPower p) {
    return p == BenchPower::V5 ? "5 V" : p == BenchPower::V12 ? "12 V (Amp)" : p == BenchPower::Off ? "Off (own supply)" : "";
}
// As the pulse sensors, an encoder at 10 ms/div; A + B puts CH1 (A) over CH2 (B), so their order shows.
inline PresetSetup benchSetup(const BenchTest &test, const ScopeRequest &current, const decoding::Settings &decoder) {
    const Supply supply = test.power == BenchPower::V5 ? Supply::V5 : Supply::V12;
    PresetSetup s = pulseSetup(supply, SensorType::Flow, current, decoder);
    s.hint = "CH1 = signal, ground clip to sensor ground";
    if (test.part == BenchPart::Flow) return s;
    s.scope.timebaseNs = 10000000ULL;
    if (test.part == BenchPart::Encoder) return s;
    auto &f = s.scope.frontend;
    f.enabled[1] = true;
    f.interleave = false; f.rangeBoost = false; // Both channels: no interleave.
    for (unsigned c = 0; c < 2; ++c) {
        f.coupling[c] = scope::Coupling::Dc;
        f.range[c] = rangeFor(supply == Supply::V5 ? 2000 : 5000, s.scope, c); // The supply in 2.5 divisions.
        f.position[c] = positionAbove(c ? 1 : 4.5);
    }
    s.guides = false;
    s.hint = "CH1 = A, CH2 = B, ground clips to encoder ground";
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
    // The module glitches on byte 31: CAP00006 (2026-12-27, 0-10 V sweep through the Amp) shows
    // 1-sample spikes to about byte 63 (31 with bit 5 set) every ~1.3 ms while it plays 31, at the same
    // level going down and up, and none on its neighbours. A table never plays it: 32 instead.
    static constexpr double avoid(double byte) { return byte >= 30.5 && byte < 31.5 ? 32 : byte; }
    static uint16_t code(unsigned index) {
        const unsigned half = Points / 2;                    // 127: up over 0..127, down over 128..254.
        const double t = index <= half ? double(index) / half : double(Points - 1 - index) / (Points - 1 - half);
        double byte = byteFor(LowMillivolts + t * (HighMillivolts - LowMillivolts));
        byte = avoid(byte < 0 ? 0 : byte > 255 ? 255 : byte);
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
