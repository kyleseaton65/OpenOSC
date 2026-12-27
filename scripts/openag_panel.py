#!/usr/bin/env python3
"""Stage the OpenAG Remote panel for the AG I/O board's ESP32 (env esp32c3-agio-panel).

Downloads the official OpenOSC Panel release (MIT License, Copyright (c) 2026 Fyfar,
https://github.com/Fyfar/openosc-panel), applies the same menu-style fix as
build_firmware.py, and renames the panel's visible product names to OpenAG. Code that
identifies the meter (the *IDN? reply starting "OpenOSC") and the MIT notice are kept.

    python scripts/openag_panel.py [--tag v0.49.0] [--source local.html.gz]
"""

import argparse
import gzip
from hashlib import sha256
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_firmware as bf  # noqa: E402

OUTPUT = bf.ROOT / "build" / "esp32c3-agio" / "panel"
# Visible text only: (old, new), each expected at least once.
RENAMES = [
    (b"OpenOSC Panel", b"OpenAG Remote"),
    (b"OpenOSC firmware {fw} or newer", b"OpenAG Meter firmware {fw} or newer"),
    (b"Needs OpenOSC {fw} or newer", b"Needs OpenAG Meter {fw} or newer"),
    (b"needs OpenOSC ${En.v022} or newer", b"needs OpenAG Meter ${En.v022} or newer"),
    (b"setting it up here needs OpenOSC {fw})", b"setting it up here needs OpenAG Meter {fw})"),
    (b"This panel needs OpenOSC {fw} or newer", b"This panel needs OpenAG Meter {fw} or newer"),
    (b"update OpenOSC\"", b"update the OpenAG Meter firmware\""),
    (b"firmware:`OpenOSC ${", b"firmware:`OpenAG Meter ${"),
    (b"No OpenOSC reply to *IDN?", b"No OpenAG Meter reply to *IDN?"),
    (b"OpenOSC {fw} is older than this", b"OpenAG Meter {fw} is older than this"),
    (b'name??"OpenOSC"', b'name??"OpenAG"'),
]


# The safety badge: "Not isolated" on USB (PC ground tied to probe ground), "Wireless" over Wi-Fi or BLE.
# The meter can't report a charging cable or a wired AG connector, so a wireless link never claims isolation.
BADGE_OLD = (b'className:"flex items-center gap-1.5 rounded border border-amber/40 px-2 py-0.5 text-xs font-medium text-amber",'
             b'title:Je("USB ground is tied to probe ground. Never measure mains while tethered."),')
BADGE_NEW = (b'className:"usb"===hi.kind?"flex items-center gap-1.5 rounded border border-amber/40 px-2 py-0.5 text-xs font-medium text-amber"'
             b':"flex items-center gap-1.5 rounded border border-accent/40 px-2 py-0.5 text-xs font-medium text-accent",'
             b'title:"usb"===hi.kind?Je("USB ground is tied to probe ground. Never measure mains while tethered.")'
             b':"Wireless link to this computer. The meter is isolated only when its USB cable and the AG connector are unplugged.",')
BADGE_TEXT = (b'children:Je("Not isolated")', b'children:"usb"===hi.kind?Je("Not isolated"):"Wireless"')


def rebrand(html):
    for old, new in ((BADGE_OLD, BADGE_NEW), BADGE_TEXT):
        if html.count(old) != 1:
            raise ValueError("The panel's isolation badge has changed; update openag_panel.py")
        html = html.replace(old, new)
    for old, new in RENAMES:
        if old not in html:
            print(f"note: {old.decode()!r} not in this panel release; left as is")
        html = html.replace(old, new)
    if b"MIT" not in html and b"Fyfar" not in html:
        raise ValueError("The panel's MIT notice is missing")
    # The credit, in the page's head, for anyone reading the source.
    notice = (b"<!-- OpenAG Remote: the OpenOSC Panel by Fyfar (MIT License, "
              b"https://github.com/Fyfar/openosc-panel), renamed for the OpenAG Meter. -->\n")
    return html.replace(b"<head>", b"<head>\n" + notice, 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tag", help="a panel release tag such as v0.49.0 (default: latest)")
    parser.add_argument("--source", type=Path, help="use this .html.gz instead of downloading")
    options = parser.parse_args()
    if options.source:
        data = bf.apply_panel_menu_fix(options.source.read_bytes())
    else:
        with __import__("tempfile").TemporaryDirectory() as directory:
            data = bf.download_panel(Path(directory), options.tag)
    html = rebrand(gzip.decompress(data))
    out = gzip.compress(html, compresslevel=9, mtime=0)
    if len(out) > bf.PANEL_SIZE_LIMIT:
        raise SystemExit(f"OpenAG Remote bundle is {len(out):,} bytes, over {bf.PANEL_SIZE_LIMIT:,}")
    bf.stage_panel(OUTPUT, out)
    print(f"{OUTPUT / bf.PANEL_ASSET} ({len(out):,} bytes, SHA-256 {sha256(out).hexdigest()})")


if __name__ == "__main__":
    main()
