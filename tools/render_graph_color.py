#!/usr/bin/env python3
"""Layout v3 (color, reTerminal E1002 six-color panel): 5-day grid with an hourly swell line running through each spot's row.
Usage: python3 render_graph.py bundle.json out.png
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
HEAD_H, DAYS_H, ROW_H = 40, 28, 108
F = "/usr/share/fonts/opentype/inter/Inter-{}.otf"
# Approximate on-panel look of the six e-ink pigments (muted, paper-like).
PAPER = (236, 233, 222)
INK = (34, 34, 38)
RED = (176, 52, 44)
YELLOW = (224, 196, 52)
BLUE = (44, 82, 160)
GREEN = (58, 120, 70)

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
    b = json.load(open(src))
    now = datetime.fromisoformat(b["generated"]).replace(tzinfo=None)
    sunset = datetime.fromisoformat(b["sunset_today"])
    start = 1 if now >= sunset else 0
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)

    d.rectangle([0, 0, W, HEAD_H], fill=BLUE)
    d.text((14, 8), "SURF FORECAST", font=font("Bold", 21), fill=PAPER)
    d.text((W - 14, 11), f"Water {b['spots'][0]['water_temp_f']}°F   ·   updated {now.strftime('%a %-I:%M %p')}",
           font=font("Medium", 16), fill=PAPER, anchor="ra")

    days0 = b["spots"][0]["days"]
    for i in range(NDAYS):
        dt = datetime.strptime(days0[start + i]["date"], "%Y-%m-%d").date()
        lbl = "Today" if dt == now.date() else dt.strftime("%a %-d")
        d.text((LABEL_W + i * COL_W + COL_W / 2, HEAD_H + 6), lbl, font=font("Bold", 16), fill=INK, anchor="ma")
    d.line([(0, HEAD_H + DAYS_H), (W, HEAD_H + DAYS_H)], fill=INK, width=2)

    # One y-scale for every row so spots compare at a glance.
    hours = slice(start * 24, (start + NDAYS) * 24)
    allh = [h for s in b["spots"] for h in s["hourly_wave_ft"][hours] if h is not None]
    top_ft = max(4, math.ceil(max(allh) / 2) * 2)

    for r, s in enumerate(b["spots"]):
        y0 = HEAD_H + DAYS_H + r * ROW_H
        for k, part in enumerate(s["name"].upper().split(" ", 1)):
            d.text((12, y0 + 8 + k * 20), part, font=font("Bold", 17), fill=INK)

        gy0, gy1 = y0 + 36, y0 + 84          # graph band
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
                    if not night or (xx + yy) % 2 == 0:
                        d.point((xx, yy), fill=BLUE)
            d.line([(xa, ytop), (xb, ytop)], fill=INK if not night else BLUE, width=2)
        if start == 0:  # "now" marker
            nx = gx0 + COL_W * (now.hour + now.minute / 60) / 24
            d.line([(nx, gy0 - 2), (nx, gy1)], fill=RED, width=2)
        d.line([(gx0, gy1), (gx1, gy1)], fill=INK, width=1)
        if start == 0:  # "now" marker
            nx = gx0 + COL_W * (now.hour + now.minute / 60) / 24
            d.line([(nx, gy0 - 2), (nx, gy1)], fill=RED, width=2)

        for i in range(NDAYS):
            day = s["days"][start + i]
            x = LABEL_W + i * COL_W + 8
            lo, hi = max(1, math.floor(day["wave_max_ft"] * 0.8)), max(2, math.ceil(day["wave_max_ft"]))
            fb = font("Bold", 24)
            d.text((x, y0 + 4), f"{lo}-{hi}", font=fb, fill=INK)
            tx = x + d.textlength(f"{lo}-{hi}", font=fb) + 2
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
            wa = day["wind_am"]
            if wa:
                wy = y0 + 88
                arrow(d, x + 6, wy + 8, wa["dir_deg"])
                d.text((x + 17, wy), f"{wa['mph']}", font=fm, fill=INK)
                q = wind_quality(s["name"], wa["dir_deg"])
                qx = x + 19 + d.textlength(f"{wa['mph']}", font=fm) + 4
                fs = font("Bold", 11)
                tw = d.textlength(q, font=fs) + 8
                bg = {"off": GREEN, "cross": YELLOW, "on": RED}[q]
                fg = INK if q == "cross" else PAPER
                d.rounded_rectangle([qx, wy + 1, qx + tw, wy + 16], 3, fill=bg)
                d.text((qx + 4, wy + 2), q, font=fs, fill=fg)
        d.line([(0, y0 + ROW_H), (W, y0 + ROW_H)], fill=INK, width=1)
    for i in range(NDAYS):
        x = LABEL_W + i * COL_W
        d.line([(x, HEAD_H + DAYS_H), (x, H)], fill=INK, width=1)

    # Tides
    ty = HEAD_H + DAYS_H + 3 * ROW_H
    d.text((12, ty + 4), "TIDES SF", font=font("Bold", 14), fill=INK)
    d.text((12, ty + 70), "data: openswells.com", font=font("Medium", 9), fill=INK)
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
    main(*sys.argv[1:3])
