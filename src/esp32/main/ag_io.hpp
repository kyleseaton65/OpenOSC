#pragma once
// OpenAG Meter AG I/O board: put the relay on DIRECT and the 15 V boost off at startup,
// and keep them there through deep sleep. No-op on other boards.
#include "driver/gpio.h"
#include "swd/pins.h"
#include <initializer_list>

namespace openosc::companion {
inline void agIoSafeStart() {
#ifdef AG_IO_BOOST
    for (gpio_num_t pin : {gpio_num_t(AG_IO_BOOST), gpio_num_t(AG_IO_RELAY)}) {
        gpio_hold_dis(pin);
        gpio_reset_pin(pin);
        gpio_set_direction(pin, GPIO_MODE_OUTPUT);
        gpio_set_level(pin, 0);
        gpio_hold_en(pin);
    }
    gpio_deep_sleep_hold_en();
#endif
}
}
