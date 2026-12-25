#pragma once
#include "sdkconfig.h"

#if CONFIG_IDF_TARGET_ESP32S3
#define COMPANION_SWCLK 13
#define COMPANION_SWDIO 12
#else
#define COMPANION_SWCLK 4
#define COMPANION_SWDIO 3
#endif
#ifdef OPENOSC_AG_IO_BOARD
// OpenAG Meter AG I/O board: IO5 = boost enable, IO6 = relay, so move these.
// IO0 is unconnected (internal pull-up keeps Recovery unrequested); NRST is not wired.
#define COMPANION_RECOVERY 0
#define COMPANION_NRST 8
#define AG_IO_BOOST 5
#define AG_IO_RELAY 6
#else
#define COMPANION_RECOVERY 5
#define COMPANION_NRST 6
#endif
