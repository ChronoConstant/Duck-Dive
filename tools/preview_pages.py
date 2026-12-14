#!/usr/bin/env python3
"""Preview of the v4 layout (overview page + one detail page per spot), adapted
from the dashboard concept for the 800x480 six-colour panel.

Usage: python3 tools/preview_pages.py tools/sample_bundle.json OUTDIR
Writes OUTDIR/overview.png and OUTDIR/spot_<n>.png.
"""
import json
import math
import os
import sys
from datetime import datetime, timedelta

from PIL import Image, ImageDraw

import preview as P
from preview import BLUE, GREEN, INK, PAPER, RED, YELLOW, W, H, font, compass, mix, paint

HEAD_H = 38
NDAYS = 5
QCOL = {"off": GREEN, "cross": YELLOW, "on": RED}


# ---------- data helpers ----------

def load(src):
    b = json.load(open(src))
    now = datetime.fromisoformat(b["generated"]).replace(tzinfo=None)
    sunset = datetime.fromisoformat(b["sunset_today"])
    start = 1 if now >= sunset else 0
    for s in b["spots"]:
        s["facing"] = P.FACING[s["name"]]
        s["shown"] = s["days"][start:start + NDAYS]
        for day in s["shown"]:
            osd = s.get("openswells", {}).get(day["date"])
            if osd:
                day["lo"], day["hi"], day["hi_ft"] = osd[0], osd[1], osd[2]
            else:
                day["lo"] = max(0, math.floor(day["wave_max_ft"] * 0.8))
                day["hi"] = max(1, math.ceil(day["wave_max_ft"]))
                day["hi_ft"] = day["wave_max_ft"]
    return b, now, sunset, start


def surf_label(day):
    return f"<{day['hi']}" if day["lo"] == 0 else f"{day['lo']}-{day['hi']}"


def day_name(date, now, short=True):
    dt = datetime.strptime(date, "%Y-%m-%d").date()
    if dt == now.date():
        return "Today"
    if dt == now.date() + timedelta(days=1) and not short:
        return "Tomorrow"
    return dt.strftime("%a %-d")


def best_day(spot):
    """Index of the day with the biggest surf among the shown days."""
    return max(range(len(spot["shown"])), key=lambda i: spot["shown"][i]["hi_ft"])


def quality(spot, deg):
    diff = abs((deg - (spot["facing"] + 180) + 180) % 360 - 180)
    return "off" if diff <= 45 else "cross" if diff <= 110 else "on"


def tide_events(spot, date):
    return [t for t in spot["tides"] if t["time"].startswith(date)]


def tide_curve(tides, t0, t1, step_min=20):
    """Cosine-interpolated tide height between NOAA highs and lows."""
    ev = [(datetime.strptime(t["time"], "%Y-%m-%d %H:%M"), t["ft"]) for t in tides]
    out = []
    t = t0
    while t <= t1:
        for (ta, ha), (tb, hb) in zip(ev, ev[1:]):
            if ta <= t <= tb:
                f = (t - ta) / (tb - ta)
                out.append((t, ha + (hb - ha) * (1 - math.cos(math.pi * f)) / 2))
                break
        t += timedelta(minutes=step_min)
    return out


# ---------- drawing helpers ----------

def header(d, b, now, title=None, page=None):
    paint(d, (0, 0, W, HEAD_H), ("hgrad", GREEN, BLUE))
    d.text((14, 7), title or "SURF & TIDE", font=font("Bold", 21), fill=YELLOW)
    right = f"Water {b['spots'][0]['water_temp_f']}°F  ·  updated {now.strftime('%a %-I:%M %p')}"
    if page:
        right += f"  ·  {page}"
    d.text((W - 14, 11), right, font=font("Medium", 15), fill=PAPER, anchor="ra")


def pill(d, x0, y0, x1, y1, q, text, size=14):
    d.rounded_rectangle([x0, y0, x1, y1], 5, fill=QCOL[q])
    d.text(((x0 + x1) / 2, (y0 + y1) / 2), text, font=font("Bold", size),
           fill=INK if q == "cross" else PAPER, anchor="mm")


