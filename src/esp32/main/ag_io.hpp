#pragma once
// OpenAG Meter AG I/O board (ag-io-board v4, ESP32-C3-MINI-1). No-op on other boards.
//   IO5 boost enable (15 V for the amplifier), IO6 relay (off: GEN straight to OUT; on: x2.5 amplifier),
//   IO7 RS-232 TX (SP3232 T1IN), IO10 RS-232 RX (SP3232 R1OUT), on UART0 (the console is USB Serial/JTAG).
// The instrument sets the outputs with Command::AgIo (openosc/companion/agio.hpp).
#include "driver/gpio.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "openosc/companion/agio.hpp"
#include "ag_safe.hpp"
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace openosc::companion {
class AgIo {
public:
#ifdef AG_IO_BOOST
    static constexpr bool Present = true;
#else
    static constexpr bool Present = false;
#endif
    bool active() const { return wanted_.flags != 0; }
    uint8_t flags() const { return wanted_.flags; }
    // A request from the instrument; false: not this board, or not valid.
    bool apply(const uint8_t *data, unsigned size, uint32_t utc) {
        if (!Present || size != AgIoBytes) return false;
        const auto next = readAgIo(data);
        if (!next.valid() || (next.flags & ~(AgAmp | AgNmea))) return false;
#ifdef AG_IO_BOOST
        const bool amp = next.flags & AgAmp, wasAmp = wanted_.flags & AgAmp;
        if (amp && !wasAmp) { // Boost first, then the relay once the rail is up.
            agIoPin(AG_IO_BOOST, true);
            vTaskDelay(pdMS_TO_TICKS(30));
            agIoPin(AG_IO_RELAY, true);
        } else if (!amp && wasAmp) { // The relay off the amplifier before its rail drops.
            agIoPin(AG_IO_RELAY, false);
            vTaskDelay(pdMS_TO_TICKS(10));
            agIoPin(AG_IO_BOOST, false);
        }
        const bool nmea = next.flags & AgNmea;
        if (nmea && (!(wanted_.flags & AgNmea) || next.baud != wanted_.baud)) openPort(AgNmeaBauds[next.baud]);
        else if (!nmea) closePort();
        // A new position, speed or heading restarts the track from it; otherwise it carries on.
        if (!nmea || !(wanted_.flags & AgNmea) || next.latitudeE7 != wanted_.latitudeE7 || next.longitudeE7 != wanted_.longitudeE7) {
            latitude_ = next.latitudeE7 / 1e7;
            longitude_ = next.longitudeE7 / 1e7;
        }
        if (nmea && !(wanted_.flags & AgNmea)) { clock_ = 0; nextAt_ = 0; }
        wanted_ = next;
        return true;
#else
        (void)utc;
        return false;
#endif
    }
    void off() {
        AgIoRequest none;
        none.latitudeE7 = wanted_.latitudeE7; none.longitudeE7 = wanted_.longitudeE7;
        uint8_t data[AgIoBytes];
        writeAgIo(data, none);
        apply(data, sizeof data, 0);
    }
    // NMEA output on time; drains what the port receives.
    void poll(uint32_t now, uint32_t utc) {
#ifdef AG_IO_BOOST
        if (!open_) return;
        uint8_t sink[64];
        while (uart_read_bytes(Port, sink, sizeof sink, 0) > 0) {}
        if (!(wanted_.flags & AgNmea)) return;
        const uint32_t period = 1000u / AgNmeaRates[wanted_.rate];
        if (!clock_) { // The first sentences: the module's clock where it is set, else noon on 2026-01-01.
            clock_ = uint64_t(utc ? utc : 1767268800u) * 100;
            nextAt_ = now + period;
        } else {
            if (int32_t(now - nextAt_) < 0) return;
            // Whole periods, as a receiver's epochs: the sentences' time never repeats, slips or goes back.
            const uint32_t periods = (now - nextAt_) / period + 1;
            nextAt_ += periods * period;
            clock_ += uint64_t(periods) * (period / 10);
            advance(periods * period / 1000.0);
            // The module's clock was set or corrected meanwhile (it counts whole seconds): taken over once.
            const int64_t off = utc ? int64_t(uint64_t(utc) * 100) - int64_t(clock_) : 0;
            if (off > 200 || off < -300) clock_ = uint64_t(utc) * 100;
            clock_ = (clock_ + period / 10 - 1) / (period / 10) * (period / 10); // On the rate's grid (a rate just changed).
        }
        // A baud rate too slow for the update rate skips whole updates; a full port would hold up the module.
        size_t room = 0;
        if (uart_get_tx_buffer_free_size(Port, &room) != ESP_OK || room < 700) return;
        sentences();
#else
        (void)now; (void)utc;
#endif
    }
private:
#ifdef AG_IO_BOOST
    static constexpr uart_port_t Port = UART_NUM_0;
    static constexpr int Tx = 7, Rx = 10;
    void openPort(uint32_t baud) {
        if (!open_) {
            if (uart_driver_install(Port, 512, 1024, 0, nullptr, 0) != ESP_OK) return;
            open_ = true;
        }
        const uart_config_t config{.baud_rate = int(baud), .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
                                   .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                                   .rx_flow_ctrl_thresh = 0, .source_clk = UART_SCLK_DEFAULT, .flags = {}};
        uart_param_config(Port, &config);
        uart_set_pin(Port, Tx, Rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    void closePort() {
        if (!open_) return;
        uart_wait_tx_done(Port, pdMS_TO_TICKS(50));
        uart_driver_delete(Port);
        gpio_reset_pin(gpio_num_t(Tx)); // The SP3232 input's own pull-up idles the line (mark).
        open_ = false;
    }
    void advance(double seconds) {
        const double metres = wanted_.speedDeciKmh / 36.0 * seconds; // 0.1 km/h = 1/36 m/s.
        const double heading = wanted_.headingDeci / 10.0 * M_PI / 180.0;
        constexpr double Earth = 6371000.0;
        latitude_ += metres * std::cos(heading) / Earth * 180.0 / M_PI;
        longitude_ += metres * std::sin(heading) / (Earth * std::cos(latitude_ * M_PI / 180.0)) * 180.0 / M_PI;
        if (latitude_ > 89.9) latitude_ = 89.9;
        if (latitude_ < -89.9) latitude_ = -89.9;
        if (longitude_ > 180) longitude_ -= 360;
        if (longitude_ < -180) longitude_ += 360;
    }
    static void angle(char *out, size_t size, double value, bool latitude) {
        const double magnitude = std::fabs(value);
        const unsigned degrees = unsigned(magnitude);
        const double minutes = (magnitude - degrees) * 60.0;
        std::snprintf(out, size, latitude ? "%02u%08.5f,%c" : "%03u%08.5f,%c", degrees, minutes,
                      latitude ? (value < 0 ? 'S' : 'N') : (value < 0 ? 'W' : 'E'));
    }
    void send(const char *body) {
        uint8_t sum = 0;
        for (const char *p = body; *p; ++p) sum ^= uint8_t(*p);
        char line[128];
        const int n = std::snprintf(line, sizeof line, "$%s*%02X\r\n", body, sum);
        if (n > 0) uart_write_bytes(Port, line, size_t(n) < sizeof line ? n : sizeof line - 1);
    }
    void sentences() {
        const uint32_t utc = uint32_t(clock_ / 100);
        const unsigned whole = utc % 86400u;
        const unsigned hh = whole / 3600, mm = whole / 60 % 60, ss = whole % 60, cs = unsigned(clock_ % 100);
        unsigned day = 1, month = 1, year = 26;
        { // Civil date (days since 1970-01-01).
            int z = int(utc / 86400) + 719468, era = z / 146097, doe = z - era * 146097;
            int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
            int mp = (5 * doy + 2) / 153;
            day = unsigned(doy - (153 * mp + 2) / 5 + 1);
            month = unsigned(mp < 10 ? mp + 3 : mp - 9);
            year = unsigned((yoe + era * 400 + (month <= 2)) % 100);
        }
        char lat[20], lon[20], body[112];
        angle(lat, sizeof lat, latitude_, true);
        angle(lon, sizeof lon, longitude_, false);
        const double kmh = wanted_.speedDeciKmh / 10.0, knots = kmh / 1.852, course = wanted_.headingDeci / 10.0;
        // A corrected fix also has the age of its corrections and a reference station; RMC and VTG say D.
        const unsigned quality = AgNmeaFixes[wanted_.fix].quality;
        const bool corrected = quality > 1;
        const char mode = corrected ? 'D' : 'A';
        std::snprintf(body, sizeof body, "GPGGA,%02u%02u%02u.%02u,%s,%s,%u,%s,250.0,M,-30.0,M,%s", hh, mm, ss, cs, lat, lon, quality,
                      corrected ? "12,0.7" : "10,0.9", corrected ? "1.0,0120" : ",");
        send(body);
        std::snprintf(body, sizeof body, "GPRMC,%02u%02u%02u.%02u,A,%s,%s,%.2f,%.1f,%02u%02u%02u,,,%c", hh, mm, ss, cs, lat, lon,
                      knots, course, day, month, year, mode);
        send(body);
        std::snprintf(body, sizeof body, "GPVTG,%.1f,T,,M,%.2f,N,%.2f,K,%c", course, knots, kmh, mode);
        send(body);
    }
    bool open_ = false;
    double latitude_ = 45.0, longitude_ = -93.0;
    uint64_t clock_ = 0; // The simulated receiver's UTC, 0.01 s since 1970; 0: not started.
    uint32_t nextAt_ = 0;
#endif
    AgIoRequest wanted_{};
};
}
