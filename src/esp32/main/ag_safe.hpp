#pragma once
// OpenAG Meter AG I/O board: the relay and boost pins in their safe state (no-op on other boards).
// Shared by the application and Recovery.
#include "driver/gpio.h"
#include "swd/pins.h"
#include <initializer_list>

namespace openosc::companion {
#ifdef AG_IO_BOOST
inline void agIoPin(int pin, bool on) {
    const auto io = gpio_num_t(pin);
    gpio_hold_dis(io);
    gpio_set_level(io, on);
    gpio_hold_en(io); // Kept through deep sleep and resets of the application.
}
#endif
// Relay on DIRECT and boost off from the first instruction of the app and Recovery, and before sleep.
inline void agIoSafeStart() {
#ifdef AG_IO_BOOST
    for (int pin : {AG_IO_RELAY, AG_IO_BOOST}) {
        gpio_hold_dis(gpio_num_t(pin));
        gpio_reset_pin(gpio_num_t(pin));
        gpio_set_direction(gpio_num_t(pin), GPIO_MODE_OUTPUT);
        agIoPin(pin, false);
    }
    gpio_deep_sleep_hold_en();
#endif
}

}
