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
// AG: the written instructions for the test just picked, shown as a page of text before the scope is
// set up (ApplicationView::textPage). UP/DOWN scroll a long page, MENU goes on, F4 goes back.
class AgInstructions final {
public:
    static AgInstructions can(uint32_t bitrate) {
        AgInstructions page(bitrate == 250000 ? "CAN BUS 250k (J1939 / ISOBUS)" : "CAN BUS 500k");
        page.text("Connect the CH1 probe tip to CAN-H. Connect the CH2 probe tip to CAN-L. Clip both probe grounds "
                  "to chassis ground.\n\n"
                  "A healthy bus idles at about 2.5 V on both lines. When it's active, CAN-H rises to about 3.5 V "
                  "and CAN-L drops to about 1.5 V.\n\n"
                  "Press MENU to set up the scope, or F4 to go back.");
        return page;
    }
    static AgInstructions sensor(ag::Supply supply, ag::SensorType type) {
        using T = ag::SensorType;
        AgInstructions page(type == T::Sweep ? "SENSOR TEST: SWEEP / POT" : type == T::Temperature ? "SENSOR TEST: TEMPERATURE"
                                                                                                    : "SENSOR TEST: PRESSURE");
        const uint32_t mv = ag::supplyMillivolts(supply);
        const unsigned low = mv / 1000, high = mv * 9 / 1000; // Tenths of a volt: 10 % and 90 % of the supply.
        char range[24];
        std::snprintf(range, sizeof range, "%u.%u V and %u.%u V", low / 10, low % 10, high / 10, high % 10);
        const char *check =
            type == T::Sweep ? "Move the sensor slowly from one end of its travel to the other. The signal should rise or "
                               "fall smoothly between %s with no dropouts or spikes."
          : type == T::Temperature ? "Wiggle the harness and connector while you watch the trace. A good sensor gives a "
                                     "steady line between %s with no dropouts."
          : "Load and unload the system. The signal should follow the pressure smoothly between %s with no dropouts.";
        char line[200];
        std::snprintf(line, sizeof line, check, range);
        std::snprintf(page.body_, sizeof page.body_,
                      "Back-probe the sensor's signal wire with the CH1 probe tip. Clip the ground to the sensor ground."
                      "\n\n%s\n\nPress MENU to set up the scope, or F4 to go back.", line);
        return page;
    }
    // The generator simulating a 5 V pot / pressure sensor (ag::SweepSim) into the ECU's signal pin.
    static AgInstructions sweepSim() {
        AgInstructions page("SIMULATE: 5V SENSOR SWEEP");
        page.text("Unplug the sensor's connector. Connect GEN out to the ECU's signal pin, and GEN ground to the "
                  "sensor ground pin.\n\n"
                  "Never connect GEN to the 5 V reference wire.\n\n"
                  "The output sweeps from 0.5 V to 4.5 V over about 10 seconds, then repeats. Press F4 to turn the "
                  "output off.\n\n"
                  "Press MENU to start the output, or F4 to go back.");
        return page;
    }
    const char *title() const { return title_; }
    const char *body() const { return body_; }
private:
    explicit AgInstructions(const char *title) : title_(title) {}
    void text(const char *body) { std::snprintf(body_, sizeof body_, "%s", body); }
    const char *title_;
    char body_[640] = {};
};
} // namespace openosc::ui
