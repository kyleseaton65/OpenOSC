#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/ag/presets.hpp"
#include <cstdio>

namespace openosc::ui {
// AG mode's menu (MENU in AG, and on entering it): the presets, then the scope's own channel menu.
// English only for now: the rows are built at run time (nameId() Count).
class AgMenu final : public PropertyList {
public:
    static constexpr unsigned Presets = unsigned(ag::Preset::Count);
    static constexpr unsigned ScopeMenu = Presets; // The channel/trigger menu MENU opens on the scope.
    static constexpr unsigned Count = Presets + 1;
    const char *title() const override { return "AG MODE"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == ScopeMenu ? PropertyKind::Page : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        if (!capacity) return;
        std::snprintf(output, capacity, "%s", row < Presets ? ag::presetName(ag::Preset(row)) : row == ScopeMenu ? "Scope channel menu" : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
} // namespace openosc::ui