def ft_text(d, x, y, label, big, small, color=INK, anchor_center=False):
    fb, fs = font("Bold", big), font("SemiBold", small)
    wl = d.textlength(label, font=fb)
    wt = wl + 3 + d.textlength("ft", font=fs)
    if anchor_center:
        x -= wt / 2
    d.text((x, y), label, font=fb, fill=color)
    d.text((x + wl + 3, y + big - small - big * 0.02), "ft", font=fs, fill=color)
    return wt


def dither_box(d, box, c1, c2, frac):
    x0, y0, x1, y1 = [int(v) for v in box]
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            d.point((x, y), fill=mix(c1, c2, frac, x, y))


def arrow(d, cx, cy, deg_from, r, color=INK, width=3):
    """Arrow pointing the way the swell/wind travels (from deg_from)."""
    a = math.radians(deg_from + 180)
    tip = (cx + math.sin(a) * r, cy - math.cos(a) * r)
    tail = (cx - math.sin(a) * r, cy + math.cos(a) * r)
    d.line([tail, tip], fill=color, width=width)
    for s in (150, -150):
        bb = math.radians(deg_from + 180 + s)
        d.line([tip, (tip[0] + math.sin(bb) * r * 0.45, tip[1] - math.cos(bb) * r * 0.45)], fill=color, width=width)


# ---------- overview page ----------

