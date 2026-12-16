import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

S = 4  # supersample
W, H = 320, 240
F = "/usr/share/fonts/opentype/inter/"


def font(name, px):
    return ImageFont.truetype(F + name, int(px * S))


def canvas(bg):
    im = Image.new("RGB", (W * S, H * S), bg)
    return im, ImageDraw.Draw(im)


def to565(im):
    small = im.resize((W, H), Image.LANCZOS)
    px = [((r >> 3) << 3 | r >> 5, (g >> 2) << 2 | g >> 6, (b >> 3) << 3 | b >> 5) for r, g, b in small.getdata()]
    out = Image.new("RGB", (W, H)); out.putdata(px)
    return out


def s(*v):
    return [x * S for x in v]


def text_c(d, cx, y, t, f, fill, track=0):
    if track == 0:
        w = d.textlength(t, font=f)
        d.text((cx * S - w / 2, y * S), t, font=f, fill=fill)
        return
    widths = [d.textlength(c, font=f) for c in t]
    total = sum(widths) + track * S * (len(t) - 1)
    x = cx * S - total / 2
    for c, w in zip(t, widths):
        d.text((x, y * S), c, font=f, fill=fill); x += w + track * S


def wordmark(d, cx, y, size, open_col, ag_col, meter_col, meter_size=None, meter_gap=6, track=8):
    f = font("InterDisplay-Black.otf", size)
    w1 = d.textlength("Open", font=f); w2 = d.textlength("AG", font=f)
    x = cx * S - (w1 + w2) / 2
    d.text((x, y * S), "Open", font=f, fill=open_col)
    d.text((x + w1, y * S), "AG", font=f, fill=ag_col)
    ms = meter_size or size * 0.36
    text_c(d, cx, y + size * 1.05 + meter_gap, "METER", font("Inter-Bold.otf", ms), meter_col, track=track)


def wave(d, pts_fn, x0, x1, width, fill, step=0.5):
    pts = [(x * S, pts_fn(x) * S) for x in [x0 + i * step for i in range(int((x1 - x0) / step) + 1)]]
    d.line(pts, fill=fill, width=int(width * S), joint="curve")


# ---------- A: Field at dawn ----------
def concept_a():
    im, d = canvas((10, 22, 16))
    # sky gradient
    for y in range(0, 130 * S):
        t = y / (130 * S)
        c = tuple(int(a + (b - a) * t) for a, b in zip((12, 26, 30), (38, 52, 30)))
        d.line([(0, y), (W * S, y)], fill=c)
    hz = 130
    # sun
    d.ellipse(s(160 - 34, hz - 34, 160 + 34, hz + 34), fill=(255, 184, 28))
    # field
    d.rectangle(s(0, hz, W, H), fill=(22, 60, 28))
    # rows converging to vanishing point
    vx, vy = 160, hz
    for i in range(-9, 10):
        bx = 160 + i * 48
        d.polygon([(vx * S, vy * S), ((bx - 10) * S, H * S), ((bx + 10) * S, H * S)], fill=(64, 146, 52))
    for y in range(hz * S, (hz + 30) * S):
        t = 1 - (y - hz * S) / (30 * S)
        d.line([(0, y), (W * S, y)], fill=(36, 84, 34) if t > 0 else None)
        if t < 0.5: break
    # waveform horizon (signal over the land)
    def f(x):
        u = x - 160
        return hz - 1 - (22 * math.exp(-(u / 6) ** 2) - 9 * math.exp(-((u - 11) / 5) ** 2) - 6 * math.exp(-((u + 10) / 5) ** 2))
    wave(d, f, 0, W, 3, (120, 230, 90))
    d.rectangle(s(0, hz + 1, W, hz + 2), fill=(22, 60, 28))
    wordmark(d, 160, 12, 54, (255, 255, 255), (255, 196, 40), (220, 240, 210), meter_size=17, meter_gap=2, track=10)
    # dark band for text legibility under sun
    return im


# ---------- B: Leaf pulse badge ----------
def leaf(d, cx, cy, r, fill, vein, vein_w):
    a = math.radians(45)
    def tf(x, y):
        return ((x * math.cos(a) - y * math.sin(a) + cx) * S, (x * math.sin(a) + y * math.cos(a) + cy) * S)
    n = 160
    right = []
    for i in range(n + 1):
        u = -1 + 2 * i / n          # -1 tip (top) .. +1 base
        w = 0.58 * (1 - u) ** 0.9 * (1 + u) ** 0.55 / 1.3
        right.append((w * r, u * r))
    pts = right + [(-x, y) for x, y in reversed(right)]
    d.polygon([tf(x, y) for x, y in pts], fill=fill)
    # stem
    d.line([tf(0, r * 0.9), tf(0.05 * r, r * 1.25)], fill=fill, width=int(vein_w * 1.6 * S))
    # midrib: flat, one pulse, flat
    mid = []
    for i in range(n + 1):
        u = -0.8 + 1.75 * i / n
        k = u / r * r
        x = r * (0.34 * math.exp(-((u + 0.05) / 0.07) ** 2) - 0.22 * math.exp(-((u - 0.13) / 0.07) ** 2))
        mid.append(tf(x, u * r))
    d.line(mid, fill=vein, width=int(vein_w * S), joint="curve")


