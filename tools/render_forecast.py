#!/usr/bin/env python3
"""Render the 5-day per-spot forecast layout (800x480, 1-bit) from a fetch_surf.py bundle.
Usage: python3 render_forecast.py sample_bundle.json mockup_v2.png
"""
import json
import math
import sys
from datetime import datetime, date, timedelta
from PIL import Image, ImageDraw, ImageFont

W, H = 800, 480
NDAYS = 5
LABEL_W = 120
COL_W = (W - LABEL_W) // NDAYS          # 136
HEAD_H, DAYS_H, ROW_H = 40, 30, 106
F = "/usr/share/fonts/opentype/inter/Inter-{}.otf"
def font(style, size): return ImageFont.truetype(F.format(style), size)

FACING = {"Ocean Beach": 270, "Palo Marin": 200, "Rodeo Beach": 250}
COMPASS = "N NNE NE ENE E ESE SE SSE S SSW SW WSW W WNW NW NNW".split()
def compass(d): return COMPASS[round(d / 22.5) % 16]

def wind_quality(spot, from_deg):
    diff = abs((from_deg - (FACING[spot] + 180) + 180) % 360 - 180)
    return "off" if diff <= 45 else "cross" if diff <= 110 else "on"

def arrow(d, cx, cy, deg_from, r=8, w=2):
    a = math.radians(deg_from + 180)
    tip = (cx + math.sin(a) * r, cy - math.cos(a) * r)
    tail = (cx - math.sin(a) * r, cy + math.cos(a) * r)
    d.line([tail, tip], fill=0, width=w)
    for s in (150, -150):
        b = math.radians(deg_from + 180 + s)
        d.line([tip, (tip[0] + math.sin(b) * 6, tip[1] - math.cos(b) * 6)], fill=0, width=w)

def height_range(ft):
    # Placeholder until per-spot multipliers exist.
    return max(1, math.floor(ft * 0.8)), max(2, math.ceil(ft))

def main(bundle_path, out_path):
    b = json.load(open(bundle_path))
    now = datetime.fromisoformat(b["generated"]).replace(tzinfo=None)
    # Keep today's column until sunset, then roll to tomorrow.
    sunset = datetime.fromisoformat(b["sunset_today"])
    start = now.date() + timedelta(days=1 if now >= sunset else 0)
    dates = [start + timedelta(days=i) for i in range(NDAYS)]
    img = Image.new("1", (W, H), 1)
    d = ImageDraw.Draw(img)

    # Header
    d.rectangle([0, 0, W, HEAD_H], fill=0)
    d.text((14, 8), "SURF FORECAST", font=font("Bold", 21), fill=1)
    d.text((W - 14, 11), f"Water {b['spots'][0]['water_temp_f']}°F   ·   updated {now.strftime('%a %-I:%M %p')}",
           font=font("Medium", 16), fill=1, anchor="ra")

    # Day header
    y = HEAD_H
    for i, dt in enumerate(dates):
        x = LABEL_W + i * COL_W
        lbl = "Today" if dt == now.date() else dt.strftime("%a %-d")
        d.text((x + COL_W / 2, y + 7), lbl, font=font("Bold", 16), fill=0, anchor="ma")
    d.line([(0, y + DAYS_H), (W, y + DAYS_H)], fill=0, width=2)

    # Spot rows
    for r, s in enumerate(b["spots"]):
        y0 = HEAD_H + DAYS_H + r * ROW_H
        name = s["name"].upper().split(" ", 1)
        for k, part in enumerate(name):
            d.text((12, y0 + 30 + k * 20), part, font=font("Bold", 17), fill=0)
        by_date = {x["date"]: x for x in s["days"]}
        for i, dt in enumerate(dates):
            day = by_date.get(dt.isoformat())
            x = LABEL_W + i * COL_W + 12
            if not day:
                continue
            lo, hi = height_range(day["wave_max_ft"])
            f_big = font("Bold", 36)
            d.text((x, y0 + 6), f"{lo}-{hi}", font=f_big, fill=0)
            d.text((x + d.textlength(f"{lo}-{hi}", font=f_big) + 3, y0 + 22), "ft", font=font("Medium", 15), fill=0)
            # swell line: period + direction; long period (>=14s) gets inverted
            sy = y0 + 52
            per = f"{day['swell_period_s']}s"
            f_m = font("SemiBold", 15)
            if day["swell_period_s"] >= 14:
                pw = d.textlength(per, font=f_m)
                d.rectangle([x - 2, sy - 1, x + pw + 2, sy + 18], fill=0)
                d.text((x, sy), per, font=f_m, fill=1)
            else:
                d.text((x, sy), per, font=f_m, fill=0)
            px = x + d.textlength(per, font=f_m) + 14
            arrow(d, px, sy + 9, day["swell_dir_deg"])
            d.text((px + 12, sy), compass(day["swell_dir_deg"]), font=f_m, fill=0)
            # dawn wind
            wa = day["wind_am"]
            if wa:
                wy = y0 + 76
                q = wind_quality(s["name"], wa["dir_deg"])
                arrow(d, x + 7, wy + 9, wa["dir_deg"])
                txt = f"{wa['mph']}"
                d.text((x + 20, wy), txt, font=f_m, fill=0)
                qx = x + 20 + d.textlength(txt, font=f_m) + 6
                f_s = font("Bold", 12)
                tw = d.textlength(q, font=f_s) + 10
                if q == "off":
                    d.rounded_rectangle([qx, wy + 1, qx + tw, wy + 18], 4, fill=0)
                    d.text((qx + 5, wy + 3), q, font=f_s, fill=1)
                else:
                    d.rounded_rectangle([qx, wy + 1, qx + tw, wy + 18], 4, outline=0, width=1)
                    d.text((qx + 5, wy + 3), q, font=f_s, fill=0)
        d.line([(0, y0 + ROW_H), (W, y0 + ROW_H)], fill=0, width=1)
    for i in range(NDAYS):
        x = LABEL_W + i * COL_W
        d.line([(x, HEAD_H + DAYS_H), (x, H)], fill=0, width=1)

    # Tide row (San Francisco station)
    ty = HEAD_H + DAYS_H + 3 * ROW_H
    d.text((12, ty + 8), "TIDES", font=font("Bold", 17), fill=0)
    d.text((12, ty + 30), "SF", font=font("Medium", 13), fill=0)
    tides = b["spots"][0]["tides"]
    f_t = font("Medium", 13)
    for i, dt in enumerate(dates):
        x = LABEL_W + i * COL_W + 10
        todays = [t for t in tides if t["time"].startswith(dt.isoformat())]
        for k, t in enumerate(todays[:4]):
            tt = datetime.strptime(t["time"], "%Y-%m-%d %H:%M")
            tm = tt.strftime("%-I:%M") + ("a" if tt.hour < 12 else "p")
            yy = ty + 5 + k * 17
            f_use = font("Bold", 13) if t["type"] == "L" and t["ft"] <= 0.5 else f_t
            d.text((x, yy), f"{t['type']}  {tm}", font=f_use, fill=0)
            d.text((x + COL_W - 22, yy), f"{t['ft']:.1f}", font=f_use, fill=0, anchor="ra")

    # Legend line in the label column of the day header
    d.text((12, HEAD_H + 9), "dawn wind", font=font("Medium", 12), fill=0)
    img.save(out_path)

if __name__ == "__main__":
    main(*sys.argv[1:3])