def overview(b, now, sunset, out):
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)
    header(d, b, now, page="1/" + str(1 + len(b["spots"])))

    TIDE_H = 104
    n = len(b["spots"])
    row_h = (H - HEAD_H - TIDE_H) // n
    LEFT_W = 330              # today block
    col_w = (W - LEFT_W - 8) / (NDAYS - 1)

    for r, s in enumerate(b["spots"]):
        y0 = HEAD_H + r * row_h
        if r:
            d.line([(10, y0), (W - 10, y0)], fill=INK, width=1)
        today = s["shown"][0]
        bi = best_day(s)
        # name + today's surf
        d.text((14, y0 + 8), s["name"], font=font("Bold", 19), fill=INK)
        ft_text(d, 14, y0 + 34, surf_label(today), 40, 16)
        per = f"{today['swell_period_s']}s {compass(today['swell_dir_deg'])}"
        d.text((14, y0 + row_h - 24), day_name(today["date"], now) + "  ·  " + per,
               font=font("SemiBold", 14), fill=INK)
        if bi == 0:
            d.rounded_rectangle([150, y0 + 8, 196, y0 + 28], 5, fill=RED)
            d.text((173, y0 + 18), "BEST", font=font("Bold", 11), fill=PAPER, anchor="mm")
        # today's wind: 7a / 12p / 4p pills
        wx = 196
        for j, (lbl, wv) in enumerate(zip(("7a", "12p", "4p"), today.get("wind_strip") or [None] * 3)):
            cx = wx + j * 44
            d.text((cx + 19, y0 + 38), lbl, font=font("SemiBold", 12), fill=INK, anchor="ma")
            if wv:
                pill(d, cx, y0 + 54, cx + 38, y0 + 76, quality(s, wv["dir_deg"]), str(wv["mph"]), 15)
        d.text((wx + 64, y0 + 86), "wind mph", font=font("Medium", 11), fill=INK, anchor="ma")

        # next four days
        for i in range(1, NDAYS):
            day = s["shown"][i]
            x0 = LEFT_W + (i - 1) * col_w
            cx = x0 + col_w / 2
            if i == bi:
                d.rounded_rectangle([x0 + 3, y0 + 5, x0 + col_w - 3, y0 + row_h - 5], 8, fill=YELLOW)
            d.text((cx if i != bi else x0 + 12, y0 + 9), day_name(day["date"], now), font=font("Bold", 14), fill=INK,
                   anchor="ma" if i != bi else "la")
            ft_text(d, cx, y0 + 30, surf_label(day), 24, 12, anchor_center=True)
            pl = f"{day['swell_period_s']}s"
            fpl = font("Bold" if day["swell_period_s"] >= 14 else "SemiBold", 14)
            d.text((cx, y0 + 62), f"{pl} {compass(day['swell_dir_deg'])}", font=fpl, fill=INK, anchor="ma")
            # tiny wind strip
            strip = day.get("wind_strip") or [None] * 3
            sw = 14
            sx = cx - (3 * sw + 4) / 2
            for j, wv in enumerate(strip):
                if wv:
                    q = quality(s, wv["dir_deg"])
                    d.rectangle([sx + j * (sw + 2), y0 + row_h - 20, sx + j * (sw + 2) + sw, y0 + row_h - 12], fill=QCOL[q])
            if i == bi:
                d.rounded_rectangle([x0 + col_w - 46, y0 + 9, x0 + col_w - 8, y0 + 25], 4, fill=RED)
                d.text((x0 + col_w - 27, y0 + 17), "BEST", font=font("Bold", 10), fill=PAPER, anchor="mm")

    # tides
    ty = H - TIDE_H
    d.line([(0, ty), (W, ty)], fill=INK, width=2)
    s0 = b["spots"][0]
    d.text((14, ty + 6), "Tide · SF", font=font("Bold", 16), fill=INK)
    gx0, gx1, gy0, gy1 = 14, 330, ty + 30, H - 22
    t0 = datetime.strptime(s0["shown"][0]["date"], "%Y-%m-%d")
    t1 = t0 + timedelta(days=NDAYS)
    curve = tide_curve(s0["tides"], t0, t1)
    lo, hi = -1.0, 7.0
    pts = [(gx0 + (gx1 - gx0) * ((t - t0).total_seconds() / (t1 - t0).total_seconds()),
            gy1 - (gy1 - gy0) * (h - lo) / (hi - lo)) for t, h in curve]
    for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
        for xx in range(int(xa), int(xb) + 1):
            yy = ya + (yb - ya) * ((xx - xa) / max(1, xb - xa))
            for y in range(int(yy), gy1):
                d.point((xx, y), fill=mix(BLUE, PAPER, 0.75, xx, y))
    d.line(pts, fill=BLUE, width=2)
    y_zero = gy1 - (gy1 - gy0) * (0 - lo) / (hi - lo)
    for xx in range(gx0, gx1, 4):
        d.point((xx, y_zero), fill=INK)
    for i in range(NDAYS):
        x = gx0 + (gx1 - gx0) * i / NDAYS
        d.line([(x, gy0), (x, gy1)], fill=INK, width=1)
        d.text((x + (gx1 - gx0) / NDAYS / 2, gy1 + 3), day_name(s0["shown"][i]["date"], now)[:3],
               font=font("SemiBold", 11), fill=INK, anchor="ma")
    # H/L table
    col = (W - LEFT_W - 8) / NDAYS
    for i in range(NDAYS):
        date = s0["shown"][i]["date"]
        x = LEFT_W + 4 + i * col
        d.text((x + 4, ty + 6), day_name(date, now), font=font("Bold", 13), fill=INK)
        for k, t in enumerate(tide_events(s0, date)[:4]):
            tt = datetime.strptime(t["time"], "%Y-%m-%d %H:%M")
            tm = tt.strftime("%-I:%M") + ("a" if tt.hour < 12 else "p")
            low = t["type"] == "L" and t["ft"] <= 0.5
            f = font("Bold" if low else "Medium", 12)
            c = RED if low else INK
            yy = ty + 26 + k * 17
            d.text((x + 4, yy), f"{t['type']} {tm}", font=f, fill=c)
            d.text((x + col - 6, yy), f"{t['ft']:.1f}", font=f, fill=c, anchor="ra")
    d.text((W - 10, H - 4), "data: openswells.com · Open-Meteo · NOAA", font=font("Medium", 9), fill=INK, anchor="rd")
    img.save(out)


# ---------- detail page ----------

