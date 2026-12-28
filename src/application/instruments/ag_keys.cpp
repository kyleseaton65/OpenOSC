// AG tools (agricultural build): the MENU chooser of the Scope and the Generator, their AG menus and presets.
#include "openosc/application/controller.hpp"
#include "openosc/companion/link.hpp"
#include "openosc/platform/input.hpp"
#include "openosc/ui/editors/ag_menu.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace openosc {
// MENU on the Scope or the Generator. The cursor starts on the row last taken there.
void ApplicationController::openAgChoice(unsigned row) {
    if (!uiReady_) return;
    const bool generator = state_.mode == MeasurementMode::Generator;
    openPanel(Panel::AgChoice, ui::AgChoiceMenu(generator), row < ui::AgChoiceMenu::Count ? row : agChoiceRow_[generator]);
}
void ApplicationController::agChoiceKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    using Menu = ui::AgChoiceMenu;
    const bool generator = state_.mode == MeasurementMode::Generator;
    Menu menu(generator);
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { closePanel(); return; }
    if (outcome != Outcome::Activate && outcome != Outcome::Open) { view_.properties(menu, navigator_); return; }
    const unsigned row = navigator_.row();
    agChoiceRow_[generator] = uint8_t(row);
    if (row == Menu::AgTools) { if (generator) openAgSimulation(); else openAgMenu(); return; }
    closePanel();
    if (row == Menu::OwnMenu) ownMenu(now);
    else if (row == Menu::Restore) restoreDefaults(now);
}
// The instrument's own MENU, as without the chooser.
void ApplicationController::ownMenu(uint32_t now) {
    if (state_.mode == MeasurementMode::Generator) generatorKeys(Keypad::Menu, now);
    else if (decoderScreen()) decoderKeys(Keypad::Menu, now);
    else scopeKeys(Keypad::Menu, now, false, 0);
    dataRefresh_ = true;
}
// MENU > Restore default settings. Scope: the default timebase, ranges, positions, trigger and record,
// decoder off, the default readouts, no cursor lines and Peak; the probe ratios and CH1 interleave are
// kept (the probe on the lead, and the board's own setting). Generator: output off, the AG I/O board back
// to Direct with its NMEA off, and the default waveform (1 kHz sine).
void ApplicationController::restoreDefaults(uint32_t now) {
    if (state_.mode == MeasurementMode::Generator) {
        requestGeneratorOutput(false, now); // Also the AG board's relay back to Direct.
        if (agIo_.flags) { agIo_.flags = 0; sendAgIo(now); }
        if (!applyGenerator(generator::Settings{}, now)) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgGeneratorInUse), now); return; }
        awgFile_[0] = 0;
        view_.notify(Tooltip::Done, "Generator settings restored to defaults", now);
        return;
    }
    if (data_.zeroBusy() || bodeOwns() || !cancelAuto(now)) { view_.notify(Tooltip::Unavailable, "The scope is busy", now); return; }
    if (agPowerVolts()) requestGeneratorOutput(false, now); // The part on OUT loses its power too.
    const auto current = data_.scopeRequest();
    ScopeRequest request;
    request.frontend.interleave = current.frontend.interleave;
    request.frontend.rangeBoost = current.frontend.rangeBoost;
    for (unsigned i = 0; i < 2; ++i) { request.probeNumerator[i] = current.probeNumerator[i]; request.probeDenominator[i] = current.probeDenominator[i]; }
    const bool scope = applyFollowing(request, now, ScopeApply::Configure, LevelIntent::Set);
    const bool decoder = remoteDecoder(decoding::Settings{}, now);
    applyMeasurements(scope::ReadoutSelection{}, now);
    if (uiReady_) {
        view_.waveform().cursorLines(plot::CursorOptions{});
        auto options = view_.waveform().options();
        options.reduction = plot::Reduction::Peak;
        view_.waveform().configure(options);
        queuePlotSave(now);
    }
    state_.ag = false; // The AG status badge goes with the preset.
    if (uiReady_) view_.measurement(state_);
    dataRefresh_ = true;
    view_.notify(scope && decoder ? Tooltip::Done : Tooltip::Critical, scope && decoder ? "Scope settings restored to defaults" : "Scope defaults could not all be applied", now);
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
    if (outcome == Outcome::Back) { openAgChoice(ui::AgChoiceMenu::AgTools); return; }
    if (outcome != Outcome::Activate && outcome != Outcome::Open) { view_.properties(menu, navigator_); return; }
    const unsigned row = navigator_.row();
    if (row == Menu::SensorTest) { openPanel(Panel::AgSensor, ui::AgSensorMenu(agSupply_, agType_)); return; }
    if (row == Menu::Bench) { openAgBench(); return; }
    if (row == Menu::NmeaGps) { openPanel(Panel::AgNmea, ui::AgNmeaMenu(agNmea_)); return; }
    if (row == Menu::Can250k || row == Menu::Can500k) { openAgHookup(row == Menu::Can250k ? AgTest::Can250k : AgTest::Can500k); return; }
    closePanel();
    // With the guide lines on, F4 steps the cursors: Analyze is reached from here too.
    if (row == Menu::AnalyzeMenu) openAnalyze(0);
}
// The instructions page of a test (its written steps, in place of a menu).
static ui::AgInstructions instructionsOf(unsigned test, ag::Supply supply, ag::SensorType type, const ui::AgPulseSetup &pulse, const ag::NmeaPort &nmea, const ag::BenchTest &bench) {
    switch (test) {
    case 0: return ui::AgInstructions::can(250000);
    case 1: return ui::AgInstructions::can(500000);
    case 3: return ui::AgInstructions::sweepSim();
    case 4: return ui::AgInstructions::sweep10V();
    case 5: return ui::AgInstructions::switch12V();
    case 6: return ui::AgInstructions::pulses(pulse);
    case 7: return ui::AgInstructions::gps();
    case 8: return ui::AgInstructions::steady12V();
    case 9: return ui::AgInstructions::nmea(nmea);
    case 10: return ui::AgInstructions::bench(bench);
    default: return ui::AgInstructions::sensor(supply, type);
    }
}
void ApplicationController::openAgHookup(AgTest test) {
    agTest_ = test;
    panel_ = Panel::AgHookup;
    agScroll_ = 0; // From the top.
    if (uiReady_) {
        const auto page = instructionsOf(unsigned(test), agSupply_, agType_, agPulse_, agNmea_, agBench_);
        agScroll_ = view_.textPage(page.title(), page.body(), agScroll_);
    }
}
// UP/DOWN scroll the page, MENU goes on, F4 (or LEFT) goes back to the choice.
void ApplicationController::agHookupKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    if (keys & (Keypad::F4 | Keypad::Left)) {
        if (agTest_ == AgTest::Sensor) openPanel(Panel::AgSensor, ui::AgSensorMenu(agSupply_, agType_), ui::AgSensorMenu::Start);
        else if (agTest_ == AgTest::SweepSim) openPanel(Panel::AgSensorSim, ui::AgSensorSimMenu(), ui::AgSensorSimMenu::Sweep5V);
        else if (agTest_ == AgTest::Sweep10V) openPanel(Panel::AgSensorSim, ui::AgSensorSimMenu(), ui::AgSensorSimMenu::Sweep10V);
        else if (agTest_ == AgTest::Switch12V) openAgSimulation(ui::AgSimulationMenu::Switch12V);
        else if (agTest_ == AgTest::Steady12V) openAgSimulation(ui::AgSimulationMenu::Steady12V);
        else if (agTest_ == AgTest::Pulses) { const ui::AgPulseMenu menu(agPulse_, agPulseRunning()); openPanel(Panel::AgPulse, menu, menu.startRow()); }
        else if (agTest_ == AgTest::Nmea) openPanel(Panel::AgNmea, ui::AgNmeaMenu(agNmea_), ui::AgNmeaMenu::Start);
        else if (agTest_ == AgTest::Gps) openAgGps(ui::AgGpsMenu::Hookup);
        else if (agTest_ == AgTest::Bench) openAgBench(ui::AgBenchMenu::Start);
        else openAgMenu(agTest_ == AgTest::Can250k ? ui::AgMenu::Can250k : ui::AgMenu::Can500k);
        return;
    }
    if (!(keys & Keypad::Menu)) {
        if (keys & Keypad::Up) { if (agScroll_) --agScroll_; }
        else if (keys & Keypad::Down) ++agScroll_;
        else return;
        const auto page = instructionsOf(unsigned(agTest_), agSupply_, agType_, agPulse_, agNmea_, agBench_);
        agScroll_ = view_.textPage(page.title(), page.body(), agScroll_);
        return;
    }
    if (agTest_ == AgTest::Gps) { openAgGps(ui::AgGpsMenu::Hookup); return; } // A page to read only.
    closePanel();
    if (agTest_ == AgTest::SweepSim) { startAgWave(AgWave::Sweep5V, now); return; }
    if (agTest_ == AgTest::Sweep10V) { startAgWave(AgWave::Sweep10V, now); return; }
    if (agTest_ == AgTest::Switch12V) { startAgWave(AgWave::Switch12V, now); return; }
    if (agTest_ == AgTest::Steady12V) { startAgWave(AgWave::Steady12V, now); return; }
    if (agTest_ == AgTest::Pulses) { startAgWave(AgWave::Pulses, now); return; }
    if (agTest_ == AgTest::Nmea) { startAgNmea(now); return; }
    if (agTest_ == AgTest::Bench) { startAgBench(now); return; }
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
void ApplicationController::openAgBench(unsigned row) {
    openPanel(Panel::AgBench, ui::AgBenchMenu(agBench_, agPowerVolts(), companion::link().agIoState()), row);
}
unsigned ApplicationController::agPowerVolts() const {
    const auto &output = data_.generator();
    if (!output.enabled() || output.settings().shape != generator::Shape::Arbitrary) return 0;
    return !std::strcmp(awgFile_, "AG POWER 5V") ? 5 : !std::strcmp(awgFile_, "AG POWER 12V") && agAmp() ? 12 : 0;
}
void ApplicationController::agBenchKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    using Menu = ui::AgBenchMenu;
    Menu menu(agBench_, agPowerVolts(), companion::link().agIoState());
    const auto outcome = navigator_.keys(keys, menu);
    agBench_ = menu.test(); // The choice alone changes nothing on OUT: Start does.
    if (outcome == Outcome::Back) { openAgMenu(ui::AgMenu::Bench); return; }
    if (outcome == Outcome::Activate && navigator_.row() == Menu::Start) { openAgHookup(AgTest::Bench); return; }
    if (outcome == Outcome::Activate && navigator_.row() == Menu::PowerOff) {
        const bool on = agPowerVolts();
        const bool off = !on || requestGeneratorOutput(false, now);
        view_.notify(off ? Tooltip::Done : Tooltip::Critical, !on ? "Sensor power is already off" : off ? "Sensor power off" : "Sensor power did not turn off", now);
        openAgBench(Menu::PowerOff);
        return;
    }
    view_.properties(menu, navigator_);
}
void ApplicationController::startAgBench(uint32_t now) {
    if (state_.mode != MeasurementMode::Oscilloscope) return;
    const unsigned wanted = agBench_.power == ag::BenchPower::V5 ? 5 : agBench_.power == ag::BenchPower::V12 ? 12 : 0;
    if (agPowerVolts() != wanted) {
        if (agPowerVolts() || agAmp()) requestGeneratorOutput(false, now);
        // Never 5 V through an amplifier still switched in: it would put over 12 V on a 5 V part.
        if (wanted == 5 && companion::link().agAmpEngaged()) {
            view_.notify(Tooltip::Unavailable, "Amplifier not confirmed off yet: start again in a few seconds", now);
            return;
        }
        if (wanted && !startAgWave(wanted == 5 ? AgWave::Power5V : AgWave::Power12V, now)) return;
    }
    if (!applyAgSetup(ag::benchSetup(agBench_, data_.scopeRequest(), prefs_.scope.decoder), now) || !wanted) return;
    view_.notify(Tooltip::Done, wanted == 5 ? "OUT = 5 V sensor power. Turn it off in the test's menu" : "OUT = 12 V sensor power. Turn it off in the test's menu", now);
}
void ApplicationController::agNmeaKeys(uint32_t keys, uint32_t) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgNmeaMenu menu(agNmea_);
    const auto outcome = navigator_.keys(keys, menu);
    agNmea_ = menu.port();
    if (outcome == Outcome::Back) { openAgMenu(ui::AgMenu::NmeaGps); return; }
    if (outcome != Outcome::Activate || navigator_.row() != ui::AgNmeaMenu::Start) { view_.properties(menu, navigator_); return; }
    openAgHookup(AgTest::Nmea);
}
void ApplicationController::startAgNmea(uint32_t now) {
    agBaud_ = {};
    if (data_.scopeHeld()) { view_.notify(Tooltip::Unavailable, "The scope is on HOLD: press HOLD to run, then start again", now); return; }
    if (!applyAgSetup(ag::nmeaSetup(agNmea_, data_.scopeRequest(), prefs_.scope.decoder), now) || agNmea_.baud) return;
    agBaud_.on = true; agBaud_.began = now; agBaud_.hash = prefs_.scope.decoder.hash();
}
bool ApplicationController::agBaudTake(scope::FrameLease &frame) {
    const auto &m = frame.view().metadata();
    if (prefs_.scope.decoder.hash() != agBaud_.hash) return false; // Settings changed: agBaudPoll ends it.
    if (agBaud_.searching || m.timebaseNs != ag::NmeaPort::DetectTimebaseNs || (agBaud_.seen && m.sequence == agBaud_.sequence)) return true;
    agBaud_.sequence = m.sequence;
    if (decoder_.searchBaud(frame)) agBaud_.searching = agBaud_.seen = true;
    return true;
}
// Out of line: its presets stay out of the display pass's frame.
[[gnu::noinline]] void ApplicationController::agBaudPoll(uint32_t now) {
    using State = decoding::DecodeJob::BaudSearch::State;
    // The decoder went off or was set by hand, or the time base was changed: that wins.
    if (!prefs_.scope.decoder.enabled || prefs_.scope.decoder.hash() != agBaud_.hash ||
        data_.scopeRequest().timebaseNs != ag::NmeaPort::DetectTimebaseNs) { agBaud_ = {}; return; }
    if (agBaud_.searching) {
        const auto state = decoder_.baudSearch().state;
        if (state == State::Running) return;
        agBaud_.searching = false;
        if (state == State::Done && baudHintReady()) {
            auto port = agNmea_; // The menu keeps Auto detect.
            port.baud = ag::standardBaud(decoder_.baudSearch().hint.baud);
            agBaud_ = {};
            if (!applyAgSetup(ag::nmeaSetup(port, data_.scopeRequest(), prefs_.scope.decoder), now)) return;
            char text[48];
            std::snprintf(text, sizeof text, "GPS found at %lu baud", (unsigned long)port.baud);
            view_.notify(Tooltip::Done, text, now);
            return;
        }
    }
    if (uint32_t(now - agBaud_.began) < AgBaud::WaitMs) return;
    const bool seen = agBaud_.seen;
    agBaud_ = {};
    view_.notify(Tooltip::Unavailable, seen ? "Data seen, but no sure baud rate: check the parity, data bits and signal type"
                                            : "No GPS data on CH1: check the hookup and the signal type", now);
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
    state_.ag = true; // The Scope's AG status badge, until Restore default settings.
    if (uiReady_) view_.measurement(state_);
    dataRefresh_ = true;
    view_.notify(Tooltip::Done, setup.hint, now);
    return true;
}
void ApplicationController::openAgSimulation(unsigned row) {
    openPanel(Panel::AgSimulation, ui::AgSimulationMenu(agAmp(), companion::link().agIoState()), row);
}
void ApplicationController::openAgGps(unsigned row) {
    const bool on = agIo_.flags & companion::AgNmea;
    openPanel(Panel::AgGps, ui::AgGpsMenu(on, agIo_.baud, agIo_.rate, agIo_.fix, agGpsSpeed_, agGpsHeading_, companion::link().agIoState()), row);
}
// The AG I/O board's outputs to the Wireless Module, waking it first when it is off.
void ApplicationController::sendAgIo(uint32_t now) {
    auto &link = companion::link();
    agIo_.speedDeciKmh = ui::agGpsDeciKmh(agGpsSpeed_);
    agIo_.headingDeci = uint16_t((agGpsHeading_ % ui::AgGpsHeadingCount) * 450);
    link.agIo(agIo_);
    if (agIo_.flags && !link.active() && !link.start())
        view_.notify(Tooltip::Unavailable, "AG I/O board: Wireless Module is busy", now);
}
// AG > Simulation: the generator's output path, and the simulations.
void ApplicationController::agSimulationKeys(uint32_t keys, uint32_t) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgSimulationMenu menu(agAmp(), companion::link().agIoState());
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { openAgChoice(ui::AgChoiceMenu::AgTools); return; }
    const unsigned row = navigator_.row();
    if (outcome == Outcome::Open && row == ui::AgSimulationMenu::SensorSimulation) { openPanel(Panel::AgSensorSim, ui::AgSensorSimMenu()); return; }
    if (outcome == Outcome::Open && (row == ui::AgSimulationMenu::Pulses || row == ui::AgSimulationMenu::Seed || row == ui::AgSimulationMenu::Flow)) {
        agPulse_.kind = row == ui::AgSimulationMenu::Seed ? ui::AgPulseKind::Seed : row == ui::AgSimulationMenu::Flow ? ui::AgPulseKind::Flow : ui::AgPulseKind::Speed;
        openPanel(Panel::AgPulse, ui::AgPulseMenu(agPulse_, agPulseRunning()));
        return;
    }
    if (outcome == Outcome::Open && row == ui::AgSimulationMenu::Gps) { openAgGps(); return; }
    if (outcome == Outcome::Activate && row == ui::AgSimulationMenu::Switch12V) { openAgHookup(AgTest::Switch12V); return; }
    if (outcome == Outcome::Activate && row == ui::AgSimulationMenu::Steady12V) { openAgHookup(AgTest::Steady12V); return; }
    view_.properties(menu, navigator_);
}
void ApplicationController::agSensorSimKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    ui::AgSensorSimMenu menu;
    const auto outcome = navigator_.keys(keys, menu);
    if (outcome == Outcome::Back) { openAgSimulation(ui::AgSimulationMenu::SensorSimulation); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgSensorSimMenu::Sweep5V) { openAgHookup(AgTest::SweepSim); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgSensorSimMenu::Sweep10V) { openAgHookup(AgTest::Sweep10V); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgSensorSimMenu::CalibrationSteps) { // Bench only: GEN into CH1.
        closePanel();
        startAgWave(AgWave::CalibrationSteps, now);
        return;
    }
    view_.properties(menu, navigator_);
}
bool ApplicationController::agPulseRunning() const {
    return !std::strcmp(awgFile_, "AG PULSES") && data_.generator().enabled();
}
// Samples per second for a pulse frequency: AgPulsePoints per cycle, so 0.005 Hz steps.
static uint32_t pulseRate(double hz) { return uint32_t(hz * 200 + .5); }
void ApplicationController::agPulseKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    const bool running = agPulseRunning();
    ui::AgPulseMenu menu(agPulse_, running);
    const auto outcome = navigator_.keys(keys, menu);
    const double before = agPulse_.hz();
    const bool levelChanged = menu.setup().twelve != agPulse_.twelve;
    agPulse_ = menu.setup();
    // Live: a running output follows the speed or frequency (only the sample rate changes).
    if (running && levelChanged) startAgWave(AgWave::Pulses, now);
    else if (running && agPulse_.hz() != before) {
        auto settings = data_.generator().settings();
        settings.arbitrarySamplesPerSecond = pulseRate(agPulse_.hz());
        if (!applyGenerator(settings, now)) view_.notify(Tooltip::Critical, "AG: generator refused that frequency", now);
    }
    if (outcome == Outcome::Back) {
        openAgSimulation(agPulse_.kind == ui::AgPulseKind::Seed ? ui::AgSimulationMenu::Seed : agPulse_.kind == ui::AgPulseKind::Flow ? ui::AgSimulationMenu::Flow : ui::AgSimulationMenu::Pulses);
        return;
    }
    if (outcome == Outcome::Activate && menu.at(navigator_.row()) == ui::AgPulseMenu::Start) { openAgHookup(AgTest::Pulses); return; }
    view_.properties(menu, navigator_);
}
void ApplicationController::agGpsKeys(uint32_t keys, uint32_t now) {
    if (!keys) return;
    using Outcome = ui::PropertyNavigator::Outcome;
    const bool wasOn = agIo_.flags & companion::AgNmea;
    ui::AgGpsMenu menu(wasOn, agIo_.baud, agIo_.rate, agIo_.fix, agGpsSpeed_, agGpsHeading_, companion::link().agIoState());
    const auto outcome = navigator_.keys(keys, menu);
    const bool changed = menu.on() != wasOn || menu.baud() != agIo_.baud || menu.rate() != agIo_.rate || menu.fix() != agIo_.fix ||
                         menu.speed() != agGpsSpeed_ || menu.heading() != agGpsHeading_;
    if (changed) {
        agIo_.flags = uint8_t(menu.on() ? (agIo_.flags | companion::AgNmea) : (agIo_.flags & ~companion::AgNmea));
        agIo_.baud = uint8_t(menu.baud()); agIo_.rate = uint8_t(menu.rate()); agIo_.fix = uint8_t(menu.fix());
        agGpsSpeed_ = uint8_t(menu.speed()); agGpsHeading_ = uint8_t(menu.heading());
        sendAgIo(now);
        if (menu.on() != wasOn) view_.notify(Tooltip::Done, menu.on() ? "GPS output ON (RS-232)" : "GPS output off", now);
    }
    if (outcome == Outcome::Back) { openAgSimulation(ui::AgSimulationMenu::Gps); return; }
    if (outcome == Outcome::Activate && navigator_.row() == ui::AgGpsMenu::Hookup) { openAgHookup(AgTest::Gps); return; }
    ui::AgGpsMenu shown(agIo_.flags & companion::AgNmea, agIo_.baud, agIo_.rate, agIo_.fix, agGpsSpeed_, agGpsHeading_, companion::link().agIoState());
    view_.properties(shown, navigator_);
}

