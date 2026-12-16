// AG mode (agricultural build): the MODE cycle's fourth stop, its menus and its scope presets.
#include "openosc/application/controller.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/editors/ag_menu.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace openosc {
// The one path of the MODE key: a measurement (selectMode) and whether AG is shown on it. Leaving AG
// puts back the scope, decoder, readouts and cursors in force when it was entered.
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
        agSaved_.scope = data_.scopeRequest();
        agSaved_.decoder = prefs_.scope.decoder;
        agSaved_.measurements = state_.scope.measurements;
        agSaved_.cursors = uiReady_ ? view_.waveform().options().cursors : plot::CursorOptions{};
        agSaved_.reduction = uiReady_ ? view_.waveform().options().reduction : plot::Reduction::Peak;
        agSaved_.valid = true;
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
    applyMeasurements(agSaved_.measurements, now);
    if (uiReady_) {
        view_.waveform().cursorLines(agSaved_.cursors);
        auto options = view_.waveform().options();
        options.reduction = agSaved_.reduction;
        view_.waveform().configure(options);
        queuePlotSave(now);
    }
}
void ApplicationController::openAgMenu(unsigned row) {
    if (!uiReady_) return;
    openPanel(Panel::Ag, ui::AgMenu(), row);
}
void ApplicationController::agKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    using Menu = ui::AgMenu;
    Menu menu;
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { closePanel(); return; }
    if (outcome != Outcome::Activate && outcome != Outcome::Open) { view_.properties(menu, navigator_); return; }
    const unsigned row = navigator_.row();
    if (row == Menu::SensorTest) { openPanel(Panel::AgSensor, ui::AgSensorMenu(agSupply_, agType_)); return; }
    if (row == Menu::Simulation) { openPanel(Panel::AgSimulation, ui::AgSimulationMenu()); return; }
    if (row == Menu::Can250k || row == Menu::Can500k) { openAgHookup(row == Menu::Can250k ? AgTest::Can250k : AgTest::Can500k); return; }
    closePanel();
    if (row == Menu::ScopeMenu) scopeKeys(Keypad::Menu, now, false, 0);
    // With the guide lines on, F4 steps the cursors and MENU is AG's: Analyze is reached from here.
    if (row == Menu::AnalyzeMenu) openAnalyze(0);
}
// The instructions page of a test (its written steps, in place of a menu).
static ui::AgInstructions instructionsOf(unsigned test, ag::Supply supply, ag::SensorType type) {
    return test == 0 ? ui::AgInstructions::can(250000) : test == 1 ? ui::AgInstructions::can(500000)
         : test == 3 ? ui::AgInstructions::sweepSim() : ui::AgInstructions::sensor(supply, type);
}
void ApplicationController::openAgHookup(AgTest test) {
    agTest_ = test;
    panel_ = Panel::AgHookup;
    agScroll_ = 0; // From the top.
    if (uiReady_) {
        const auto page = instructionsOf(unsigned(test), agSupply_, agType_);
        agScroll_ = view_.textPage(page.title(), page.body(), agScroll_);
    }
}
// UP/DOWN scroll the page, MENU goes on, F4 (or LEFT) goes back to the choice.
void ApplicationController::agHookupKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    if (keys & (Keypad::F4 | Keypad::Left)) {
        if (agTest_ == AgTest::Sensor) openPanel(Panel::AgSensor, ui::AgSensorMenu(agSupply_, agType_), ui::AgSensorMenu::Start);
        else if (agTest_ == AgTest::SweepSim) openPanel(Panel::AgSensorSim, ui::AgSensorSimMenu(), ui::AgSensorSimMenu::Sweep5V);
        else openAgMenu(agTest_ == AgTest::Can250k ? ui::AgMenu::Can250k : ui::AgMenu::Can500k);
        return;
    }
    if (!(keys & Keypad::Menu)) {
        if (keys & Keypad::Up) { if (agScroll_) --agScroll_; }
        else if (keys & Keypad::Down) ++agScroll_;
        else return;
        const auto page = instructionsOf(unsigned(agTest_), agSupply_, agType_);
        agScroll_ = view_.textPage(page.title(), page.body(), agScroll_);
        return;
    }
    closePanel();
    if (agTest_ == AgTest::SweepSim) { startSweepSim(now); return; }
    if (agTest_ == AgTest::Sensor) applyAgSetup(ag::sensorSetup(agSupply_, agType_, data_.scopeRequest(), prefs_.scope.decoder), now);
    else applyAgSetup(ag::canSetup(agTest_ == AgTest::Can250k ? 250000 : 500000, data_.scopeRequest(), prefs_.scope.decoder), now);
}
void ApplicationController::agSensorKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgSensorMenu menu(agSupply_, agType_);
    const auto outcome = navigator_.keys(keys, menu);
    agSupply_ = menu.supply(); agType_ = menu.type(); // A choice taken stays for the next test.
    if (outcome == Outcome::Back) { openAgMenu(ui::AgMenu::SensorTest); return; }
    if (outcome != Outcome::Activate || navigator_.row() != ui::AgSensorMenu::Start) { view_.properties(menu, navigator_); return; }
    openAgHookup(AgTest::Sensor);
}
bool ApplicationController::applyAgSetup(const ag::PresetSetup &preset, uint32_t now) {
    if (state_.mode != MeasurementMode::Oscilloscope) return false;
    if (data_.zeroBusy() || bodeOwns() || !cancelAuto(now)) {
        view_.notify(Tooltip::Unavailable, "AG: the scope is busy", now);
        return false;
    }
    auto setup = preset;
    // The trigger's code from its voltage at the tip, in the scale of the capture the preset makes.
    const auto channel = data_.scopeChannelFor(setup.scope, unsigned(setup.scope.trigger.channel));
    const double ratio = channel.probeDenominator ? double(channel.probeNumerator) / channel.probeDenominator : 1;
    if (channel.calibrated && channel.voltsPerCode > 0 && ratio > 0) {
        const double code = setup.triggerMillivolts / 1000.0 / (channel.voltsPerCode * ratio) + std::round(channel.zeroCode);
        setup.scope.trigger.level = int16_t(std::lround(std::clamp(code, -128.0, 127.0)));
    }
    const bool scope = applyFollowing(setup.scope, now, ScopeApply::Configure, LevelIntent::Set);
    const bool decoder = remoteDecoder(setup.decoder, now);
    if (!scope || !decoder) {
        view_.notify(Tooltip::Critical, "AG setup could not be applied", now);
        return false;
    }
    if (setup.readouts) {
        auto selection = state_.scope.measurements;
        for (unsigned i = 0; i < scope::ReadoutSelection::PerChannel; ++i) selection.values[0][i] = setup.readout[i];
        selection.basis = scope::ReadoutBasis::Screen;
        applyMeasurements(selection, now);
    }
    if (uiReady_) {
        auto cursors = view_.waveform().options().cursors;
        cursors.voltage = setup.guides;
        cursors.time = false;
        if (setup.guides) {
            const auto &f = setup.scope.frontend;
            const uint32_t perDivision = scope::VoltageRanges::Values[f.range[0]] * ratio + .5;
            cursors.channel = 0;
            cursors.yA = ag::levelPermille(setup.guideMillivolts[0], perDivision, f.position[0]);
            cursors.yB = ag::levelPermille(setup.guideMillivolts[1], perDivision, f.position[0]);
        }
        view_.waveform().cursorLines(cursors);
        auto options = view_.waveform().options(); // Sensors: Samples Auto takes out the noise fuzz; CAN keeps Peak.
        options.reduction = setup.smooth ? plot::Reduction::Adaptive : plot::Reduction::Peak;
        view_.waveform().configure(options);
        queuePlotSave(now);
        view_.measurement(state_); // The footer shows the readouts chosen.
    }
    dataRefresh_ = true;
    view_.notify(Tooltip::Done, setup.hint, now);
    return true;
}
// AG > Simulation > Sensor simulation > 5V sensor sweep (its hookup screen, then startSweepSim).
void ApplicationController::agSimulationKeys(uint32_t keys, uint32_t) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgSimulationMenu menu;
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { openAgMenu(ui::AgMenu::Simulation); return; }
    if (outcome == Outcome::Open && navigator_.row() == ui::AgSimulationMenu::SensorSimulation) {
        openPanel(Panel::AgSensorSim, ui::AgSensorSimMenu());
        return;
    }
    view_.properties(menu, navigator_);
}
void ApplicationController::agSensorSimKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgSensorSimMenu menu;
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { openPanel(Panel::AgSimulation, ui::AgSimulationMenu(), ui::AgSimulationMenu::SensorSimulation); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgSensorSimMenu::Sweep5V) { openAgHookup(AgTest::SweepSim); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgSensorSimMenu::CalibrationSteps) { // Bench only: GEN into CH1.
        closePanel();
        startSweepSim(now, true);
        return;
    }
    view_.properties(menu, navigator_);
}
// The simulator plays on GEN: AG is left for the generator screen (MODE then goes on to AG again).
// The table goes in through the same stage as an AWG file, the output off while it is staged.
bool ApplicationController::startSweepSim(uint32_t now, bool calibration) {
    using Stage = generator::ArbitraryBanks::Stage;
    using Sim = ag::SweepSim;
    using Steps = ag::CalibrationSteps;
    const unsigned points = calibration ? Steps::Points : Sim::Points;
    if (data_.zeroBusy() || bodeOwns()) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgGeneratorInUse), now); return false; }
    if (selectStop(MeasurementMode::Generator, false, now) != ModeChange::Selected) {
        view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSwitchMeasurementHardware), now);
        return false;
    }
    auto &output = data_.generator();
    requestGeneratorOutput(false, now);
    const void *owner = &agSaved_;
    if (output.beginArbitrary(owner) != Stage::Ready) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgAwgMemoryInUseOverUsb), now);
        return false;
    }
    for (unsigned i = 0; i < points; ++i)
        if (!output.putArbitrary(owner, i, calibration ? Steps::code(i) : Sim::code(i))) { output.abortArbitrary(owner); return false; }
    if (!commitArbitrary(owner, points, generator::ArbitrarySource::File, now)) {
        output.abortArbitrary(owner);
        view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now);
        return false;
    }
    std::snprintf(awgFile_, sizeof awgFile_, "%s", calibration ? "AG GEN STEPS" : "AG 5V SWEEP");
    awgRevision_ = output.snapshot().arbitraryRevision;
    auto settings = output.settings();
    settings.shape = generator::Shape::Arbitrary;
    settings.amplitudeMillivolts = 2000; // As calibrated (GEN calibration steps at Amplitude 2.0 V).
    settings.arbitrarySamplesPerSecond = calibration ? Steps::SamplesPerSecond : Sim::SamplesPerSecond;
    if (!applyGenerator(settings, now)) { view_.notify(Tooltip::Critical, "Sensor sweep: generator refused the rate", now); return false; }
    if (!requestGeneratorOutput(true, now)) { view_.notify(Tooltip::Critical, "Sensor sweep: output did not turn on", now); return false; }
    if (uiReady_) view_.measurement(state_);
    view_.notify(Tooltip::Done, calibration ? "GEN steps ON: bytes 0,51,102,153,204,255, 2 s each" : "5V sensor sweep ON: F4 turns the output off", now);
    return true;
}
} // namespace openosc