def detail(b, now, sunset, idx, out):
    s = b["spots"][idx]
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)
    header(d, b, now, title=s["name"].upper(), page=f"{idx + 2}/{1 + len(b['spots'])}")

    # 5-day hourly swell graph with daily surf labels
    gx0, gx1 = 52, W - 14
    gy0, gy1 = HEAD_H + 50, HEAD_H + 186
    col = (gx1 - gx0) / NDAYS
    bi = best_day(s)
    start = b["spots"][idx]["days"].index(s["shown"][0])
    series = list(s["hourly_wave_ft"][start * 24:(start + NDAYS) * 24])
    for di, day in enumerate(s["shown"]):      # scale each day's curve to OpenSwells
        if day["wave_max_ft"] > 0.1:
            f = day["hi_ft"] / day["wave_max_ft"]
            for k in range(di * 24, di * 24 + 24):
                if k < len(series) and series[k] is not None:
                    series[k] *= f
    top = max(4, math.ceil(max(h for h in series if h is not None) / 2) * 2)
    for i, day in enumerate(s["shown"]):
        x0 = gx0 + i * col
        if i == bi:
            d.rounded_rectangle([x0 + 2, HEAD_H + 4, x0 + col - 2, HEAD_H + 46], 6, fill=YELLOW)
        d.text((x0 + 8, HEAD_H + 6), day_name(day["date"], now), font=font("Bold", 14), fill=INK)
        ft_text(d, x0 + 8, HEAD_H + 22, surf_label(day), 20, 11)
        pl = f"{day['swell_period_s']}s {compass(day['swell_dir_deg'])}"
        d.text((x0 + col - 8, HEAD_H + 28), pl, font=font("SemiBold", 13), fill=INK, anchor="ra")
    step = 2 if top <= 8 else 4
    for ftv in range(step, top + 1, step):
        yy = gy1 - (gy1 - gy0) * ftv / top
        d.text((gx0 - 6, yy), f"{ftv}ft", font=font("Medium", 11), fill=INK, anchor="rm")
        for xx in range(int(gx0), int(gx1), 5):
            d.point((xx, yy), fill=INK)
    sun_h = sunset.hour + sunset.minute / 60
    nser = len(series)
    for k, h in enumerate(series):
        if h is None:
            continue
        xa = gx0 + (gx1 - gx0) * k / nser
        xb = gx0 + (gx1 - gx0) * (k + 1) / nser
        yt = gy1 - (gy1 - gy0) * min(h, top) / top
        night = (k % 24) < 7 or (k % 24) >= sun_h
        for xx in range(int(xa), int(xb)):
            for yy in range(int(yt), gy1):
                c = mix(GREEN, PAPER, 0.6, xx, yy) if night else mix(GREEN, BLUE, (yy - yt) / max(1, gy1 - yt), xx, yy)
                d.point((xx, yy), fill=c)
        d.line([(xa, yt), (xb, yt)], fill=INK, width=2)
    for i in range(NDAYS + 1):
        x = gx0 + i * col
        d.line([(x, HEAD_H + 4), (x, gy1)], fill=INK, width=1)
    d.line([(gx0, gy1), (gx1, gy1)], fill=INK, width=2)
    # wind strips under the graph
    for i, day in enumerate(s["shown"]):
        x0 = gx0 + i * col
        seg = (col - 12) / 3
        for j, wv in enumerate(day.get("wind_strip") or []):
            if wv:
                sx = x0 + 6 + j * seg
                pill(d, sx, gy1 + 5, sx + seg - 4, gy1 + 23, quality(s, wv["dir_deg"]), str(wv["mph"]), 12)
    d.text((gx0 - 6, gy1 + 14), "wind", font=font("Medium", 10), fill=INK, anchor="rm")

    # cards
    cy0, cy1 = gy1 + 34, H - 26
    cw = (W - 28 - 3 * 10) / 4
    today = s["shown"][0]
    cards = [(14 + i * (cw + 10), cy0, 14 + i * (cw + 10) + cw, cy1) for i in range(4)]
    for (x0, y0, x1, y1) in cards:
        d.rounded_rectangle([x0, y0, x1, y1], 10, outline=INK, width=2)

    def card_title(c, t):
        d.text((c[0] + 12, c[1] + 8), t, font=font("Bold", 14), fill=BLUE)

    # 1. surf today
    c = cards[0]
    card_title(c, day_name(today["date"], now, short=False).upper())
    ft_text(d, c[0] + 12, c[1] + 30, surf_label(today), 40, 16)
    d.text((c[0] + 12, c[1] + 80), f"{today['swell_period_s']}s swell from {compass(today['swell_dir_deg'])}",
           font=font("SemiBold", 13), fill=INK)
    d.text((c[0] + 12, c[1] + 98), f"swell {today['swell_max_ft']:.1f}ft offshore", font=font("Medium", 12), fill=INK)
    # 2. beach angle: facing, swell and wind arrows on a compass
    c = cards[1]
    card_title(c, "SWELL & WIND")
    ccx, ccy, rr = c[0] + 52, c[1] + 84, 38
    d.ellipse([ccx - rr, ccy - rr, ccx + rr, ccy + rr], outline=INK, width=2)
    for k, lbl in enumerate("NESW"):
        a = math.radians(k * 90)
        d.text((ccx + math.sin(a) * (rr - 9), ccy - math.cos(a) * (rr - 9)), lbl, font=font("Bold", 10), fill=INK, anchor="mm")
    # beach: a sandy chord across the circle, perpendicular to the facing
    fa = math.radians(s["facing"])
    bx, by = math.cos(fa), math.sin(fa)
    d.line([(ccx - bx * rr * 0.75 - math.sin(fa) * 10, ccy - by * rr * 0.75 + math.cos(fa) * 10),
            (ccx + bx * rr * 0.75 - math.sin(fa) * 10, ccy + by * rr * 0.75 + math.cos(fa) * 10)], fill=INK, width=6)
    arrow(d, ccx, ccy, today["swell_dir_deg"], rr * 0.62, BLUE, 4)
    midday = (today.get("wind_strip") or [None, None, None])[1]
    if midday:
        arrow(d, ccx, ccy, midday["dir_deg"], rr * 0.45, QCOL[quality(s, midday["dir_deg"])], 3)
    off = abs((today["swell_dir_deg"] - s["facing"] + 180) % 360 - 180)
    tx = c[0] + 100
    d.text((tx, c[1] + 40), f"Faces {compass(s['facing'])}", font=font("SemiBold", 12), fill=INK)
    d.text((tx, c[1] + 58), "Swell hits" if off < 30 else "Swell", font=font("Medium", 12), fill=BLUE)
    d.text((tx, c[1] + 74), "square" if off < 30 else f"{off}° off", font=font("Bold", 12), fill=BLUE)
    if midday:
        q = quality(s, midday["dir_deg"])
        d.text((tx, c[1] + 94), "Wind", font=font("Medium", 12), fill=INK)
        d.text((tx, c[1] + 110), {"off": "offshore", "cross": "cross", "on": "onshore"}[q],
               font=font("Bold", 12), fill=QCOL[q] if q != "cross" else INK)
    # 3. tides today
    c = cards[2]
    name = s.get("tide_name") or ("Bolinas" if s["name"] == "Palo Marin" else "SF")
    card_title(c, f"TIDE · {name.upper()}")
    for k, t in enumerate(tide_events(s, today["date"])[:4]):
        tt = datetime.strptime(t["time"], "%Y-%m-%d %H:%M")
        tm = tt.strftime("%-I:%M") + ("a" if tt.hour < 12 else "p")
        low = t["type"] == "L" and t["ft"] <= 0.5
        col_ = RED if low else INK
        f = font("Bold" if low else "SemiBold", 17)
        yy = c[1] + 34 + k * 24
        d.text((c[0] + 12, yy), "High" if t["type"] == "H" else "Low", font=f, fill=col_)
        d.text((c[0] + 64, yy), tm, font=f, fill=col_)
        d.text((c[2] - 12, yy), f"{t['ft']:.1f}", font=f, fill=col_, anchor="ra")
    # 4. water + sun
    c = cards[3]
    card_title(c, "WATER")
    d.text((c[0] + 12, c[1] + 28), f"{s['water_temp_f']}°F", font=font("Bold", 40), fill=INK)
    d.text((c[0] + 12, c[1] + 80), "Sunset " + sunset.strftime("%-I:%M %p").lower(), font=font("SemiBold", 13), fill=INK)
    wet = "4/3 + booties" if s["water_temp_f"] < 56 else "4/3 wetsuit" if s["water_temp_f"] < 62 else "3/2 wetsuit"
    d.text((c[0] + 12, c[1] + 98), wet, font=font("Medium", 12), fill=INK)

    # button hints along the bottom edge (buttons sit on top of the case: left, middle, right)
    hint = font("SemiBold", 12)
    d.text((14, H - 6), "◀  back", font=hint, fill=INK, anchor="ld")
    d.text((W / 2, H - 6), "●  refresh", font=hint, fill=INK, anchor="md")
    nxt = "overview" if idx == len(b["spots"]) - 1 else b["spots"][idx + 1]["name"]
    d.text((W - 14, H - 6), f"{nxt}  ▶", font=hint, fill=INK, anchor="rd")
    img.save(out)


if __name__ == "__main__":
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    b, now, sunset, start = load(src)
    overview(b, now, sunset, os.path.join(outdir, "overview.png"))
    for i in range(len(b["spots"])):
        detail(b, now, sunset, i, os.path.join(outdir, f"spot_{i + 1}.png"))
