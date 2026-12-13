#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/ag/presets.hpp"
#include <cstdio>

namespace openosc::ui {
// AG mode's menu (MENU in AG, and on entering it). English only for now: the rows are built at run
// time (nameId() Count).
class AgMenu final : public PropertyList {
public:
    enum Row : unsigned { Can250k, Can500k, SensorTest, ScopeMenu, Count };
    const char *title() const override { return "AG MODE"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == SensorTest || row == ScopeMenu ? PropertyKind::Page : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"CAN bus 250k (J1939/ISOBUS)", "CAN bus 500k", "Sensor test", "Scope channel menu"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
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