namespace {
// The module's byte for a voltage at GEN, and its code (round(code * 255 / 4095) is that byte).
uint16_t codeForMillivolts(double mv) {
    double byte = ag::SweepSim::byteFor(mv);
    byte = ag::SweepSim::avoid(byte < 0 ? 0 : byte > 255 ? 255 : byte);
    return uint16_t(byte * 4095.0 / 255 + .5);
}
constexpr unsigned SquarePoints = 20; // The ZT706S module's fewest: half low, half high.
constexpr unsigned SwitchPoints = 30; // At 5 S/s: 3 s low, 3 s high.
constexpr unsigned PulsePoints = 200; // A frequency is then rate / 200: the rate alone tunes it.
}
// The simulator plays on GEN: AG is left for the generator screen (MODE then goes on to AG again).
bool ApplicationController::startAgWave(AgWave wave, uint32_t now) {
    using Stage = generator::ArbitraryBanks::Stage;
    using Sim = ag::SweepSim;
    using Steps = ag::CalibrationSteps;
    const bool power = wave == AgWave::Power5V || wave == AgWave::Power12V; // The scope stays in front.
    const bool amp = wave == AgWave::Power12V || wave == AgWave::Sweep10V || wave == AgWave::Switch12V || wave == AgWave::Steady12V || (wave == AgWave::Pulses && agPulse_.twelve);
    const double hz = agPulse_.hz();
    unsigned points = Sim::Points;
    uint32_t rate = Sim::SamplesPerSecond;
    if (wave == AgWave::CalibrationSteps) { points = Steps::Points; rate = Steps::SamplesPerSecond; }
    if (wave == AgWave::Switch12V) { points = SwitchPoints; rate = SwitchPoints / 6; } // 3 s on, 3 s off.
    if (wave == AgWave::Steady12V || power) { points = SquarePoints; rate = 100; }
    if (wave == AgWave::Pulses) { points = PulsePoints; rate = pulseRate(hz); }
    // The high level at GEN: 12 V out of the amplifier, or the module's top (about 5.1 V) direct.
    const uint16_t high = amp ? codeForMillivolts(12000 / companion::AgAmpGain) : wave == AgWave::Power5V ? codeForMillivolts(5000) : 4095;
    auto code = [&](unsigned i) -> uint16_t {
        switch (wave) {
        case AgWave::Sweep5V: return Sim::code(i);
        case AgWave::CalibrationSteps: return Steps::code(i);
        case AgWave::Sweep10V: {
            const unsigned half = Sim::Points / 2;
            const double t = i <= half ? double(i) / half : double(Sim::Points - 1 - i) / (Sim::Points - 1 - half);
            return codeForMillivolts(t * 10000 / companion::AgAmpGain);
        }
        case AgWave::Steady12V: case AgWave::Power5V: case AgWave::Power12V: return high;
        case AgWave::Switch12V: return i < SwitchPoints / 2 ? 0 : high;
        case AgWave::Pulses: return i < PulsePoints / 2 ? 0 : high;
        default: return i < SquarePoints / 2 ? 0 : high;
        }
    };
    if (data_.zeroBusy() || bodeOwns()) { view_.notify(Tooltip::Unavailable, tr(TextId::MsgGeneratorInUse), now); return false; }
    if (!power && selectMode(MeasurementMode::Generator, now) != ModeChange::Selected) {
        view_.notify(Tooltip::Critical, tr(TextId::MsgCannotSwitchMeasurementHardware), now);
        return false;
    }
    auto &output = data_.generator();
    requestGeneratorOutput(false, now);
    if (!power) setAgAmp(amp, now); // The board's path first, while GEN is off.
    const void *owner = &agIo_;
    if (output.beginArbitrary(owner) != Stage::Ready) {
        view_.notify(Tooltip::Unavailable, tr(TextId::MsgAwgMemoryInUseOverUsb), now);
        return false;
    }
    for (unsigned i = 0; i < points; ++i)
        if (!output.putArbitrary(owner, i, code(i))) { output.abortArbitrary(owner); return false; }
    if (!commitArbitrary(owner, points, generator::ArbitrarySource::File, now)) {
        output.abortArbitrary(owner);
        view_.notify(Tooltip::Critical, tr(TextId::MsgNotLoadedWaveformMemoryOrRateUnavailable), now);
        return false;
    }
    static constexpr const char *names[] = {"AG 5V SWEEP", "AG 0-10V SWEEP", "AG GEN STEPS", "AG 12V SWITCH", "AG PULSES", "AG 12V STEADY", "AG POWER 5V", "AG POWER 12V"};
    std::snprintf(awgFile_, sizeof awgFile_, "%s", names[unsigned(wave)]);
    awgRevision_ = output.snapshot().arbitraryRevision;
    auto settings = output.settings();
    settings.shape = generator::Shape::Arbitrary;
    settings.amplitudeMillivolts = 2000; // As calibrated (GEN calibration steps at Amplitude 2.0 V).
    settings.arbitrarySamplesPerSecond = rate;
    if (!applyGenerator(settings, now)) { view_.notify(Tooltip::Critical, "AG simulation: generator refused the rate", now); return false; }
    if (!requestGeneratorOutput(true, now)) { view_.notify(Tooltip::Critical, "AG simulation: output did not turn on", now); return false; }
    if (uiReady_) view_.measurement(state_);
    // GEN steady first: in Scope its jack carries the 3 V reference square while off, not to be amplified.
    if (power) { if (amp) setAgAmp(true, now); return true; }
    char message[80];
    switch (wave) {
    case AgWave::Sweep5V: std::snprintf(message, sizeof message, "5V sensor sweep ON: F4 turns the output off"); break;
    case AgWave::Sweep10V: std::snprintf(message, sizeof message, "0-10V sweep ON (Amp x2.5): F4 turns the output off"); break;
    case AgWave::CalibrationSteps: std::snprintf(message, sizeof message, "GEN steps ON: bytes 0,51,102,153,204,255, 2 s each"); break;
    case AgWave::Switch12V: std::snprintf(message, sizeof message, "12V switch ON (Amp x2.5): F4 turns the output off"); break;
    case AgWave::Pulses: std::snprintf(message, sizeof message, "%s pulses at %s Hz ON: F4 turns the output off", amp ? "12V" : "5V", ui::agHertz(hz).text); break;
    case AgWave::Steady12V: std::snprintf(message, sizeof message, "12V steady ON (Amp x2.5): F4 turns the output off"); break;
    default: message[0] = 0; break;
    }
    view_.notify(Tooltip::Done, message, now);
    if (amp && companion::link().agIoState() == companion::Link::AgIoState::Refused)
        view_.notify(Tooltip::Critical, "AG I/O board not found: OUT stays at GEN level", now);
    return true;
}
} // namespace openosc
