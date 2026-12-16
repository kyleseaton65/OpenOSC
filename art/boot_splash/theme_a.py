import math, sys
sys.path.insert(0, "/tmp/logo")
from concepts import *
from PIL import ImageChops

def hexc(h): return ((h >> 16) & 255, (h >> 8) & 255, h & 255)
BG, PANEL, GRID, FG, MUTED = hexc(0x0b1120), hexc(0x132034), hexc(0x243449), hexc(0xe2e8f0), hexc(0x94a3b8)
ACCENT, CH1, GEN, GREEN = hexc(0x38bdf8), hexc(0xfacc15), hexc(0xfb923c), hexc(0x4ade80)

def mix(a, b, t): return tuple(int(x + (y - x) * t) for x, y in zip(a, b))

def themed(row_col, pulse_col):
    im, d = canvas(BG)
    hz = 130
    for y in range(0, hz * S):
        t = (y / (hz * S)) ** 2.2
        d.line([(0, y), (W * S, y)], fill=mix(BG, mix(PANEL, GEN, 0.18), t))
    # faint scope grid in sky
    for x in range(0, W + 1, 32):
        d.line(s(x, 0, x, hz), fill=mix(BG, GRID, 0.6), width=S)
    for y in range(2, hz, 32):
        d.line(s(0, y, W, y), fill=mix(BG, GRID, 0.6), width=S)
    # sun glow + sun
    glow = Image.new("RGB", im.size, (0, 0, 0)); gd = ImageDraw.Draw(glow)
    gd.ellipse(s(160 - 44, hz - 44, 160 + 44, hz + 44), fill=mix((0, 0, 0), GEN, 0.55))
    glow = glow.filter(ImageFilter.GaussianBlur(10 * S))
    im = ImageChops.add(im, glow); d = ImageDraw.Draw(im)
    d.ellipse(s(160 - 34, hz - 34, 160 + 34, hz + 34), fill=CH1)
    # field
    d.rectangle(s(0, hz, W, H), fill=PANEL)
    for i in range(-9, 10):
        bx = 160 + i * 48
        d.polygon([(160 * S, hz * S), ((bx - 10) * S, H * S), ((bx + 10) * S, H * S)], fill=row_col)
    # fade rows into horizon haze
    for y in range(hz * S, (hz + 26) * S):
        t = (y - hz * S) / (26 * S)
        haze = Image.new("RGB", (W * S, 1), PANEL)
        line = im.crop((0, y, W * S, y + 1))
        im.paste(Image.blend(haze, line, t), (0, y))
    d = ImageDraw.Draw(im)
    def f(x):
        u = x - 160
        return hz - 1 - (22 * math.exp(-(u / 6) ** 2) - 9 * math.exp(-((u - 11) / 5) ** 2) - 6 * math.exp(-((u + 10) / 5) ** 2))
    # pulse glow
    glow = Image.new("RGB", im.size, (0, 0, 0)); gd = ImageDraw.Draw(glow)
    wave(gd, f, 0, W, 6, mix((0, 0, 0), pulse_col, 0.6))
    im = ImageChops.add(im, glow.filter(ImageFilter.GaussianBlur(4 * S))); d = ImageDraw.Draw(im)
    wave(d, f, 0, W, 3, pulse_col)
    wordmark(d, 160, 12, 54, FG, CH1, MUTED, meter_size=17, meter_gap=2, track=10)
    if CREDIT:
        band = Image.new("RGB", (W * S, 20 * S), BG)
        im.paste(Image.blend(im.crop((0, (H - 20) * S, W * S, H * S)), band, 0.82), (0, (H - 20) * S))
        d = ImageDraw.Draw(im)
        d.line(s(0, H - 20, W, H - 20), fill=GRID, width=S)
        text_c(d, 160, H - 15.5, CREDIT, font("Inter-SemiBold.otf", 10.5), MUTED)
    return im

out = sys.argv[1]
CREDIT = sys.argv[2] if len(sys.argv) > 2 else ""
v = {"A1": ("Blue field (theme accent rows)", mix(PANEL, ACCENT, 0.45), ACCENT),
     "A2": ("Green field (theme green rows)", mix(PANEL, GREEN, 0.5), ACCENT)}
tiles = []
for k, (name, rc, pc) in v.items():
    img = to565(themed(rc, pc)); img.save(f"{out}/concept-{k}.png"); tiles.append((k, name, img))
pad, lab = 24, 34
sheet = Image.new("RGB", (2 * (W * 2) + 3 * pad, H * 2 + lab + 2 * pad), (236, 236, 232))
sd = ImageDraw.Draw(sheet); lf = ImageFont.truetype(F + "Inter-Bold.otf", 22)
for i, (k, name, img) in enumerate(tiles):
    x = pad + i * (W * 2 + pad)
    sd.text((x, pad), f"{k}  {name}", font=lf, fill=(30, 30, 30))
    sheet.paste(img.resize((W * 2, H * 2), Image.NEAREST), (x, pad + lab))
sheet.save(f"{out}/themed-sheet.png")
