#pragma once
#include "openosc/ui/editors/property_list.hpp"
#include "openosc/ag/presets.hpp"
#include "openosc/companion/link.hpp"
#include <cstdio>

namespace openosc::ui {
// MENU on the Scope or the Generator: the first tier, AG tools of that instrument, its own menu, or
// its settings back to the defaults. English only for now: the rows are built at run time.
class AgChoiceMenu final : public PropertyList {
public:
    enum Row : unsigned { AgTools, OwnMenu, Restore, Count };
    explicit AgChoiceMenu(bool generator) : generator_(generator) {}
    const char *title() const override { return generator_ ? "GENERATOR" : "SCOPE"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == Restore ? PropertyKind::Action : PropertyKind::Page; }
    void name(unsigned row, char *output, size_t capacity) const override {
        const char *text = row == AgTools ? "AG tools" : row == OwnMenu ? (generator_ ? "Generator menu" : "Scope menu") : row == Restore ? "Restore default settings" : "";
        if (capacity) std::snprintf(output, capacity, "%s", text);
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
private:
    bool generator_;
};
// MENU > AG tools on the Scope.
class AgMenu final : public PropertyList {
public:
    enum Row : unsigned { SensorTest, Bench, Can250k, Can500k, NmeaGps, AnalyzeMenu, Count };
    const char *title() const override { return "AG SCOPE TOOLS"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == SensorTest || row == Bench || row == NmeaGps || row == AnalyzeMenu ? PropertyKind::Page : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Sensor test", "Flow meter / encoder test", "CAN bus 250k (J1939/ISOBUS)", "CAN bus 500k", "NMEA GPS (serial)", "Analyze / Display menu"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
// AG scope tools > NMEA GPS: the port's settings, then Start.
class AgNmeaMenu final : public PropertyList {
public:
    enum Row : unsigned { Baud, DataBits, Parity, StopBits, Signal, Start, Count };
    explicit AgNmeaMenu(const ag::NmeaPort &port) : port_(port) {}
    const char *title() const override { return "NMEA GPS (SERIAL)"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == Start ? PropertyKind::Action : PropertyKind::Choice; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Baud rate", "Data bits", "Parity", "Stop bits", "Signal", "Start"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned row, char *output, size_t capacity) const override { optionName(row, option(row), output, capacity); }
    unsigned options(unsigned row) const override {
        return row == Baud ? sizeof Bauds / sizeof *Bauds : row == Parity ? 3 : row == DataBits || row == StopBits || row == Signal ? 2 : 0;
    }
    unsigned option(unsigned row) const override {
        if (row == Baud) { for (unsigned i = 0; i < options(Baud); ++i) if (Bauds[i] == port_.baud) return i; return 0; }
        return row == DataBits ? port_.dataBits == 7 : row == Parity ? port_.parity : row == StopBits ? port_.stopHalfBits == 4 : row == Signal ? port_.ttl : 0;
    }
    void optionName(unsigned row, unsigned i, char *output, size_t capacity) const override {
        if (!capacity) return;
        output[0] = 0;
        if (i >= options(row)) return;
        if (row == Baud && Bauds[i]) std::snprintf(output, capacity, "%lu", (unsigned long)Bauds[i]);
        else if (row == Baud) std::snprintf(output, capacity, "Auto detect");
        else if (row == DataBits) std::snprintf(output, capacity, "%s", i ? "7" : "8");
        else if (row == Parity) std::snprintf(output, capacity, "%s", i == 0 ? "None" : i == 1 ? "Even" : "Odd");
        else if (row == StopBits) std::snprintf(output, capacity, "%s", i ? "2" : "1");
        else std::snprintf(output, capacity, "%s", i ? "TTL 3.3 / 5 V" : "RS-232");
    }
    bool choose(unsigned row, unsigned i) override {
        if (i >= options(row)) return false;
        if (row == Baud) port_.baud = Bauds[i];
        else if (row == DataBits) port_.dataBits = i ? 7 : 8;
        else if (row == Parity) port_.parity = uint8_t(i);
        else if (row == StopBits) port_.stopHalfBits = i ? 4 : 2;
        else port_.ttl = i;
        return true;
    }
    const ag::NmeaPort &port() const { return port_; }
private:
    static constexpr uint32_t Bauds[] = {0, 4800, 9600, 19200, 38400, 57600, 115200};
    ag::NmeaPort port_;
};
// The AG I/O board's state for a menu's notice line.
inline const char *agBoardNotice(companion::Link::AgIoState state, bool amp) {
    using S = companion::Link::AgIoState;
    return state == S::Refused ? "AG I/O board not found (Settings > Wireless Module)"
         : state == S::Sending ? "AG I/O board: waking..."
         : state == S::On ? (amp ? "AG I/O board: Amp x2.5 ON (OUT up to 12 V)" : "AG I/O board: ready")
         : nullptr;
}
// MENU > AG tools on the Generator (the generator standing in for a part), and its pages. Each simulation picks the AG
// I/O board's path itself (Direct, or the x2.5 amplifier for the 10 V and 12 V ones) and turning GEN off
// puts it back to Direct.
class AgSimulationMenu final : public PropertyList {
public:
    enum Row : unsigned { Pulses, Seed, Flow, SensorSimulation, Gps, Switch12V, Steady12V, Count };
    AgSimulationMenu(bool amp = false, companion::Link::AgIoState state = companion::Link::AgIoState::Off) : amp_(amp), state_(state) {}
    const char *title() const override { return "AG GENERATOR TOOLS"; }
    const char *notice() const override { return agBoardNotice(state_, amp_); }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override {
        return row == Switch12V || row == Steady12V ? PropertyKind::Action : PropertyKind::Page;
    }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Speed / radar signal", "Seed sensor signal", "Flow meter signal", "Sensor simulation", "GPS (NMEA) output", "12 V switch on/off", "12 V steady on"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
private:
    bool amp_;
    companion::Link::AgIoState state_;
};
class AgSensorSimMenu final : public PropertyList {
public:
    enum Row : unsigned { Sweep5V, Sweep10V, CalibrationSteps, Count };
    const char *title() const override { return "SENSOR SIMULATION"; }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned) const override { return PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"5V sensor sweep", "0-10V sensor sweep (Amp)", "GEN calibration steps"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned, char *output, size_t capacity) const override { if (capacity) output[0] = 0; }
};
// AG generator tools > Speed / radar, Seed sensor and Flow meter: a 50 % square wave of 0-12 V (Amp)
// or 0-5 V (Direct), as a Sensor-1 MultiAg-Tool's simulators make (captured 2026-12-27: seed 15 and
// 25 seeds/s = 15 and 25 Hz, radar 5.0 mph at 44 and 57 Hz/mph = 220 and 285 Hz, flow 20 GPM at
// 10 pulses/gal = 3.33 Hz). A radar preset turns a ground speed into its frequency; Custom sets the
// frequency itself.
struct AgPulseSensor { const char *name; double hzPerMph; };
inline constexpr AgPulseSensor AgPulseSensors[] = {
    {"Radar 44 Hz/mph (DICKEY-john)", 44.0},
    {"Radar 57 Hz/mph", 57.0},
    {"Radar 59 Hz/mph (DICKEY-john)", 59.0},
    {"GPS speed 58.1 Hz/mph (TeeJet)", 58.11},
    {"Custom frequency", 0},
};
inline constexpr unsigned AgPulseSensorCount = sizeof AgPulseSensors / sizeof *AgPulseSensors;
inline constexpr unsigned AgPulseCustom = AgPulseSensorCount - 1;
enum class AgPulseKind : uint8_t { Speed, Seed, Flow };
struct AgPulseSetup {
    AgPulseKind kind = AgPulseKind::Speed;
    uint8_t sensor = 0;       // AgPulseSensors.
    uint16_t deciMph = 50;    // The simulated ground speed, 0.1 mph (presets).
    uint16_t customHz = 100;  // Custom frequency, 1 Hz.
    uint16_t seeds = 15;      // Seeds per second, one pulse each.
    uint16_t deciGpm = 200;   // Flow, 0.1 US gal/min.
    uint16_t deciPpg = 100;   // The flow meter's pulses per gallon, 0.1.
    bool twelve = true;       // 12 V through the amplifier, else 5 V direct.
    double hz() const {
        double f = 0;
        if (kind == AgPulseKind::Seed) f = seeds;
        else if (kind == AgPulseKind::Flow) f = deciGpm / 10.0 * deciPpg / 10.0 / 60.0;
        else f = sensor >= AgPulseCustom ? customHz : AgPulseSensors[sensor].hzPerMph * deciMph / 10.0;
        return f < .01 ? .01 : f > 10000 ? 10000 : f;
    }
};
// A number of 0 or more with 1 or 2 decimals, in integers: the firmware's newlib-nano printf has no %f
// (it prints nothing, and any argument after it goes wrong).
struct AgDecimal {
    char text[16];
    AgDecimal(double value, unsigned decimals) {
        const unsigned scale = decimals > 1 ? 100 : 10;
        const auto scaled = (unsigned long)(value * scale + .5);
        std::snprintf(text, sizeof text, decimals > 1 ? "%lu.%02lu" : "%lu.%lu", scaled / scale, scaled % scale);
    }
};
// A pulse frequency: 3.33, 15.0, 285.0.
inline AgDecimal agHertz(double hz) { return AgDecimal(hz, hz < 9.995 ? 2 : 1); }
inline constexpr int32_t AgPulseMaxDeciMph = 400, AgPulseMinDeciMph = 1, AgPulseMaxHz = 5000, AgPulseMinHz = 1;
inline constexpr int32_t AgSeedMax = 1000, AgDeciGpmMax = 2000, AgDeciPpgMax = 50000;
class AgPulseMenu final : public PropertyList {
public:
    // The rows of every kind; at() maps a shown row to one.
    enum Row : unsigned { Sensor, Speed, Frequency, Seeds, FlowRate, Ppg, Level, Start, Rows };
    explicit AgPulseMenu(const AgPulseSetup &setup, bool running = false) : setup_(setup), running_(running) {}
    const char *title() const override {
        return setup_.kind == AgPulseKind::Seed ? "SEED SENSOR SIGNAL" : setup_.kind == AgPulseKind::Flow ? "FLOW METER SIGNAL" : "SPEED / RADAR SIGNAL";
    }
    const char *notice() const override {
        return running_ ? "Output ON: changes apply at once" : nullptr;
    }
    unsigned count() const override { return setup_.kind == AgPulseKind::Seed ? 4 : 5; }
    Row at(unsigned row) const {
        static constexpr Row speed[] = {Sensor, Speed, Frequency, Level, Start};
        static constexpr Row seed[] = {Seeds, Frequency, Level, Start};
        static constexpr Row flow[] = {FlowRate, Ppg, Frequency, Level, Start};
        if (row >= count()) return Rows;
        return setup_.kind == AgPulseKind::Seed ? seed[row] : setup_.kind == AgPulseKind::Flow ? flow[row] : speed[row];
    }
    unsigned startRow() const { return count() - 1; }
    PropertyKind kind(unsigned row) const override {
        switch (at(row)) {
        case Sensor: case Level: return PropertyKind::Choice;
        case Speed: return custom() ? PropertyKind::Info : PropertyKind::Number;
        case Frequency: return setup_.kind == AgPulseKind::Speed && custom() ? PropertyKind::Number : PropertyKind::Info;
        case Seeds: case FlowRate: case Ppg: return PropertyKind::Number;
        default: return PropertyKind::Action;
        }
    }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Sensor", "Ground speed", "Frequency", "Seeds per second", "Flow rate", "Pulses per gallon", "Level", "Start output"};
        const Row r = at(row);
        if (capacity) std::snprintf(output, capacity, "%s", r < Rows ? names[r] : "");
    }
    void value(unsigned row, char *output, size_t capacity) const override {
        if (!capacity) return;
        output[0] = 0;
        switch (at(row)) {
        case Sensor: std::snprintf(output, capacity, "%s", AgPulseSensors[setup_.sensor].name); break;
        case Speed:
            if (custom()) std::snprintf(output, capacity, "-");
            else std::snprintf(output, capacity, "%u.%u mph (%s km/h)", setup_.deciMph / 10u, setup_.deciMph % 10u, AgDecimal(setup_.deciMph * 0.1609344, 1).text);
            break;
        case Frequency: std::snprintf(output, capacity, "%s Hz", agHertz(setup_.hz()).text); break;
        case Seeds: std::snprintf(output, capacity, "%u /s", unsigned(setup_.seeds)); break;
        case FlowRate: std::snprintf(output, capacity, "%u.%u GPM (%s L/min)", setup_.deciGpm / 10u, setup_.deciGpm % 10u, AgDecimal(setup_.deciGpm * 0.378541, 1).text); break;
        case Ppg: std::snprintf(output, capacity, "%u.%u", setup_.deciPpg / 10u, setup_.deciPpg % 10u); break;
        case Level: std::snprintf(output, capacity, "%s", setup_.twelve ? "12 V (Amp)" : "5 V"); break;
        default: break;
        }
    }
    unsigned options(unsigned row) const override { const Row r = at(row); return r == Sensor ? AgPulseSensorCount : r == Level ? 2 : 0; }
    unsigned option(unsigned row) const override { const Row r = at(row); return r == Sensor ? setup_.sensor : r == Level ? unsigned(setup_.twelve) : 0; }
    void optionName(unsigned row, unsigned index, char *output, size_t capacity) const override {
        if (!capacity) return;
        output[0] = 0;
        const Row r = at(row);
        if (r == Sensor && index < AgPulseSensorCount) std::snprintf(output, capacity, "%s", AgPulseSensors[index].name);
        else if (r == Level) std::snprintf(output, capacity, "%s", index ? "12 V (Amp)" : "5 V");
    }
    bool choose(unsigned row, unsigned index) override {
        const Row r = at(row);
        if (r == Sensor && index < AgPulseSensorCount) { setup_.sensor = uint8_t(index); return true; }
        if (r == Level && index < 2) { setup_.twelve = index; return true; }
        return false;
    }
    bool slider(unsigned) const override { return false; } // The setting itself reads better than a bar.
    // LEFT/RIGHT the finest step (0.1 mph, 1 Hz, 1 seed/s, 0.1 GPM, 0.1 pulse/gal), UP/DOWN ten of them.
    void adjust(unsigned row, int step) override { setNumber(row, number(row) + step); }
    int coarseStep(unsigned row) const override { const Row r = at(row); return r == Speed || r == Frequency || r == Seeds || r == FlowRate || r == Ppg ? 10 : 1; }
    int32_t number(unsigned row) const override {
        switch (at(row)) {
        case Speed: return setup_.deciMph;
        case Frequency: return setup_.customHz;
        case Seeds: return setup_.seeds;
        case FlowRate: return setup_.deciGpm;
        case Ppg: return setup_.deciPpg;
        default: return 0;
        }
    }
    void setNumber(unsigned row, int32_t value) override {
        int32_t low = 0, high = 0;
        if (!range(row, low, high)) return;
        const auto v = uint16_t(value < low ? low : value > high ? high : value);
        switch (at(row)) {
        case Speed: setup_.deciMph = v; break;
        case Frequency: setup_.customHz = v; break;
        case Seeds: setup_.seeds = v; break;
        case FlowRate: setup_.deciGpm = v; break;
        case Ppg: setup_.deciPpg = v; break;
        default: break;
        }
    }
    bool range(unsigned row, int32_t &low, int32_t &high) const override {
        switch (at(row)) {
        case Speed: low = AgPulseMinDeciMph; high = AgPulseMaxDeciMph; return true;
        case Frequency: low = AgPulseMinHz; high = AgPulseMaxHz; return true;
        case Seeds: low = 1; high = AgSeedMax; return true;
        case FlowRate: low = 1; high = AgDeciGpmMax; return true;
        case Ppg: low = 1; high = AgDeciPpgMax; return true;
        default: return false;
        }
    }
    const AgPulseSetup &setup() const { return setup_; }
private:
    bool custom() const { return setup_.sensor >= AgPulseCustom; }
    AgPulseSetup setup_;
    bool running_;
};
// AG > Simulation > GPS (NMEA) output: GGA, RMC and VTG out of the AG connector's RS-232 pins, for a
// display or rate controller that takes GPS speed. Every choice applies at once.
inline constexpr uint8_t AgGpsSpeedMph[] = {0, 1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25};
inline constexpr unsigned AgGpsSpeedCount = sizeof AgGpsSpeedMph / sizeof *AgGpsSpeedMph;
inline constexpr unsigned AgGpsSpeedDefault = 5; // 5 mph.
// As the I/O board takes it, 0.1 km/h.
constexpr uint16_t agGpsDeciKmh(unsigned i) { return uint16_t(AgGpsSpeedMph[i < AgGpsSpeedCount ? i : 0] * 16.09344 + .5); }
inline constexpr const char *AgGpsHeadings[] = {"N (0)", "NE (45)", "E (90)", "SE (135)", "S (180)", "SW (225)", "W (270)", "NW (315)"};
inline constexpr unsigned AgGpsHeadingCount = 8;
class AgGpsMenu final : public PropertyList {
public:
    enum Row : unsigned { Output, Baud, Rate, Fix, Speed, Heading, Hookup, Count };
    AgGpsMenu(bool on, unsigned baud, unsigned rate, unsigned fix, unsigned speed, unsigned heading, companion::Link::AgIoState state)
        : on_(on), baud_(baud), rate_(rate), fix_(fix), speed_(speed), heading_(heading), state_(state) {}
    const char *title() const override { return "GPS (NMEA) OUTPUT"; }
    const char *notice() const override {
        if (on_ && fix_ && state_ == companion::Link::AgIoState::Refused) return "Refused: update the module app, or pick GPS (1)";
        return state_ == companion::Link::AgIoState::Refused || state_ == companion::Link::AgIoState::Sending ? agBoardNotice(state_, false)
             : on_ && state_ == companion::Link::AgIoState::On ? "Sending GGA, RMC, VTG on RS-232" : nullptr;
    }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == Hookup ? PropertyKind::Action : PropertyKind::Choice; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Output", "Baud rate", "Update rate", "Fix type", "Speed", "Heading", "Hookup instructions"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned row, char *output, size_t capacity) const override { optionName(row, option(row), output, capacity); }
    unsigned options(unsigned row) const override {
        return row == Output ? 2 : row == Baud ? companion::AgNmeaBaudCount : row == Rate ? companion::AgNmeaRateCount : row == Fix ? companion::AgNmeaFixCount
             : row == Speed ? AgGpsSpeedCount : row == Heading ? AgGpsHeadingCount : 0;
    }
    unsigned option(unsigned row) const override {
        return row == Output ? unsigned(on_) : row == Baud ? baud_ : row == Rate ? rate_ : row == Fix ? fix_ : row == Speed ? speed_ : row == Heading ? heading_ : 0;
    }
    void optionName(unsigned row, unsigned i, char *output, size_t capacity) const override {
        if (!capacity) return;
        output[0] = 0;
        if (row == Output) std::snprintf(output, capacity, "%s", i ? "On" : "Off");
        else if (row == Baud && i < companion::AgNmeaBaudCount) std::snprintf(output, capacity, "%lu", (unsigned long)companion::AgNmeaBauds[i]);
        else if (row == Rate && i < companion::AgNmeaRateCount) std::snprintf(output, capacity, "%u Hz", unsigned(companion::AgNmeaRates[i]));
        else if (row == Fix && i < companion::AgNmeaFixCount) std::snprintf(output, capacity, "%s", companion::AgNmeaFixes[i].name);
        else if (row == Speed && i < AgGpsSpeedCount) {
            const unsigned d = agGpsDeciKmh(i);
            std::snprintf(output, capacity, "%u mph (%u.%u km/h)", unsigned(AgGpsSpeedMph[i]), d / 10, d % 10);
        } else if (row == Heading && i < AgGpsHeadingCount) std::snprintf(output, capacity, "%s", AgGpsHeadings[i]);
    }
    bool choose(unsigned row, unsigned i) override {
        if (i >= options(row)) return false;
        if (row == Output) on_ = i; else if (row == Baud) baud_ = i; else if (row == Rate) rate_ = i; else if (row == Fix) fix_ = i;
        else if (row == Speed) speed_ = i; else if (row == Heading) heading_ = i; else return false;
        return true;
    }
    bool on() const { return on_; }
    unsigned baud() const { return baud_; }
    unsigned rate() const { return rate_; }
    unsigned fix() const { return fix_; }
    unsigned speed() const { return speed_; }
    unsigned heading() const { return heading_; }
private:
    bool on_;
    unsigned baud_, rate_, fix_, speed_, heading_;
    companion::Link::AgIoState state_;
};
// AG scope tools > Flow meter / encoder test: the part and its power, then Start. `volts`: what OUT
// powers now (0: off).
class AgBenchMenu final : public PropertyList {
public:
    enum Row : unsigned { Part, Power, Start, PowerOff, Count };
    AgBenchMenu(const ag::BenchTest &test, unsigned volts, companion::Link::AgIoState state) : test_(test), volts_(volts), state_(state) {}
    const char *title() const override { return "FLOW METER / ENCODER TEST"; }
    const char *notice() const override {
        return volts_ == 12 && state_ != companion::Link::AgIoState::On ? agBoardNotice(state_, true)
             : volts_ == 12 ? "Sensor power ON: 12 V on OUT" : volts_ ? "Sensor power ON: 5 V on OUT" : nullptr;
    }
    unsigned count() const override { return Count; }
    PropertyKind kind(unsigned row) const override { return row == Part || row == Power ? PropertyKind::Choice : PropertyKind::Action; }
    void name(unsigned row, char *output, size_t capacity) const override {
        static constexpr const char *names[] = {"Sensor", "Power from OUT", "Start test", "Turn sensor power off"};
        if (capacity) std::snprintf(output, capacity, "%s", row < Count ? names[row] : "");
    }
    void value(unsigned row, char *output, size_t capacity) const override { optionName(row, option(row), output, capacity); }
    unsigned options(unsigned row) const override { return row == Part ? unsigned(ag::BenchPart::Count) : row == Power ? unsigned(ag::BenchPower::Count) : 0; }
    unsigned option(unsigned row) const override { return row == Part ? unsigned(test_.part) : row == Power ? unsigned(test_.power) : 0; }
    void optionName(unsigned row, unsigned i, char *output, size_t capacity) const override {
        if (capacity) std::snprintf(output, capacity, "%s", row == Part ? ag::benchPartName(ag::BenchPart(i)) : row == Power ? ag::benchPowerName(ag::BenchPower(i)) : "");
    }
    bool choose(unsigned row, unsigned i) override {
        if (i >= options(row)) return false;
        if (row == Part) test_.part = ag::BenchPart(i); else test_.power = ag::BenchPower(i);
        return true;
    }
    const ag::BenchTest &test() const { return test_; }
private:
    ag::BenchTest test_;
    unsigned volts_;
    companion::Link::AgIoState state_;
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
        if (row == Type && index < unsigned(ag::SensorType::Count)) {
            // Pulse sensors usually run on 12 V, the others on 5 V: the supply follows the kind, and can be changed after.
            const auto type = ag::SensorType(index);
            if (ag::pulseSensor(type) != ag::pulseSensor(type_)) supply_ = ag::pulseSensor(type) ? ag::Supply::V12 : ag::Supply::V5;
            type_ = type;
            return true;
        }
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
        if (ag::pulseSensor(type)) return pulseSensor(supply, type);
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
    static AgInstructions pulseSensor(ag::Supply supply, ag::SensorType type) {
        using T = ag::SensorType;
        AgInstructions page(type == T::Seed ? "SENSOR TEST: SEED" : type == T::Radar ? "SENSOR TEST: RADAR / SPEED" : "SENSOR TEST: FLOW METER");
        const char *check =
            type == T::Seed ? "Run the meter or drop seed past the sensor. Each seed gives a pulse, so the frequency "
                              "reading is seeds per second. Look for clean pulses with no missing or double pulses."
          : type == T::Radar ? "Drive at a steady speed. Divide the frequency by the sensor's rating (44 or 57 Hz per mph, "
                               "or check its tag) to get mph. The pulses should stay steady, and should stop when you stop."
          : "Run product through the meter. Multiply the frequency by 60 and divide by the meter's pulses per gallon to "
            "get gallons per minute. Slow pulses are normal at low flow. A flat line means no pulses.";
        const uint32_t mv = ag::supplyMillivolts(supply);
        std::snprintf(page.body_, sizeof page.body_,
                      "Back-probe the sensor's signal wire with the CH1 probe tip. Clip the ground to the sensor ground."
                      "\n\nThe signal should switch cleanly between about 0 V and %u V, past both guide lines.\n\n%s"
                      "\n\nPress MENU to set up the scope, or F4 to go back.", unsigned(mv / 1000), check);
        return page;
    }
    static AgInstructions bench(const ag::BenchTest &test) {
        const bool flow = test.part == ag::BenchPart::Flow, both = test.part == ag::BenchPart::EncoderAB;
        const bool powered = test.power != ag::BenchPower::Off;
        AgInstructions page(flow ? "FLOW METER TEST" : "ENCODER TEST");
        char power[260];
        if (powered) std::snprintf(power, sizeof power,
                                   "Unplug the sensor from the machine. AG connector pin 1 (OUT) to its supply wire, pin 2 (GND) to its ground. "
                                   "OUT will give %s: check the sensor is rated for it. OUT only supplies about 10 mA.",
                                   test.power == ag::BenchPower::V5 ? "5 V" : "12 V");
        else std::snprintf(power, sizeof power, "Power the sensor from its own supply. OUT stays off.");
        std::snprintf(page.body_, sizeof page.body_,
                      "%s\n\n%s Ground clip to the sensor ground. A sensor that only pulls to ground needs a 10k resistor from signal to supply.\n\n"
                      "%s The signal should switch cleanly between about 0 V and the supply. If it is flat or low, probe the supply wire: "
                      "if that has dropped, the sensor needs more current than OUT can give.\n\n"
                      "Press MENU to %s, or F4 to go back.",
                      power, both ? "CH1 to signal A, CH2 to signal B." : "CH1 to the signal wire.",
                      flow ? "Spin the turbine or blow gently through it. GPM = Hz x 60 / pulses per gallon."
                      : both ? "Turn the shaft. A and B should be a quarter cycle apart, and swap order when you reverse. RPM = Hz x 60 / pulses per turn."
                             : "Turn the shaft. RPM = Hz x 60 / pulses per turn.",
                      powered ? "turn the power on and set up the scope" : "set up the scope");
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
    // The x2.5 amplifier sweeping 0 to 10 V for a 0-10 V sensor or valve input.
    static AgInstructions sweep10V() {
        AgInstructions page("SIMULATE: 0-10V SENSOR SWEEP");
        page.text("Unplug the sensor's connector. Connect AG connector pin 1 (OUT) to the ECU's signal pin, and pin 2 "
                  "(GND) to the sensor ground pin.\n\n"
                  "Never connect OUT to a supply or reference wire.\n\n"
                  "The AG board's amplifier switches on, and the output sweeps from 0 V to 10 V over about 10 seconds, "
                  "then repeats. Press F4 to turn the output off.\n\n"
                  "Press MENU to start the output, or F4 to go back.");
        return page;
    }
    static AgInstructions switch12V() {
        AgInstructions page("SIMULATE: 12V SWITCH");
        page.text("Disconnect the switch. Connect AG connector pin 1 (OUT) to the ECU's switch input wire, and pin 2 "
                  "(GND) to chassis ground.\n\n"
                  "The AG board's amplifier switches on, and the output toggles between 0 V and 12 V, three seconds on "
                  "and three seconds off. The ECU or display should show the switch turning on and off.\n\n"
                  "Use this only on inputs that expect a 12 V signal. Press F4 to turn the output off.\n\n"
                  "Press MENU to start the output, or F4 to go back.");
        return page;
    }
    static AgInstructions steady12V() {
        AgInstructions page("SIMULATE: 12V STEADY");
        page.text("Disconnect the switch or supply wire. Connect AG connector pin 1 (OUT) to the ECU's input wire, and "
                  "pin 2 (GND) to chassis ground.\n\n"
                  "The AG board's amplifier switches on, and OUT holds a steady 12 V, as if a switch were held on. Use "
                  "it to check the exact output level, or an input that needs a constant 12 V signal. It is a signal, "
                  "not a power supply: don't use it to run a load.\n\n"
                  "Press F4 to turn the output off.\n\n"
                  "Press MENU to start the output, or F4 to go back.");
        return page;
    }
    static AgInstructions pulses(const AgPulseSetup &setup) {
        const bool seed = setup.kind == AgPulseKind::Seed, flow = setup.kind == AgPulseKind::Flow;
        AgInstructions page(seed ? "SIMULATE: SEED SENSOR" : flow ? "SIMULATE: FLOW METER" : "SIMULATE: SPEED / RADAR SIGNAL");
        char what[112];
        if (seed) std::snprintf(what, sizeof what, "%s Hz, one pulse per seed: %u seeds per second", agHertz(setup.hz()).text, unsigned(setup.seeds));
        else if (flow) std::snprintf(what, sizeof what, "%s Hz, which a meter of %u.%u pulses per gallon reads as %u.%u GPM", agHertz(setup.hz()).text,
                                     setup.deciPpg / 10u, setup.deciPpg % 10u, setup.deciGpm / 10u, setup.deciGpm % 10u);
        else if (setup.sensor >= AgPulseCustom) std::snprintf(what, sizeof what, "%s Hz", agHertz(setup.hz()).text);
        else std::snprintf(what, sizeof what, "%s Hz, which a %s reads as %u.%u mph (%s km/h)", agHertz(setup.hz()).text,
                           AgPulseSensors[setup.sensor].name, setup.deciMph / 10u, setup.deciMph % 10u, AgDecimal(setup.deciMph * 0.1609344, 1).text);
        const char *part = seed ? "seed sensor" : flow ? "flow meter" : "radar, GPS speed, wheel or RPM sensor";
        const char *wire = seed ? "the seed tube's signal wire" : flow ? "the flow meter's signal wire" : "the monitor's speed signal wire";
        const char *setting = seed ? "Set the monitor's row for this sensor." : flow ? "Set the rate controller's flow calibration (pulses per gallon, or per 10 gallons) to match."
                                   : "Set the monitor's speed source and calibration number for this sensor type.";
        std::snprintf(page.body_, sizeof page.body_,
                      "Unplug the %s. Connect AG connector pin 1 (OUT) to %s, and pin 2 (GND) to the sensor ground wire.\n\n"
                      "Never connect OUT to the sensor's supply wire.\n\n"
                      "The output is a %s square wave at %s%s.\n\n"
                      "%s While the output runs, open this menu again and change the numbers: the output follows at "
                      "once. Press F4 on the generator screen to turn it off.\n\n"
                      "Press MENU to start the output, or F4 to go back.",
                      part, wire, setup.twelve ? "0 to 12 V" : "0 to 5 V", what, setup.twelve ? " (the AG board's amplifier switches on)" : "", setting);
        return page;
    }
    static AgInstructions gps() {
        AgInstructions page("GPS (NMEA) OUTPUT HOOKUP");
        page.text("The AG connector sends RS-232 GPS sentences (GGA, RMC and VTG) for a display, rate controller or "
                  "monitor that takes a GPS speed or position.\n\n"
                  "Connect pin 3 (TX232) to the display's RS-232 receive line (DB9 pin 2). Connect pin 2 (GND) to its "
                  "signal ground (DB9 pin 5). Pin 4 (RX232) goes to the display's transmit line (DB9 pin 3) if it has "
                  "one.\n\n"
                  "Match the baud rate to the display's GPS port setting, usually 4800, 19200 or 38400. The position "
                  "starts at 45 N 93 W and moves at the speed and heading you choose. If the display wants a corrected "
                  "signal, set Fix type to DGPS or RTK.\n\n"
                  "Press F4 to go back.");
        return page;
    }
    static AgInstructions nmea(const ag::NmeaPort &port) {
        AgInstructions page("NMEA GPS (SERIAL)");
        std::snprintf(page.body_, sizeof page.body_,
                      "Connect the CH1 probe tip to the GPS receiver's transmit (TX) wire. Clip the ground to its signal "
                      "ground.%s\n\n"
                      "%s\n\n"
                      "Each sentence gets its own row. UP and DOWN choose one, and MENU shows all of it. The screen updates "
                      "when a new burst of data arrives.\n\n"
                      "Press MENU to set up the scope, or F4 to go back.",
                      port.ttl ? "" : " On a DB9 plug, ground is pin 5 and TX is pin 2 or 3.",
                      port.baud ? "If the text is jumbled, go back and try another baud rate, or Auto detect."
                                : "The meter measures the baud rate first, which can take a few seconds.");
        return page;
    }
    const char *title() const { return title_; }
    const char *body() const { return body_; }
private:
    explicit AgInstructions(const char *title) : title_(title) {}
    void text(const char *body) { std::snprintf(body_, sizeof body_, "%s", body); }
    const char *title_;
    char body_[960] = {};
};
} // namespace openosc::ui
