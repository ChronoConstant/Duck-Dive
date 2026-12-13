#!/usr/bin/env python3
"""Preview the display layout as a PNG (mirrors firmware/src/render.cpp): 5-day grid with an hourly swell line running through each spot's row.
Usage: python3 tools/preview.py tools/sample_bundle.json out.png [tropical|mono|sunset|surf_shop|classic]
"""
import json
import math
import sys
from datetime import datetime, timedelta
from PIL import Image, ImageDraw, ImageFont

W, H = 800, 480
NDAYS = 5
LABEL_W = 120
COL_W = (W - LABEL_W) // NDAYS
HEAD_H, DAYS_H, TIDE_H = 40, 28, 88
ROW_H = (H - HEAD_H - DAYS_H - TIDE_H) // 3  # recomputed per bundle: rows stretch to fill
F = "/usr/share/fonts/opentype/inter/Inter-{}.otf"
# Approximate on-panel look of the six e-ink pigments (muted, paper-like).
PAPER = (236, 233, 222)
INK = (34, 34, 38)
RED = (176, 52, 44)
YELLOW = (224, 196, 52)
BLUE = (44, 82, 160)
GREEN = (58, 120, 70)

BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]

def mix(c1, c2, frac, x, y):
    """Ordered-dither two pigments: frac=0 gives c1, frac=1 gives c2."""
    return c2 if (BAYER[y % 4][x % 4] + 0.5) / 16 < frac else c1

THEMES = {
    "classic": dict(head=("solid", BLUE, BLUE), title=PAPER, band=None, band_text=INK,
                    day=BLUE, night=(BLUE, PAPER, 0.5), crest=INK, now=RED),
    "sunset": dict(head=("hgrad", RED, YELLOW), title=INK, band=("solid", YELLOW, YELLOW), band_text=INK,
                   day=("vgrad", BLUE, GREEN), night=(BLUE, RED, 0.35), crest=INK, now=RED),
    "tropical": dict(head=("hgrad", GREEN, BLUE), title=YELLOW, band=("mix", BLUE, PAPER, 0.75), band_text=INK,
                     day=("vgrad", GREEN, BLUE), night=(GREEN, PAPER, 0.45), crest=YELLOW, now=RED),
    "mono": dict(head=("solid", INK, INK), title=PAPER, band=None, band_text=INK,
                 day=INK, night=(INK, PAPER, 0.5), crest=INK, now=INK),
    "surf_shop": dict(head=("stripes", RED, PAPER), title=INK, badge=PAPER, band=("solid", BLUE, BLUE), band_text=YELLOW,
                      day=("vgrad", BLUE, BLUE), night=(BLUE, YELLOW, 0.3), crest=PAPER, now=RED),
}
T = THEMES["tropical"]  # default theme

