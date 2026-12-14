#!/usr/bin/env python3
"""Preview of the v5 layout (overview page + one detail page per spot),
following the e-ink dashboard concept: blue header, white cards with black
outlines, green spot tiles, red for the best day, blue wave accents.

Usage: python3 tools/preview_pages.py tools/sample_bundle.json OUTDIR
Writes OUTDIR/overview.png and OUTDIR/spot_<n>.png (800x480, panel colours).
"""
import json
import math
import os
import sys
from datetime import datetime, timedelta

from PIL import Image, ImageDraw, ImageFont

import preview as P
from preview import W, H, compass, mix

# Spectra 6 pigments, as they roughly look on the panel.
WHITE = (243, 242, 236)
INK = (28, 28, 32)
RED = (196, 40, 36)
YELLOW = (236, 200, 40)
BLUE = (30, 84, 186)
GREEN = (36, 116, 64)

HEAD_H = 34
NDAYS = 5
QCOL = {"off": GREEN, "cross": YELLOW, "on": RED}
FD = "/usr/share/fonts/opentype/inter/InterDisplay-{}.otf"
FT = "/usr/share/fonts/opentype/inter/Inter-{}.otf"


def fd(style, size): return ImageFont.truetype(FD.format(style), size)   # display (headings, numbers)
def ft(style, size): return ImageFont.truetype(FT.format(style), size)   # text


# ---------- data ----------

def load(src):
    b = json.load(open(src))
    now = datetime.fromisoformat(b["generated"]).replace(tzinfo=None)
    sunset = datetime.fromisoformat(b["sunset_today"])
    start = 1 if now >= sunset else 0
    for s in b["spots"]:
        s["facing"] = P.FACING[s["name"]]
        s["start"] = start
        s["shown"] = s["days"][start:start + NDAYS]
        for day in s["shown"]:
            osd = s.get("openswells", {}).get(day["date"])
            if osd:
                day["lo"], day["hi"], day["hi_ft"] = osd[0], osd[1], osd[2]
            else:
                day["lo"] = max(0, math.floor(day["wave_max_ft"] * 0.8))
                day["hi"] = max(1, math.ceil(day["wave_max_ft"]))
                day["hi_ft"] = day["wave_max_ft"]
    return b, now, sunset


def surf(day): return f"<{day['hi']}" if day["lo"] == 0 else f"{day['lo']}-{day['hi']}"


def dname(date, now): return datetime.strptime(date, "%Y-%m-%d").strftime("%a %-d")


def best(spot): return max(range(NDAYS), key=lambda i: spot["shown"][i]["hi_ft"])


def quality(spot, deg):
    diff = abs((deg - (spot["facing"] + 180) + 180) % 360 - 180)
    return "off" if diff <= 45 else "cross" if diff <= 110 else "on"


CONDITION_COL = {"epic": BLUE, "good": GREEN, "fair": YELLOW, "poor": RED, "flat": None}


def condition(day):
    """OpenSwells' per-day condition. The saved sample predates it, so fall back to height."""
    if day.get("condition"):
        return day["condition"]
    h = day["hi_ft"]
    return "flat" if h < 1 else "poor" if h < 3 else "fair" if h < 5 else "good" if h < 10 else "epic"


def tides_on(spot, date): return [t for t in spot["tides"] if t["time"].startswith(date)]


def hm(t):
    tt = datetime.strptime(t["time"], "%Y-%m-%d %H:%M")
    return tt.strftime("%-I:%M") + ("a" if tt.hour < 12 else "p")


def tide_curve(tides, t0, t1, step_min=20):
    ev = [(datetime.strptime(t["time"], "%Y-%m-%d %H:%M"), t["ft"]) for t in tides]
    out, t = [], t0
    while t <= t1:
        for (ta, ha), (tb, hb) in zip(ev, ev[1:]):
            if ta <= t <= tb:
                f = (t - ta) / (tb - ta)
                out.append((t, ha + (hb - ha) * (1 - math.cos(math.pi * f)) / 2))
                break
        t += timedelta(minutes=step_min)
    return out


def hourly(spot):
    """Hourly offshore curve for the shown days, scaled per day to OpenSwells."""
    st = spot["start"]
    ser = list(spot["hourly_wave_ft"][st * 24:(st + NDAYS) * 24])
    for di, day in enumerate(spot["shown"]):
        if day["wave_max_ft"] > 0.1:
            f = day["hi_ft"] / day["wave_max_ft"]
            for k in range(di * 24, min(len(ser), di * 24 + 24)):
                if ser[k] is not None:
                    ser[k] *= f
    return ser


# ---------- drawing primitives ----------

