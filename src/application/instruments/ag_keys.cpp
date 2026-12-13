// AG mode (agricultural build): the MODE cycle's fourth stop, its menu and its scope presets.
#include "openosc/application/controller.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/editors/ag_menu.hpp"
#include <algorithm>
#include <cmath>

namespace openosc {
// The one path of the MODE key: a measurement (selectMode) and whether AG is shown on it. Leaving AG
// puts back the scope and decoder in force when it was entered; entering it keeps them for that.
ApplicationController::ModeChange ApplicationController::selectStop(MeasurementMode mode, bool ag, uint32_t now) {
    const bool wasAg = state_.ag;
    if (wasAg && !ag) leaveAg(now); // On the scope still: its settings back before another measurement.
    state_.ag = ag;                  // Before selectMode's view update: the screen shows AG.
    const auto before = state_.mode;
    const auto change = selectMode(mode, now);
    if (change != ModeChange::Selected) { state_.ag = wasAg && ag; return change; }
    if (before == mode && wasAg != ag) { // The same measurement: selectMode did nothing, the view follows here.
        dropEdit(now);
        state_.settingsOpen = false;
        panel_ = Panel::None;
        dataRefresh_ = true;
        if (uiReady_) view_.measurement(state_);
    }
    if (ag && !wasAg) {
        agSaved_ = {data_.scopeRequest(), prefs_.scope.decoder, true};
        if (uiReady_) openAgMenu();
    }
    return change;
}
void ApplicationController::leaveAg(uint32_t now) {
    if (!agSaved_.valid) return;
    agSaved_.valid = false;
    if (state_.mode != MeasurementMode::Oscilloscope || !cancelAuto(now)) return;
    applyFollowing(agSaved_.scope, now, ScopeApply::Configure, LevelIntent::Set);
    remoteDecoder(agSaved_.decoder, now);
}
void ApplicationController::openAgMenu(unsigned row) {
    if (!uiReady_) return;
    openPanel(Panel::Ag, ui::AgMenu(), row);
}
void ApplicationController::agKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgMenu menu;
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { closePanel(); return; }
    if (outcome != Outcome::Activate && outcome != Outcome::Open) { view_.properties(menu, navigator_); return; }
    const unsigned row = navigator_.row();
    closePanel();
    if (row == ui::AgMenu::ScopeMenu) { scopeKeys(Keypad::Menu, now, false, 0); return; }
    if (row < ui::AgMenu::Presets) applyAgPreset(row, now);
}
bool ApplicationController::applyAgPreset(unsigned preset, uint32_t now) {
    if (preset >= unsigned(ag::Preset::Count) || state_.mode != MeasurementMode::Oscilloscope) return false;
    if (data_.zeroBusy() || bodeOwns() || !cancelAuto(now)) {
        view_.notify(Tooltip::Unavailable, "AG preset: the scope is busy", now);
        return false;
    }
    auto setup = ag::setup(ag::Preset(preset), data_.scopeRequest(), prefs_.scope.decoder);
    // The trigger's code from its voltage at the tip, in the scale of the capture the preset makes.
    const unsigned source = unsigned(setup.scope.trigger.channel);
    const auto channel = data_.scopeChannelFor(setup.scope, source);
    const double ratio = channel.probeDenominator ? double(channel.probeNumerator) / channel.probeDenominator : 1;
    if (channel.calibrated && channel.voltsPerCode > 0 && ratio > 0) {
        const double code = setup.triggerMillivolts / 1000.0 / (channel.voltsPerCode * ratio) + std::round(channel.zeroCode);
        setup.scope.trigger.level = int16_t(std::lround(std::clamp(code, -128.0, 127.0)));
    }
    const bool scope = applyFollowing(setup.scope, now, ScopeApply::Configure, LevelIntent::Set);
    const bool decoder = remoteDecoder(setup.decoder, now);
    if (!scope || !decoder) {
        view_.notify(Tooltip::Critical, "AG preset could not be applied", now);
        return false;
    }
    dataRefresh_ = true;
    view_.notify(Tooltip::Done, ag::presetHint(ag::Preset(preset)), now);
    return true;
}
} // namespace openosc
