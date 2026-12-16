# OpenAG Meter start screen

`theme_a.py` draws the start screen (concept A1, "Field at dawn" in the meter's UI theme colours)
using helpers from `concepts.py` and the Inter fonts (`/usr/share/fonts/opentype/inter/`).

```sh
python3 art/boot_splash/theme_a.py /tmp/out "Based on OpenOSC (GPL-3.0)  ·  OpenAG Meter by Kyle Seaton"
```

The result (`concept-A1.png`) is quantised to 256 colours and stored as
`config/boot_splash/openag.rgb565.z` (zlib of 320 x 240 little-endian RGB565), with a preview in
`config/boot_splash/openag.png`. `scripts/boot_splash.py` packs it into the firmware and Recovery at
build time. The palette must stay at 256 colours or fewer.
