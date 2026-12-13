#pragma once
// AG mode (agricultural technicians): the MODE cycle and the scope presets it offers. Pure settings,
// no hardware: the controller applies them (ApplicationController::applyAgPreset).
#include <cstdint>
#include "openosc/instrument/mode.hpp"
#include "openosc/acquisition/request.hpp"
#include "openosc/acquisition/ranges.hpp"
#include "openosc/acquisition/timebases.hpp"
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

enum class Preset : uint8_t { Can250k, Can500k, Sensor5V, Count };
inline const char *presetName(Preset preset) {
    switch (preset) {
    case Preset::Can250k: return "CAN bus 250k (J1939/ISOBUS)";
    case Preset::Can500k: return "CAN bus 500k";
    case Preset::Sensor5V: return "5V sensor";
    default: return "";
    }
}
inline const char *presetHint(Preset preset) {
    switch (preset) {
    case Preset::Can250k:
    case Preset::Can500k: return "CH1 = CAN-H, CH2 = CAN-L, grounds to chassis";
    case Preset::Sensor5V: return "CH1 = sensor signal, ground to sensor ground";
    default: return "";
    }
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

struct PresetSetup {
    ScopeRequest scope;
    decoding::Settings decoder;
    int32_t triggerMillivolts = 0; // At the probe tip; the controller turns it into the trigger's code.
};
// `current`: the scope and decoder in force, whose other fields (probe ratios, record memory,
// interleave, the decoder's other protocols) the preset keeps.
inline PresetSetup setup(Preset preset, const ScopeRequest &current, const decoding::Settings &decoder) {
    PresetSetup s{current, decoder, 0};
    auto &f = s.scope.frontend;
    auto &t = s.scope.trigger;
    t.type = scope::TriggerType::Edge;
    t.channel = scope::Channel::Ch1;
    t.reject = true;
    switch (preset) {
    case Preset::Can250k:
    case Preset::Can500k:
        // Both lines overlaid at 0.5 V/div, 0 V half a division above the bottom: -0.25..3.75 V shows
        // recessive 2.5 V and dominant CAN-H 3.5 V / CAN-L 1.5 V. A frame starts with CAN-H rising.
        for (unsigned c = 0; c < 2; ++c) {
            f.enabled[c] = true;
            f.coupling[c] = scope::Coupling::Dc;
            f.range[c] = rangeFor(500, s.scope, c);
            f.position[c] = positionAbove(.5);
        }
        f.interleave = false; f.rangeBoost = false;
        s.scope.timebaseNs = scope::Timebases::nearest(preset == Preset::Can250k ? 50000 : 20000);
        t.edge = scope::Edge::Rising;
        t.mode = scope::TriggerMode::Auto; // A dead bus still shows its levels.
        t.position = 100;                   // 10 % pre-trigger: the frame runs across the screen.
        s.triggerMillivolts = 3000;
        s.decoder.enabled = 1;
        s.decoder.protocol = decoding::Protocol::Can;
        s.decoder.view = decoding::View::Split;
        s.decoder.can.source = decoding::CanSource::Difference;
        s.decoder.can.bitrate = preset == Preset::Can250k ? 250000 : 500000;
        s.decoder.can.samplePointPermille = 875; // J1939-11 / ISO 11783 bit timing.
        s.decoder.can.differenceMv = 700;
        break;
    case Preset::Sensor5V:
        // CH1 alone at 1 V/div, 0 V a division above the bottom (-1..7 V): the 5 V reference and a
        // dropout to 0 both stay on screen. 200 ms/div rolls, to watch a sensor while it is swept.
        f.enabled[0] = true; f.enabled[1] = false;
        f.coupling[0] = scope::Coupling::Dc;
        f.range[0] = rangeFor(1000, s.scope, 0);
        f.position[0] = positionAbove(1);
        s.scope.timebaseNs = 200000000;
        s.scope.rollAuto = true;
        t.edge = scope::Edge::Falling;
        t.mode = scope::TriggerMode::Auto;
        t.position = 500;
        s.triggerMillivolts = 500; // Below the usual 0.5 V floor: the edge of a dropout.
        s.decoder.enabled = 0;
        break;
    default: break;
    }
    return s;
}
} // namespace openosc::ag