def inside_round(x, y, x0, y0, x1, y1, r):
    cx = x0 + r if x < x0 + r else x1 - r if x > x1 - r else x
    cy = y0 + r if y < y0 + r else y1 - r if y > y1 - r else y
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def dither(d, box, c1, c2, frac, radius=0):
    x0, y0, x1, y1 = [int(v) for v in box]
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if radius and not inside_round(x, y, x0, y0, x1, y1, radius):
                continue
            d.point((x, y), fill=mix(c1, c2, frac, x, y))


def PINK(d, box): d.rounded_rectangle([int(v) for v in box], 6, outline=RED, width=3)   # best day: red border


def card(d, box, r=10, w=2):
    d.rounded_rectangle(box, r, fill=WHITE, outline=INK, width=w)


def chip(d, x0, y0, x1, y1, text, hot=False, size=13):
    d.rounded_rectangle([x0, y0, x1, y1], 6, fill=RED if hot else WHITE, outline=RED if hot else INK, width=2)
    d.text(((x0 + x1) / 2, (y0 + y1) / 2), text, font=fd("Bold", size), fill=WHITE if hot else INK, anchor="mm")


def with_ft(d, x, y, label, size, color=INK, center=False):
    fb, fs = fd("ExtraBold", size), fd("Bold", int(size * 0.55))
    wl = d.textlength(label, font=fb)
    total = wl + 3 + d.textlength("ft", font=fs)
    if center:
        x -= total / 2
    d.text((x, y), label, font=fb, fill=color)
    d.text((x + wl + 3, y + size * 0.42), "ft", font=fs, fill=color)
    return total


def wave_deco(d, box, h=20, color=BLUE):
    """Card with a blue swell rising into its bottom-right corner."""
    card(d, box)
    x0, y0, x1, y1 = box
    xs = x0 + (x1 - x0) * 0.45
    pts = []
    for i in range(41):
        f = i / 40
        pts.append((xs + (x1 - 6 - xs) * f, y1 - 4 - h * (f ** 1.6) - 3 * math.sin(f * math.pi * 2)))
    pts += [(x1 - 4, y1 - 4), (xs, y1 - 4)]
    d.polygon(pts, fill=color)
    d.rounded_rectangle(box, 10, outline=INK, width=2)


# icons (simple strokes and arcs, so the firmware can draw the same)

