#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/ag/presets.hpp"
#include <cstdio>

namespace openosc::ui {
// AG mode's menu (MENU in AG, and on entering it). English only for now: the rows are built at run
// time (nameId() Count).
class AgMenu final : public PropertyList {
public:
    enum Row : unsigned { Can250k, Can500k, SensorTest, Simulation, ScopeMenu, AnalyzeMenu, Count };
    const char *title() const override { return "AG MODE"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == SensorTest || row == Simulation || row == ScopeMenu || row == AnalyzeMenu ? PropertyKind::Page : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"CAN bus 250k (J1939/ISOBUS)", "CAN bus 500k", "Sensor test", "Simulation", "Scope channel menu", "Analyze / Display menu"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
// AG > Simulation (the generator standing in for a part), and its pages: a list of fixed rows.
class AgSimulationMenu final : public PropertyList {
public:
    enum Row : unsigned { SensorSimulation, Count };
    const char *title() const override { return "SIMULATION"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned) const override { return PropertyKind::Page; }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (capacity) std::snprintf(output, capacity, "%s", row == SensorSimulation ? "Sensor simulation" : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
class AgSensorSimMenu final : public PropertyList {
public:
    enum Row : unsigned { Sweep5V, CalibrationSteps, Count };
    const char *title() const override { return "SENSOR SIMULATION"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned) const override { return PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (capacity) std::snprintf(output, capacity, "%s", row == Sweep5V ? "5V sensor sweep" : row == CalibrationSteps ? "GEN calibration steps" : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
// AG > Sensor test: the supply and the sensor type, then Start.
class AgSensorMenu final : public PropertyList {
public:
    enum Row : unsigned { Supply, Type, Start, Count };
    AgSensorMenu(ag::Supply supply, ag::SensorType type) : supply_(supply), type_(type) {}
    const char *title() const override { return "SENSOR TEST"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == Start ? PropertyKind::Action : PropertyKind::Choice; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Supply", "Sensor", "Start test"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned row, char *output, size_t capacity) const override {
        if (!capacity) return;
        std::snprintf(output, capacity, "%s", row == Supply ? ag::supplyName(supply_) : row == Type ? ag::sensorName(type_) : "");
    }
    unsigned options(unsigned row) const override {
        return row == Supply ? unsigned(ag::Supply::Count) : row == Type ? unsigned(ag::SensorType::Count) : 0;
    }
    unsigned option(unsigned row) const override { return row == Supply ? unsigned(supply_) : row == Type ? unsigned(type_) : 0; }
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override {
        if (!capacity) return;
        std::snprintf(output, capacity, "%s", row == Supply ? ag::supplyName(ag::Supply(index)) : row == Type ? ag::sensorName(ag::SensorType(index)) : "");
    }
    bool choose(unsigned row, unsigned index) override {
        if (row == Supply && index < unsigned(ag::Supply::Count)) { supply_ = ag::Supply(index); return true; }
        if (row == Type && index < unsigned(ag::SensorType::Count)) { type_ = ag::SensorType(index); return true; }
        return false;
    }
    ag::Supply supply() const { return supply_; }
    ag::SensorType type() const { return type_; }
private:
    ag::Supply supply_;
    ag::SensorType type_;
};
} // namespace openosc::ui

namespace openosc::ui {
// AG: how to connect for the test just picked, before the scope is set up. It opens on its first line;
// MENU on any row goes on, F4 back to the choice. Each line: a short label and what to do.
class AgHookup final : public PropertyList {
public:
    static constexpr unsigned MaxLines = 6;
    // CAN (bitrate) or a sensor test (supply, type).
    static AgHookup can(uint32_t bitrate) {
        AgHookup h(bitrate == 250000 ? "HOOKUP: CAN 250k" : "HOOKUP: CAN 500k");
        h.line("CH1 tip", "CAN-H (9-pin C)");
        h.line("CH2 tip", "CAN-L (9-pin D)");
        h.line("Grounds", "Chassis (9-pin A)");
        h.line("Good", "Idle 2.5V, H 3.5 / L 1.5");
        return h;
    }
    static AgHookup sensor(ag::Supply supply, ag::SensorType type) {
        AgHookup h(type == ag::SensorType::Sweep ? "HOOKUP: SWEEP / POT" : type == ag::SensorType::Temperature ? "HOOKUP: TEMP SENSOR" : "HOOKUP: PRESSURE");
        h.line("CH1 tip", "Back-probe signal wire");
        h.line("Ground", "Sensor ground");
        h.line("Then", type == ag::SensorType::Sweep ? "Move slowly end to end" : type == ag::SensorType::Temperature ? "Wiggle the harness" : "Load and unload system");
        const uint32_t mv = ag::supplyMillivolts(supply);
        const unsigned low = mv / 1000, high = mv * 9 / 1000; // Tenths of a volt: 10 % and 90 % of the supply.
        std::snprintf(h.good_, sizeof h.good_, "%u.%u-%u.%uV, no dropouts", low / 10, low % 10, high / 10, high % 10);
        h.line("Good", nullptr); // good_: this object's own text (a copy keeps its own).
        return h;
    }
    // The generator simulating a 5 V pot / pressure sensor (ag::SweepSim) into the ECU's signal pin.
    static AgHookup sweepSim() {
        AgHookup h("HOOKUP: 5V SENSOR SWEEP");
        h.continueText_ = "MENU: start output";
        h.line("Unplug", "The sensor connector");
        h.line("GEN out", "ECU signal pin");
        h.line("GEN gnd", "Sensor ground pin");
        h.line("Never", "Onto the 5V ref wire");
        h.line("Output", "0.5-4.5V, ~10 s sweep");
        return h;
    }
    unsigned continueRow() const { return lines_; }
    const char *title() const override { return title_; }
    unsigned count() const override { return lines_ + 1; }
    PropertyKind kind(unsigned row) const override { return row < lines_ ? PropertyKind::Info : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (capacity) std::snprintf(output, capacity, "%s", row < lines_ ? labels_[row] : continueText_);
    }
    void value(unsigned row, char *output, size_t capacity) const override {
        if (capacity) std::snprintf(output, capacity, "%s", row < lines_ ? texts_[row] ? texts_[row] : good_ : "");
    }
private:
    explicit AgHookup(const char *title) : title_(title) {}
    void line(const char *label, const char *text) { if (lines_ < MaxLines) { labels_[lines_] = label; texts_[lines_] = text; ++lines_; } }
    const char *title_;
    const char *labels_[MaxLines]{}, *texts_[MaxLines]{};
    unsigned lines_ = 0;
    char good_[32] = {};
    const char *continueText_ = "MENU: continue to scope";
};
} // namespace openosc::ui