def concept_b():
    im, d = canvas((8, 20, 14))
    # subtle scope grid
    for x in range(0, W, 20):
        d.line(s(x, 0, x, H), fill=(16, 34, 24), width=S)
    for y in range(0, H, 20):
        d.line(s(0, y, W, y), fill=(16, 34, 24), width=S)
    # badge
    d.rounded_rectangle(s(110, 16, 210, 116), radius=22 * S, fill=(124, 200, 60))
    leaf(d, 160, 64, 42, (14, 46, 22), (190, 245, 120), 4)
    wordmark(d, 160, 126, 58, (255, 255, 255), (148, 222, 72), (190, 210, 196), meter_size=18, meter_gap=4, track=11)
    return im


# ---------- C: High-vis sunlight ----------
def wheat(d, x, ybot, h, col, lean=0):
    d.line(s(x, ybot, x + lean, ybot - h), fill=col, width=int(3 * S))
    for i in range(6):
        yy = ybot - h + 6 + i * 9
        xx = x + lean * (1 - (yy - (ybot - h)) / h)
        for side in (-1, 1):
            cx, cy = xx + side * 6, yy + 2
            d.ellipse(s(cx - 4.5, cy - 7, cx + 4.5, cy + 7), fill=col)
    d.ellipse(s(x + lean - 4, ybot - h - 10, x + lean + 4, ybot - h + 6), fill=col)


def concept_c():
    im, d = canvas((255, 196, 0))
    ink = (18, 18, 18)
    # bottom black band with waveform cut-out
    d.rectangle(s(0, 176, W, H), fill=ink)
    def f(x):
        return 207 - 14 * math.sin(x / 14.0) * (0.4 + 0.6 * math.exp(-((x - 160) / 60) ** 2))
    wave(d, f, 0, W, 4, (255, 196, 0))
    # wheat icon left of wordmark
    wordmark(d, 160, 22, 66, ink, (0, 92, 40), ink, meter_size=24, meter_gap=16, track=14)
    return im


# ---------- D: Scope trace becomes hills ----------
def concept_d():
    im, d = canvas((6, 12, 20))
    for x in range(0, W, 32):
        d.line(s(x, 0, x, H), fill=(18, 30, 44), width=S)
    for y in range(8, H, 32):
        d.line(s(0, y, W, y), fill=(18, 30, 44), width=S)
    base = 196
    def hills(x):
        return base - 26 * math.exp(-((x - 70) / 55) ** 2) - 18 * math.exp(-((x - 230) / 50) ** 2) - 4 * math.sin(x / 9)
    pts = [(0, H * S)] + [(x * S, hills(x) * S) for x in range(0, W + 1)] + [(W * S, H * S)]
    d.polygon(pts, fill=(16, 70, 36))
    # crop rows on hills
    for k in range(1, 5):
        wave(d, lambda x, k=k: hills(x) + k * 9 + (k * 2) * math.sin(x / 30 + k), 0, W, 1.6, (40, 120, 52))
    # trace = hill line, glowing
    glow = Image.new("RGB", im.size, (0, 0, 0)); gd = ImageDraw.Draw(glow)
    wave(gd, hills, 0, W, 5, (60, 255, 120))
    glow = glow.filter(ImageFilter.GaussianBlur(5 * S))
    im = Image.composite(im, im, Image.new("L", im.size, 255))
    from PIL import ImageChops
    im = ImageChops.add(im, glow)
    d = ImageDraw.Draw(im)
    wave(d, hills, 0, W, 2.5, (150, 255, 170))
    # sun as scope cursor dot
    d.ellipse(s(256, 112, 276, 132), fill=(255, 190, 40))
    wordmark(d, 160, 26, 60, (240, 248, 255), (90, 240, 130), (150, 190, 170), meter_size=19, meter_gap=4, track=12)
    return im


concepts = {"A": ("Field at dawn", concept_a), "B": ("Leaf pulse", concept_b),
            "C": ("High-vis", concept_c), "D": ("Scope hills", concept_d)}

if __name__ == "__main__":
    out = sys.argv[1]
    tiles = []
    for k, (name, fn) in concepts.items():
        img = to565(fn())
        img.save(f"{out}/concept-{k}.png")
        tiles.append((k, name, img))
    # contact sheet: 2x2 at 2x scale with labels
    pad, lab = 24, 34
    sheet = Image.new("RGB", (2 * (W * 2) + 3 * pad, 2 * (H * 2 + lab) + 3 * pad), (236, 236, 232))
    sd = ImageDraw.Draw(sheet)
    lf = ImageFont.truetype(F + "Inter-Bold.otf", 22)
    for i, (k, name, img) in enumerate(tiles):
        cx, cy = i % 2, i // 2
        x = pad + cx * (W * 2 + pad); y = pad + cy * (H * 2 + lab + pad)
        sd.text((x, y), f"{k}  {name}", font=lf, fill=(30, 30, 30))
        sheet.paste(img.resize((W * 2, H * 2), Image.NEAREST), (x, y + lab))
    sheet.save(f"{out}/concepts-sheet.png")