def paint(d, box, spec):
    x0, y0, x1, y1 = [int(v) for v in box]
    kind = spec[0]
    if kind == "solid":
        d.rectangle([x0, y0, x1, y1], fill=spec[1]); return
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if kind == "hgrad":
                c = mix(spec[1], spec[2], (x - x0) / max(1, x1 - x0), x, y)
            elif kind == "vgrad":
                c = mix(spec[1], spec[2], (y - y0) / max(1, y1 - y0), x, y)
            elif kind == "mix":
                c = mix(spec[1], spec[2], spec[3], x, y)
            else:  # stripes
                c = spec[1] if ((y - y0) // 6) % 2 == 0 else spec[2]
            d.point((x, y), fill=c)

def font(style, size): return ImageFont.truetype(F.format(style), size)

FACING = {"Ocean Beach": 270, "Palo Marin": 200, "Rodeo Beach": 250}
COMPASS = "N NNE NE ENE E ESE SE SSE S SSW SW WSW W WNW NW NNW".split()
def compass(d): return COMPASS[round(d / 22.5) % 16]

def wind_quality(spot, deg):
    diff = abs((deg - (FACING[spot] + 180) + 180) % 360 - 180)
    return "off" if diff <= 45 else "cross" if diff <= 110 else "on"

def arrow(d, cx, cy, deg_from, r=7):
    a = math.radians(deg_from + 180)
    tip = (cx + math.sin(a) * r, cy - math.cos(a) * r)
    d.line([(cx - math.sin(a) * r, cy + math.cos(a) * r), tip], fill=INK, width=2)
    for s in (150, -150):
        b = math.radians(deg_from + 180 + s)
        d.line([tip, (tip[0] + math.sin(b) * 5, tip[1] - math.cos(b) * 5)], fill=INK, width=2)

def main(src, out):
    global ROW_H
    b = json.load(open(src))
    ROW_H = (H - HEAD_H - DAYS_H - TIDE_H) // max(1, len(b["spots"]))
    now = datetime.fromisoformat(b["generated"]).replace(tzinfo=None)
    sunset = datetime.fromisoformat(b["sunset_today"])
    start = 1 if now >= sunset else 0
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)

    paint(d, (0, 0, W, HEAD_H), T["head"])
    if T.get("badge"):  # readable plates over busy headers
        d.rounded_rectangle([6, 5, 206, HEAD_H - 5], 6, fill=T["badge"], outline=INK, width=2)
        d.rounded_rectangle([430, 5, W - 6, HEAD_H - 5], 6, fill=T["badge"], outline=INK, width=2)
    d.text((14, 8), "SURF FORECAST", font=font("Bold", 21), fill=T["title"])
    d.text((W - 14, 11), f"Water {b['spots'][0]['water_temp_f']}°F   ·   updated {now.strftime('%a %-I:%M %p')}",
           font=font("Medium", 16), fill=T["title"], anchor="ra")

    if T["band"]:
        paint(d, (0, HEAD_H, W, HEAD_H + DAYS_H), T["band"])
    days0 = b["spots"][0]["days"]
    for i in range(NDAYS):
        dt = datetime.strptime(days0[start + i]["date"], "%Y-%m-%d").date()
        lbl = "Today" if dt == now.date() else dt.strftime("%a %-d")
        d.text((LABEL_W + i * COL_W + COL_W / 2, HEAD_H + 6), lbl, font=font("Bold", 16), fill=T["band_text"], anchor="ma")
    d.line([(0, HEAD_H + DAYS_H), (W, HEAD_H + DAYS_H)], fill=INK, width=2)

    # Scale each day's hourly offshore curve so its peak matches OpenSwells' surf height.
    for sp in b["spots"]:
        osd = sp.get("openswells", {})
        for di, day in enumerate(sp["days"]):
            if day["date"] in osd and day["wave_max_ft"] > 0.1:
                f = osd[day["date"]][2] / day["wave_max_ft"]
                for k in range(di * 24, min(di * 24 + 24, len(sp["hourly_wave_ft"]))):
                    if sp["hourly_wave_ft"][k] is not None:
                        sp["hourly_wave_ft"][k] = sp["hourly_wave_ft"][k] * f
    # One y-scale for every row so spots compare at a glance.
    hours = slice(start * 24, (start + NDAYS) * 24)
    allh = [h for s in b["spots"] for h in s["hourly_wave_ft"][hours] if h is not None]
    top_ft = max(4, math.ceil(max(allh) / 2) * 2)

    for r, s in enumerate(b["spots"]):
        y0 = HEAD_H + DAYS_H + r * ROW_H
        for k, part in enumerate(s["name"].upper().split(" ", 1)):
            d.text((12, y0 + 8 + k * 20), part, font=font("Bold", 17), fill=INK)

        d.text((12, y0 + ROW_H - 17), "wind 7a·12p·4p", font=font("SemiBold", 11), fill=INK)
        gy0, gy1 = y0 + 36, y0 + ROW_H - 26          # graph band
        gx0, gx1 = LABEL_W, LABEL_W + NDAYS * COL_W
        # scale ticks in the label column
        step = 2 if top_ft <= 6 else 4
        for ft in range(step, top_ft + 1, step):
            yy = gy1 - (gy1 - gy0) * ft / top_ft
            d.text((LABEL_W - 6, yy), f"{ft}ft", font=font("Medium", 11), fill=INK, anchor="rm")
            for xx in range(gx0, gx1, 5):
                d.point((xx, yy), fill=INK)
        # swell height as a solid area; night hours drawn as a lighter (dithered) area
        series = s["hourly_wave_ft"][hours]
        n = len(series)
        sun_h = sunset.hour + sunset.minute / 60
        for k, h in enumerate(series):
            if h is None:
                continue
            xa = gx0 + (gx1 - gx0) * k / n
            xb = gx0 + (gx1 - gx0) * (k + 1) / n
            ytop = gy1 - (gy1 - gy0) * min(h, top_ft) / top_ft
            hod = k % 24
            night = hod < 6 or hod >= sun_h
            for xx in range(int(xa), int(xb)):
                for yy in range(int(ytop), gy1):
                    if night:
                        n1, n2, nf = T["night"]
                        c = mix(n1, n2, nf, xx, yy)
                    elif isinstance(T["day"], tuple):
                        c = mix(T["day"][1], T["day"][2], (yy - ytop) / max(1, gy1 - ytop), xx, yy)
                    else:
                        c = T["day"]
                    d.point((xx, yy), fill=c)
            d.line([(xa, ytop), (xb, ytop)], fill=T["crest"], width=2)
        if start == 0:  # "now" marker
            nx = gx0 + COL_W * (now.hour + now.minute / 60) / 24
            d.line([(nx, gy0 - 2), (nx, gy1)], fill=T["now"], width=2)
        d.line([(gx0, gy1), (gx1, gy1)], fill=INK, width=1)
        if start == 0:  # "now" marker
            nx = gx0 + COL_W * (now.hour + now.minute / 60) / 24
            d.line([(nx, gy0 - 2), (nx, gy1)], fill=T["now"], width=2)

        for i in range(NDAYS):
            day = s["days"][start + i]
            x = LABEL_W + i * COL_W + 8
            osd = s.get("openswells", {}).get(day["date"])
            if osd:
                lo, hi = osd[0], osd[1]
            else:  # OpenSwells unavailable: offshore model
                lo, hi = max(0, math.floor(day["wave_max_ft"] * 0.8)), max(1, math.ceil(day["wave_max_ft"]))
            fb = font("Bold", 24)
            label = f"<{hi}" if lo == 0 else f"{lo}-{hi}"
            d.text((x, y0 + 4), label, font=fb, fill=INK)
            tx = x + d.textlength(label, font=fb) + 2
            d.text((tx, y0 + 13), "ft", font=font("Medium", 12), fill=INK)
            per = f"{day['swell_period_s']}s"
            fm = font("SemiBold", 13)
            px = x + 70
            if day["swell_period_s"] >= 14:
                pw = d.textlength(per, font=fm)
                d.rectangle([px - 2, y0 + 3, px + pw + 2, y0 + 19], fill=YELLOW)
                d.text((px, y0 + 4), per, font=fm, fill=INK)
            else:
                d.text((px, y0 + 4), per, font=fm, fill=INK)
            d.text((px, y0 + 19), compass(day["swell_dir_deg"]), font=fm, fill=INK)
            # wind strip: morning / midday / afternoon, colored by off / cross / on
            strip = day.get("wind_strip") or [None, None, None]
            sy0, sy1 = y0 + ROW_H - 20, y0 + ROW_H - 2
            seg = (COL_W - 14) / 3
            for j, wv in enumerate(strip):
                sx0 = x + j * seg
                sx1 = sx0 + seg - 3
                if not wv:
                    continue
                q = wind_quality(s["name"], wv["dir_deg"])
                bg = {"off": GREEN, "cross": YELLOW, "on": RED}[q]
                fg = INK if q == "cross" else PAPER
                d.rounded_rectangle([sx0, sy0, sx1, sy1], 3, fill=bg)
                d.text(((sx0 + sx1) / 2, sy0 + 2), str(wv["mph"]), font=font("Bold", 13), fill=fg, anchor="ma")
        d.line([(0, y0 + ROW_H), (W, y0 + ROW_H)], fill=INK, width=1)
    for i in range(NDAYS):
        x = LABEL_W + i * COL_W
        d.line([(x, HEAD_H + DAYS_H), (x, H)], fill=INK, width=1)

    # Tides
    ty = H - TIDE_H
    d.text((12, ty + 4), "TIDES SF", font=font("Bold", 14), fill=INK)
    d.text((12, ty + 56), "openswells.com", font=font("Medium", 9), fill=INK)
    d.text((12, ty + 68), "Open-Meteo, NOAA", font=font("Medium", 9), fill=INK)
    tides = b["spots"][0]["tides"]
    ft = font("Medium", 12)
    for i in range(NDAYS):
        date = days0[start + i]["date"]
        x = LABEL_W + i * COL_W + 8
        todays = [t for t in tides if t["time"].startswith(date)]
        for k, t in enumerate(todays[:4]):
            tt = datetime.strptime(t["time"], "%Y-%m-%d %H:%M")
            tm = tt.strftime("%-I:%M") + ("a" if tt.hour < 12 else "p")
            low = t["type"] == "L" and t["ft"] <= 0.5
            f_use = font("Bold", 12) if low else ft
            c = RED if low else INK
            yy = ty + 3 + k * 16
            d.text((x, yy), f"{t['type']}  {tm}", font=f_use, fill=c)
            d.text((x + COL_W - 18, yy), f"{t['ft']:.1f}", font=f_use, fill=c, anchor="ra")
    img.save(out)

if __name__ == "__main__":
    if len(sys.argv) > 3:
        T = THEMES[sys.argv[3]]
    main(*sys.argv[1:3])