def icon_wave(d, x, y, s, color):
    """A breaking wave silhouette: face rising to a lip that curls over a tube."""
    def bez(p0, p1, p2, p3, n=10):
        return [((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * p1[0] + 3 * (1 - t) * t * t * p2[0] + t ** 3 * p3[0],
                 (1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * p1[1] + 3 * (1 - t) * t * t * p2[1] + t ** 3 * p3[1])
                for t in (i / n for i in range(n + 1))]
    pts = (bez((0, 0.95), (0.25, 0.9), (0.3, 0.1), (0.68, 0.08))        # back of the wave up to the crest
           + bez((0.68, 0.08), (0.95, 0.06), (1.02, 0.4), (0.86, 0.5))  # lip pitching over
           + bez((0.86, 0.5), (0.8, 0.3), (0.58, 0.3), (0.56, 0.55))    # inside of the tube
           + bez((0.56, 0.55), (0.55, 0.75), (0.75, 0.9), (1.0, 0.95)))  # down to the flats
    d.polygon([(x + px * s, y + py * s) for px, py in pts], fill=color)


def _bez(p0, p1, p2, p3, n=12):
    return [((1 - t) ** 3 * p0[0] + 3 * (1 - t) ** 2 * t * p1[0] + 3 * (1 - t) * t * t * p2[0] + t ** 3 * p3[0],
             (1 - t) ** 3 * p0[1] + 3 * (1 - t) ** 2 * t * p1[1] + 3 * (1 - t) * t * t * p2[1] + t ** 3 * p3[1])
            for t in (i / n for i in range(n + 1))]


def _curl(cx, cy, r0, a0, a1, r1=None, n=16):
    """Points along a circle (or a tightening spiral, r0 -> r1) from angle a0 to a1, screen degrees."""
    r1 = r0 if r1 is None else r1
    return [(cx + (r0 + (r1 - r0) * i / n) * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + (r0 + (r1 - r0) * i / n) * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


WAVE_PATHS = {
    # Unit-square strokes in the style of the "Option A" sheet. Each path is a
    # chain of cubic Bezier segments: [start, (c1, c2, end), (c1, c2, end), ...].
    "good": [
        [(0.03, 0.84), ((0.38, 0.84), (0.36, 0.12), (0.62, 0.12)),     # back of the wave up to the crest
                       ((0.84, 0.12), (0.96, 0.28), (0.92, 0.46)),     # lip throwing forward and down
                       ((0.90, 0.56), (0.78, 0.56), (0.78, 0.46))],    # tip curling back in
        [(0.58, 0.16), ((0.48, 0.36), (0.50, 0.74), (0.97, 0.84))],   # the face, scooping down under the lip
        [(0.03, 0.86), ((0.35, 0.86), (0.65, 0.86), (0.97, 0.86))],   # the water it breaks onto
    ],
    "fair": [
        [(0.02, 0.76), ((0.16, 0.76), (0.20, 0.36), (0.38, 0.36)),
                       ((0.50, 0.36), (0.58, 0.46), (0.55, 0.56)),
                       ((0.54, 0.62), (0.46, 0.62), (0.47, 0.54))],
        [(0.35, 0.40), ((0.30, 0.56), (0.36, 0.74), (0.58, 0.78))],
        [(0.52, 0.78), ((0.64, 0.78), (0.66, 0.54), (0.78, 0.54)),
                       ((0.88, 0.54), (0.93, 0.62), (0.91, 0.68)),
                       ((0.90, 0.72), (0.84, 0.72), (0.85, 0.66))],
        [(0.76, 0.57), ((0.73, 0.66), (0.78, 0.76), (0.98, 0.78))],
    ],
    "poor": [
        [(0.02, 0.70), ((0.10, 0.70), (0.12, 0.48), (0.22, 0.48)),
                       ((0.30, 0.48), (0.32, 0.62), (0.27, 0.64)),
                       ((0.33, 0.72), (0.38, 0.70), (0.40, 0.68)),
                       ((0.46, 0.66), (0.47, 0.48), (0.56, 0.48)),
                       ((0.64, 0.48), (0.66, 0.62), (0.61, 0.64)),
                       ((0.67, 0.72), (0.72, 0.70), (0.74, 0.68)),
                       ((0.80, 0.66), (0.81, 0.48), (0.89, 0.48)),
                       ((0.96, 0.48), (0.98, 0.60), (0.94, 0.64))],
    ],
    "flat": [
        [(0.08, 0.46), ((0.36, 0.46), (0.64, 0.46), (0.92, 0.46))],
        [(0.08, 0.66), ((0.36, 0.66), (0.64, 0.66), (0.92, 0.66))],
    ],
}
WAVE_PATHS["epic"] = WAVE_PATHS["good"]


def icon_condition(d, x, y, s, cond, color, weight=0.085):
    """Condition wave, drawn 8x larger with round strokes and scaled down,
    then thresholded so it stays crisp in a single panel colour."""
    k = 8
    S = int(s * k)
    m = Image.new("L", (S, S), 0)
    md = ImageDraw.Draw(m)
    r = weight * S / 2

    def dot(px, py):
        md.ellipse([px - r, py - r, px + r, py + r], fill=255)

    for path in WAVE_PATHS[cond]:
        p0 = path[0]
        pts = []
        for c1, c2, p3 in path[1:]:
            pts += _bez(p0, c1, c2, p3, n=40)
            p0 = p3
        pts = [(px * S, py * S) for px, py in pts]
        md.line(pts, fill=255, width=int(2 * r))
        for px, py in pts:
            dot(px, py)
    if cond == "epic":                     # spray off the lip
        for sx, sy, sr in ((0.90, 0.10, 0.055), (0.80, 0.02, 0.045), (0.98, 0.24, 0.04)):
            md.ellipse([(sx - sr) * S, (sy - sr) * S, (sx + sr) * S, (sy + sr) * S], fill=255)
    m = m.resize((s, s), Image.LANCZOS).point(lambda v: 255 if v >= 110 else 0)
    d._image.paste(Image.new("RGB", (s, s), color), (int(x), int(y)), m)


def icon_wind(d, x, y, s, color):
    w = max(2, int(s * 0.12))
    for l, yy in ((0.8, 0.25), (1.0, 0.5), (0.6, 0.75)):
        d.line([(x, y + s * yy), (x + s * l, y + s * yy)], fill=color, width=w)
    d.arc([x + s * 0.6, y, x + s * 0.95, y + s * 0.5], 270, 90, fill=color, width=w)


def icon_tide(d, x, y, s, color):
    w = max(2, int(s * 0.11))
    for k in range(3):
        yy = y + s * (0.25 + 0.27 * k)
        d.line([(x + s * i / 12, yy + math.sin(i / 12 * math.pi * 2) * s * 0.08) for i in range(13)], fill=color, width=w)


def icon_bars(d, x, y, s, color):
    for k, h in enumerate((0.4, 0.6, 0.8, 1.0)):
        bx = x + k * s * 0.27
        d.rectangle([bx, y + s * (1 - h), bx + s * 0.18, y + s], fill=color)


def icon_thermo(d, x, y, s, color):
    d.rounded_rectangle([x + s * 0.38, y, x + s * 0.62, y + s * 0.7], int(s * 0.12), outline=color, width=2)
    d.ellipse([x + s * 0.25, y + s * 0.6, x + s * 0.75, y + s], fill=color)
    d.line([(x + s * 0.5, y + s * 0.3), (x + s * 0.5, y + s * 0.7)], fill=color, width=3)


def icon_sun(d, x, y, s, color=YELLOW):
    cx, cy, r = x + s * 0.4, y + s * 0.4, s * 0.2
    for k in range(8):
        a = k * math.pi / 4
        d.line([(cx + math.cos(a) * r * 1.4, cy + math.sin(a) * r * 1.4),
                (cx + math.cos(a) * r * 2, cy + math.sin(a) * r * 2)], fill=color, width=2)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=color)


def icon_cloud(d, x, y, s, color=BLUE):
    d.ellipse([x + s * 0.3, y + s * 0.35, x + s * 0.7, y + s * 0.75], fill=color)
    d.ellipse([x + s * 0.55, y + s * 0.45, x + s * 0.95, y + s * 0.85], fill=color)
    d.rounded_rectangle([x + s * 0.2, y + s * 0.6, x + s, y + s * 0.85], int(s * 0.12), fill=color)


def icon_bolt(d, x, y, s, color):
    d.polygon([(x + s * 0.55, y), (x + s * 0.15, y + s * 0.6), (x + s * 0.45, y + s * 0.6),
               (x + s * 0.35, y + s), (x + s * 0.85, y + s * 0.4), (x + s * 0.55, y + s * 0.4)], fill=color)


def icon_layers(d, x, y, s, color):
    for k in range(3):
        yy = y + s * (0.15 + 0.25 * k)
        d.line([(x, yy + s * 0.15), (x + s * 0.5, yy), (x + s, yy + s * 0.15), (x + s * 0.5, yy + s * 0.3),
                (x, yy + s * 0.15)], fill=color, width=2)


def icon_sunset(d, x, y, s, color):
    cx, cy, r = x + s * 0.5, y + s * 0.7, s * 0.3
    d.pieslice([cx - r, cy - r, cx + r, cy + r], 180, 360, fill=color)
    d.line([(x, cy), (x + s, cy)], fill=INK, width=2)
    for a in (200, 240, 270, 300, 340):
        ra = math.radians(a)
        d.line([(cx + math.cos(ra) * r * 1.3, cy + math.sin(ra) * r * 1.3),
                (cx + math.cos(ra) * r * 1.7, cy + math.sin(ra) * r * 1.7)], fill=color, width=2)


def icon_pin(d, x, y, s, color=RED):
    d.polygon([(x + s * 0.1, y + s * 0.65), (x + s * 0.9, y + s * 0.65), (x + s * 0.5, y + s * 1.45)], fill=color)
    d.ellipse([x, y, x + s, y + s], fill=color)
    d.ellipse([x + s * 0.32, y + s * 0.32, x + s * 0.68, y + s * 0.68], fill=WHITE)


def header(d, b, now, page, pages):
    d.rectangle([0, 0, W, HEAD_H], fill=BLUE)
    icon_wave(d, 10, 5, 24, WHITE)
    f = fd("ExtraBold", 19)
    d.text((44, 17), "Surf & Tide Forecast", font=f, fill=WHITE, anchor="lm")
    x = 44 + d.textlength("Surf & Tide Forecast", font=f) + 14
    d.line([(x, 9), (x, HEAD_H - 9)], fill=WHITE, width=2)
    d.text((x + 14, 17), f"Water {b['spots'][0]['water_temp_f']}°F  ·  Updated {now.strftime('%a %-I:%M %p')}",
           font=ft("SemiBold", 14), fill=WHITE, anchor="lm")
    for k in range(pages):  # page dots: which screen this is
        cx = W - 16 - (pages - 1 - k) * 16
        if k == page:
            d.ellipse([cx - 5, 12, cx + 5, 22], fill=WHITE)
        else:
            d.ellipse([cx - 4, 13, cx + 4, 21], outline=WHITE, width=2)


def day_chips(d, days, hot, now, x1=790, w=70, y=42):
    gap = 6
    x = x1 - NDAYS * w - (NDAYS - 1) * gap
    for i, day in enumerate(days):
        chip(d, x, y, x + w, y + 26, dname(day["date"], now), hot=(i == hot))
        x += w + gap


def pills(d, x, y, spot, strip, w=22, h=18, gap=4, size=12):
    for j, wv in enumerate(strip or [None] * 3):
        if not wv:
            continue
        q = quality(spot, wv["dir_deg"])
        px = x + j * (w + gap)
        d.rounded_rectangle([px, y, px + w, y + h], 4, fill=QCOL[q], outline=INK if q == "cross" else QCOL[q])
        d.text((px + w / 2, y + h / 2), str(wv["mph"]), font=fd("Bold", size),
               fill=INK if q == "cross" else WHITE, anchor="mm")


# ---------- overview ----------

def overview(b, now, sunset, out):
    img = Image.new("RGB", (W, H), WHITE)
    d = ImageDraw.Draw(img)
    header(d, b, now, 0, 1 + len(b["spots"]))
    d.text((14, 36), "Overview", font=fd("ExtraBold", 30), fill=INK)
    d.rectangle([14, 73, 108, 76], fill=RED)
    hot = max(range(NDAYS), key=lambda i: sum(s["shown"][i]["hi_ft"] for s in b["spots"]))
    day_chips(d, b["spots"][0]["shown"], hot, now)

    n = len(b["spots"])
    top, bottom, gap = 82, 338, 5
    ch = (bottom - top - gap * (n - 1)) / n
    TX = 404                      # 5-day table starts here
    cw = (786 - TX) / NDAYS
    for r, s in enumerate(b["spots"]):
        y0 = top + r * (ch + gap)
        y1 = y0 + ch
        ym = (y0 + y1) / 2
        card(d, [8, y0, 792, y1])
        today = s["shown"][0]
        d.rounded_rectangle([16, ym - 26, 68, ym + 26], 9, fill=GREEN)
        icon_condition(d, 20, ym - 22, 44, condition(today), WHITE)
        words = s["name"].split(" ")
        cut = max(1, len(words) // 2)
        lines = [" ".join(words[:cut]), " ".join(words[cut:])] if len(words) > 1 else [s["name"]]
        for k, line in enumerate(lines):
            d.text((76, ym - 32 + k * 19), line, font=fd("ExtraBold", 18), fill=INK)
        cond = condition(today)
        tag, tcol = cond.upper(), CONDITION_COL[cond]
        tw = d.textlength(tag, font=fd("ExtraBold", 12)) + 16
        light = tcol in (None, YELLOW)
        d.rounded_rectangle([76, ym + 9, 76 + tw, ym + 27], 5, fill=tcol or WHITE, outline=INK if light else tcol,
                            width=2 if tcol is None else 1)
        d.text((76 + tw / 2, ym + 18), tag, font=fd("ExtraBold", 12), fill=INK if light else WHITE, anchor="mm")
        d.line([(180, y0 + 10), (180, y1 - 10)], fill=INK, width=2)
        icon_wave(d, 188, ym - 26, 24, BLUE)
        with_ft(d, 216, ym - 33, surf(today), 32)
        d.text((216, ym + 8), f"{today['swell_period_s']}s {compass(today['swell_dir_deg'])}", font=fd("Bold", 16), fill=INK)
        strip = today.get("wind_strip") or [None] * 3
        peak = max((w["mph"] for w in strip if w), default=0)
        icon_wind(d, 318, ym - 30, 18, BLUE)
        d.text((342, ym - 33), f"{peak}", font=fd("ExtraBold", 17), fill=INK)
        d.text((342, ym - 14), "mph", font=fd("Bold", 12), fill=INK)
        pills(d, 316, ym + 8, s, strip, w=24, h=20, gap=3, size=13)
        d.line([(TX - 4, y0 + 10), (TX - 4, y1 - 10)], fill=INK, width=2)
        bi = best(s)
        for i, day in enumerate(s["shown"]):
            x0 = TX + i * cw
            cx = x0 + cw / 2
            if i == bi:
                PINK(d, [x0 + 2, y0 + 5, x0 + cw - 2, y1 - 5])
            elif i and i - 1 != bi:
                d.line([(x0, y0 + 14), (x0, y1 - 14)], fill=INK, width=1)
            col = RED if i == bi else INK
            d.text((cx, ym - 30), dname(day["date"], now), font=fd("Bold", 13), fill=col, anchor="ma")
            with_ft(d, cx, ym - 13, surf(day), 17, col, center=True)
            d.text((cx, ym + 10), compass(day["swell_dir_deg"]), font=fd("Bold", 13), fill=col, anchor="ma")

    # tide card
    y0, y1 = 343, 474
    card(d, [8, y0, 792, y1])
    s0 = b["spots"][0]
    icon_tide(d, 18, y0 + 8, 24, BLUE)
    d.text((48, y0 + 6), f"Tide {s0.get('tide_name', 'SF')}", font=fd("ExtraBold", 18), fill=INK)
    t0 = datetime.strptime(s0["shown"][0]["date"], "%Y-%m-%d")
    t1 = t0 + timedelta(days=NDAYS)
    ev = [t for t in s0["tides"] if t0 <= datetime.strptime(t["time"], "%Y-%m-%d %H:%M") <= t1]
    hi_ft, lo_ft = max(t["ft"] for t in ev), min(t["ft"] for t in ev)
    d.text((48, y0 + 28), f"H {hi_ft:.1f} ft · L {lo_ft:.1f} ft", font=ft("SemiBold", 12), fill=INK)
    gx0, gx1, gy0, gy1 = 50, 386, y0 + 50, y1 - 20
    vlo, vhi = math.floor(lo_ft) - 1, math.ceil(hi_ft) + 1
    for v in range(int(vlo) + 1, int(vhi), 2):
        yy = gy1 - (gy1 - gy0) * (v - vlo) / (vhi - vlo)
        d.text((gx0 - 6, yy), f"{v} ft", font=ft("SemiBold", 10), fill=INK, anchor="rm")
    curve = tide_curve(s0["tides"], t0, t1)
    pts = [(gx0 + (gx1 - gx0) * (t - t0).total_seconds() / (t1 - t0).total_seconds(),
            gy1 - (gy1 - gy0) * (h - vlo) / (vhi - vlo)) for t, h in curve]
    d.polygon(pts + [(gx1, gy1), (gx0, gy1)], fill=BLUE)
    for i, day in enumerate(s0["shown"]):
        d.text((gx0 + (gx1 - gx0) * (i + 0.5) / NDAYS, gy1 + 3), dname(day["date"], now)[:3],
               font=fd("Bold", 12), fill=INK, anchor="ma")
    d.line([(TX - 4, y0 + 10), (TX - 4, y1 - 10)], fill=INK, width=2)
    for i, day in enumerate(s0["shown"]):
        x0 = TX + i * cw
        cx = x0 + cw / 2
        if i == hot:
            PINK(d, [x0 + 2, y0 + 5, x0 + cw - 2, y1 - 5])
        elif i and i - 1 != hot:
            d.line([(x0, y0 + 14), (x0, y1 - 14)], fill=INK, width=1)
        d.text((cx, y0 + 10), dname(day["date"], now), font=fd("Bold", 14), fill=RED if i == hot else INK, anchor="ma")
        evs = tides_on(s0, day["date"])
        rows = []
        highs = [t for t in evs if t["type"] == "H"]
        lows = [t for t in evs if t["type"] == "L"]
        if highs:
            rows.append(("H", max(highs, key=lambda t: t["ft"]), INK))
        if lows:
            rows.append(("L", min(lows, key=lambda t: t["ft"]), RED))
        for k, (lbl, t, c) in enumerate(rows):
            d.text((cx, y0 + 38 + k * 40), f"{lbl} {hm(t)}", font=fd("Bold", 16), fill=c, anchor="ma")
            d.text((cx, y0 + 57 + k * 40), f"{t['ft']:.1f} ft", font=ft("SemiBold", 11), fill=c, anchor="ma")
    d.text((786, 479), "openswells.com · Open-Meteo · NOAA", font=ft("Medium", 8), fill=INK, anchor="rd")
    img.save(out)


# ---------- detail ----------

def beach_map(img, box, spot, today):
    """Schematic map: ocean and land split along the beach, swell lines rolling in."""
    x0, y0, x1, y1 = [int(v) for v in box]
    w, h = x1 - x0, y1 - y0
    tile = Image.new("RGB", (w, h), GREEN)
    d = ImageDraw.Draw(tile)
    fa = math.radians(spot["facing"])
    nx, ny = math.sin(fa), -math.cos(fa)          # seaward, in screen coords
    tx, ty = -ny, nx                               # along the shore
    cx, cy = w / 2 - nx * w * 0.12, h / 2 - ny * h * 0.12   # shore point, nudged landward
    big = 3 * max(w, h)
    shore = [(cx + tx * big, cy + ty * big), (cx - tx * big, cy - ty * big)]
    d.polygon(shore + [(cx - tx * big + nx * big, cy - ty * big + ny * big),
                       (cx + tx * big + nx * big, cy + ty * big + ny * big)], fill=BLUE)
    for k in range(1, 8):                          # a few streets on land
        off = 14 + k * 22
        d.line([(cx - nx * off + tx * big, cy - ny * off + ty * big),
                (cx - nx * off - tx * big, cy - ny * off - ty * big)], fill=WHITE, width=2)
    for k in range(-8, 9):
        a = (cx + tx * k * 28 - nx * 14, cy + ty * k * 28 - ny * 14)
        d.line([a, (a[0] - nx * big, a[1] - ny * big)], fill=WHITE, width=2)
    d.line(shore, fill=YELLOW, width=8)            # the sand
    sa = math.radians(today["swell_dir_deg"])      # swell lines, square to the swell
    sx, sy = math.sin(sa), -math.cos(sa)
    px, py = -sy, sx
    for k in range(1, 4):                          # wavy crests, square to the swell
        mx, my = cx + nx * 38 * k, cy + ny * 38 * k
        d.line([(mx + px * t * 5 + sx * 3 * math.sin(t * 0.9), my + py * t * 5 + sy * 3 * math.sin(t * 0.9))
                for t in range(-14, 15)], fill=WHITE, width=3)
    ox = min(max(cx + nx * w * 0.36, 60), w - 60)
    oy = min(max(cy + ny * h * 0.36, 30), h - 30)
    d.multiline_text((ox, oy), "Pacific\nOcean", font=fd("ExtraBold", 18), fill=WHITE, anchor="mm", align="center")
    icon_pin(d, cx - 9, cy - 28, 18)
    lab = spot["name"]
    lw = d.textlength(lab, font=fd("Bold", 13)) + 16
    lx = min(cx + 14, w - lw - 6)
    d.rounded_rectangle([lx, cy - 34, lx + lw, cy - 12], 6, fill=WHITE, outline=INK, width=2)
    d.text((lx + lw / 2, cy - 23), lab, font=fd("Bold", 13), fill=INK, anchor="mm")
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w - 1, h - 1], 12, fill=255)
    img.paste(tile, (x0, y0), mask)
    ImageDraw.Draw(img).rounded_rectangle(box, 12, outline=INK, width=2)


def detail(b, now, sunset, idx, out):
    s = b["spots"][idx]
    img = Image.new("RGB", (W, H), WHITE)
    d = ImageDraw.Draw(img)
    header(d, b, now, idx + 1, 1 + len(b["spots"]))
    today = s["shown"][0]
    bi = best(s)

    # title row: back button, name, day chips
    d.rounded_rectangle([10, 42, 52, 70], 7, outline=INK, width=2, fill=WHITE)
    d.line([(20, 56), (42, 56)], fill=INK, width=3)
    d.line([(20, 56), (28, 48)], fill=INK, width=3)
    d.line([(20, 56), (28, 64)], fill=INK, width=3)
    d.text((62, 37), s["name"], font=fd("ExtraBold", 24), fill=INK)
    d.text((63, 76), f"SF Marin · beach faces {compass(s['facing'])}", font=ft("SemiBold", 12), fill=INK, anchor="ls")
    d.rectangle([63, 79, 100, 81], fill=RED)
    day_chips(d, s["shown"], bi, now, w=62)

    # map + 5-day trend
    beach_map(img, (10, 86, 388, 222), s, today)
    tb = [396, 86, 790, 222]
    card(d, tb, r=12)
    icon_bars(d, 406, 93, 15, BLUE)
    d.text((430, 90), "5-Day Surf Trend", font=fd("ExtraBold", 15), fill=INK)
    cw = (tb[2] - tb[0] - 16) / NDAYS
    for i, day in enumerate(s["shown"]):
        x0 = tb[0] + 8 + i * cw
        cx = x0 + cw / 2
        if i == bi:
            PINK(d, [x0 + 1, 110, x0 + cw - 1, 170])
        elif i and i - 1 != bi:
            d.line([(x0, 116), (x0, 166)], fill=INK, width=1)
        c = RED if i == bi else INK
        d.text((cx, 113), dname(day["date"], now), font=fd("Bold", 12), fill=c, anchor="ma")
        with_ft(d, cx, 128, surf(day), 17, c, center=True)
        d.text((cx, 151), f"{day['swell_period_s']}s {compass(day['swell_dir_deg'])}", font=fd("Bold", 11), fill=c, anchor="ma")
    ser = hourly(s)                                # hourly swell: daylight solid, night lighter
    gx0, gx1, gy0, gy1 = tb[0] + 8, tb[2] - 8, 176, 214
    top = max(h for h in ser if h is not None)
    sun_h = sunset.hour + sunset.minute / 60
    for k, h in enumerate(ser):
        if h is None:
            continue
        xa = gx0 + (gx1 - gx0) * k / len(ser)
        xb = gx0 + (gx1 - gx0) * (k + 1) / len(ser)
        yt = gy1 - (gy1 - gy0) * h / top
        night = (k % 24) < 7 or (k % 24) >= sun_h
        for xx in range(int(xa), int(math.ceil(xb))):
            for yy in range(int(yt), gy1 + 1):
                d.point((xx, yy), fill=mix(BLUE, WHITE, 0.55, xx, yy) if night else BLUE)

    # 4 x 2 cards
    cw = (780 - 3 * 8) / 4
    rows = [(230, 348), (356, 474)]
    boxes = [[10 + c * (cw + 8), y0, 10 + c * (cw + 8) + cw, y1] for (y0, y1) in rows for c in range(4)]

    def title(bx, text, icon, color=BLUE):
        icon(d, bx[0] + 10, bx[1] + 9, 18, color)
        d.text((bx[0] + 34, bx[1] + 8), text, font=fd("ExtraBold", 15), fill=INK)

    bx = boxes[0]; wave_deco(d, bx)
    title(bx, "Surf", icon_wave)
    with_ft(d, bx[0] + 14, bx[1] + 34, surf(today), 34)
    d.text((bx[0] + 14, bx[1] + 80), f"{today['swell_period_s']}s {compass(today['swell_dir_deg'])}",
           font=fd("Bold", 15), fill=INK)

    bx = boxes[1]; wave_deco(d, bx)
    title(bx, "Wind", icon_wind)
    strip = today.get("wind_strip") or [None] * 3
    for j, lbl in enumerate(("7a", "12p", "4p")):
        d.text((bx[0] + 14 + j * 52 + 22, bx[1] + 34), lbl, font=fd("Bold", 12), fill=INK, anchor="ma")
    pills(d, bx[0] + 14, bx[1] + 50, s, strip, w=44, h=28, gap=8, size=17)
    if strip[0]:
        q = quality(s, strip[0]["dir_deg"])
        word = {"off": "Offshore", "cross": "Cross-shore", "on": "Onshore"}[q]
        d.text((bx[0] + 14, bx[1] + 86), f"{word} AM", font=fd("Bold", 13), fill=INK)

    bx = boxes[2]
    card(d, bx)
    title(bx, f"Tide ({'Bolinas' if s['name'] == 'Palo Marin' else 'SF'})", icon_tide)
    for k, t in enumerate(tides_on(s, today["date"])[:4]):
        c = RED if (t["type"] == "L" and t["ft"] <= 0.5) else INK
        yy = bx[1] + 32 + k * 20
        d.text((bx[0] + 16, yy), t["type"], font=fd("Bold", 15), fill=c)
        d.text((bx[0] + 36, yy), hm(t), font=fd("Bold", 15), fill=c)
        d.text((bx[2] - 14, yy), f"{t['ft']:.1f}", font=fd("Bold", 15), fill=c, anchor="ra")

    bx = boxes[3]; wave_deco(d, bx)
    title(bx, "Water Temp", icon_thermo)
    wt = s["water_temp_f"]
    d.text((bx[0] + 14, bx[1] + 30), f"{wt}°F", font=fd("ExtraBold", 38), fill=INK)
    d.text((bx[0] + 14, bx[1] + 80), "4/3 + booties" if wt < 56 else "4/3 wetsuit" if wt < 62 else "3/2 wetsuit",
           font=fd("Bold", 14), fill=INK)

    bx = boxes[4]; wave_deco(d, bx)            # placeholder until the bundle has weather_code
    icon_sun(d, bx[0] + 8, bx[1] + 5, 22)
    icon_cloud(d, bx[0] + 12, bx[1] + 11, 18)
    d.text((bx[0] + 38, bx[1] + 8), "Weather", font=fd("ExtraBold", 15), fill=INK)
    d.multiline_text((bx[0] + 14, bx[1] + 36), "Partly\nCloudy", font=fd("ExtraBold", 22), fill=INK, spacing=2)

    bx = boxes[5]; wave_deco(d, bx)            # offshore wave power ~ 0.49 * Hs(m)^2 * T(s) kW/m
    title(bx, "Swell Power", icon_bolt)
    hs = today["swell_max_ft"] * 0.3048
    kw = 0.49 * hs * hs * today["swell_period_s"]
    lvl = "Low" if kw < 10 else "Moderate" if kw < 30 else "High"
    d.text((bx[0] + 14, bx[1] + 34), lvl, font=fd("ExtraBold", 26 if lvl != "Moderate" else 23), fill=INK)
    d.text((bx[0] + 14, bx[1] + 70), f"{kw:.0f} kW/m offshore", font=fd("Bold", 13), fill=INK)

    bx = boxes[6]; wave_deco(d, bx)
    title(bx, "Sunset", icon_sunset, color=RED)
    st = sunset.strftime("%-I:%M")
    d.text((bx[0] + 14, bx[1] + 32), st, font=fd("ExtraBold", 34), fill=INK)
    tw = d.textlength(st, font=fd("ExtraBold", 34))
    d.text((bx[0] + 18 + tw, bx[1] + 50), "pm", font=fd("Bold", 15), fill=INK)

    bx = boxes[7]; wave_deco(d, bx)            # consistency from swell period
    title(bx, "Consistency", icon_layers)
    p = today["swell_period_s"]
    lvl, col, note = ("High", RED, "groundswell") if p >= 14 else \
        ("Medium", YELLOW, "mid-period") if p >= 11 else ("Low", GREEN, "short-period")
    tw = d.textlength(lvl, font=fd("ExtraBold", 20)) + 24
    d.rounded_rectangle([bx[0] + 14, bx[1] + 34, bx[0] + 14 + tw, bx[1] + 64], 7, fill=col,
                        outline=INK if col == YELLOW else col)
    d.text((bx[0] + 14 + tw / 2, bx[1] + 49), lvl, font=fd("ExtraBold", 20),
           fill=INK if col == YELLOW else WHITE, anchor="mm")
    d.text((bx[0] + 14, bx[1] + 72), f"{p}s {note}", font=fd("Bold", 12), fill=INK)
    img.save(out)


if __name__ == "__main__":
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    b, now, sunset = load(src)
    overview(b, now, sunset, os.path.join(outdir, "overview.png"))
    for i in range(len(b["spots"])):
        detail(b, now, sunset, i, os.path.join(outdir, f"spot_{i + 1}.png"))
