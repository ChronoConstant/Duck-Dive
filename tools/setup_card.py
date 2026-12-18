#!/usr/bin/env python3
"""Printable setup card for the box: front (setup steps + QR code to the site) and back
(buttons and tips). 4x6 inch landscape at 300 dpi, the size of a standard photo print.

    pip install qrcode pillow
    python3 tools/setup_card.py OUTDIR

Writes OUTDIR/setup_card_front.png, setup_card_back.png and setup_card.pdf (2 pages).
"""
import math
import os
import sys

import qrcode
from PIL import Image, ImageDraw, ImageFont

SITE = "duckdive.andromedaarchive.net"
QR_URL = f"https://{SITE}/#pair"  # site/app.js opens the code step for this link
HOLD_LEFT = "Hold the left button for 1 second to jump back to the overview."  # site/app.js opens the Wi-Fi step for this link

DPI = 300
W, H = 6 * DPI, 4 * DPI
PAPER = (244, 241, 230)
INK = (34, 34, 34)
BLUE = (42, 82, 160)
GREEN = (46, 125, 79)
YELLOW = (242, 210, 60)
RED = (176, 52, 44)
WHITE = (255, 255, 255)
MUTED = (95, 95, 95)

FONT_DIR = "/usr/share/fonts/opentype/inter"


def font(weight, size):
    for name in (f"Inter-{weight}.otf", f"Inter{weight}.ttf"):
        p = os.path.join(FONT_DIR, name)
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default(size)


F_BRAND = font("ExtraBold", 96)
F_TAG = font("SemiBold", 40)
F_H = font("ExtraBold", 50)
F_STEP = font("Bold", 41)
F_BODY = font("Medium", 35)
F_SMALL = font("Medium", 29)
F_NUM = font("ExtraBold", 38)


def header(d, img, title_right=None):
    band = 230
    for x in range(W):  # green -> blue, like the site header
        t = x / (W - 1)
        c = tuple(round(GREEN[i] + (BLUE[i] - GREEN[i]) * t) for i in range(3))
        d.line([(x, 0), (x, band)], fill=c)
    d.text((80, 52), "DUCK-DIVE", font=F_BRAND, fill=YELLOW)
    d.text((84, 160), "Your surf forecast, on the wall", font=F_TAG, fill=WHITE)
    if title_right:
        d.text((W - 80, 115), title_right, font=F_H, fill=WHITE, anchor="rm")
    # wave flourish along the bottom of the band

    pts = [(x, band + 10 * math.sin(x / 70)) for x in range(0, W + 1, 6)]
    d.line(pts, fill=YELLOW, width=8)
    return band


def num(d, x, y, n):
    r = 30
    d.ellipse([x - r, y - r, x + r, y + r], fill=YELLOW, outline=INK, width=4)
    d.text((x, y + 1), str(n), font=F_NUM, fill=INK, anchor="mm")


def wrap(d, text, f, width):
    words, lines, cur = text.split(), [], ""
    for w in words:
        t = (cur + " " + w).strip()
        if d.textlength(t, font=f) <= width:
            cur = t
        else:
            lines.append(cur)
            cur = w
    lines.append(cur)
    return lines


def step(d, x, y, n, title, body, width):
    num(d, x + 30, y + 24, n)
    tx = x + 86
    d.text((tx, y), title, font=F_STEP, fill=INK)
    y += 54
    for line in wrap(d, body, F_BODY, width - 86):
        d.text((tx, y), line, font=F_BODY, fill=MUTED)
        y += 44
    return y + 48


def front():
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)
    top = header(d, img, "Setup")

    # Steps, left
    x, y, colw = 70, top + 70, 1080
    y = step(d, x, y, 1, "Charge it and switch it on",
             "Use the USB-C cable. After a moment the screen shows a QR code.", colw)
    y = step(d, x, y, 2, "Scan the screen's QR code",
             "Your phone opens a setup page. Pick your home Wi-Fi and type its password.", colw)
    y = step(d, x, y, 3, "Note the code it shows",
             "The forecast appears with a code like SURF-1234 in the top-right corner.", colw)
    y = step(d, x, y, 4, "Scan this card's QR code",
             "Type in that code, then pick up to 3 surf spots. Done!", colw)

    # QR, right
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, box_size=1, border=0)
    qr.add_data(QR_URL)
    qr.make(fit=True)
    size = 470
    mods = qr.modules_count
    box = size // mods
    q = qr.make_image(fill_color=INK, back_color=WHITE).get_image().convert("RGB")
    q = q.resize((mods * box, mods * box), Image.NEAREST)
    cx, cy = 1490, top + 420
    pad = 34
    qw = q.width
    card = [cx - qw // 2 - pad, cy - qw // 2 - pad, cx + qw // 2 + pad, cy + qw // 2 + pad]
    d.rounded_rectangle(card, radius=36, fill=WHITE, outline=BLUE, width=8)
    img.paste(q, (cx - qw // 2, cy - qw // 2))
    num(d, card[0] + 6, card[1] + 6, 4)
    d.text((cx, card[3] + 46), "Scan to finish setup", font=F_STEP, fill=BLUE, anchor="mm")
    d.text((cx, card[3] + 100), SITE, font=F_SMALL, fill=MUTED, anchor="mm")
    return img


def button_diagram(d, x, y, w):
    # Top edge of the display, seen from the front, with its three buttons.
    d.rounded_rectangle([x, y + 40, x + w, y + 110], radius=20, fill=WHITE, outline=INK, width=5)
    labels = [("Left", "Previous page", INK), ("Middle", "Next page", INK), ("Right", "Refresh now", GREEN)]
    bx = [x + w * 0.2, x + w * 0.5, x + w * 0.8]
    for (name, what, col), cx in zip(labels, bx):
        cx = int(cx)
        d.rounded_rectangle([cx - 60, y + 14, cx + 60, y + 46], radius=10, fill=col, outline=INK, width=4)
        d.text((cx, y + 156), name, font=F_STEP, fill=INK, anchor="mm")
        d.text((cx, y + 204), what, font=F_BODY, fill=MUTED, anchor="mm")
    return y + 250


def back():
    img = Image.new("RGB", (W, H), PAPER)
    d = ImageDraw.Draw(img)
    top = header(d, img, "Good to know")

    y = top + 50
    d.text((80, y), "The buttons on top", font=F_H, fill=BLUE)
    y = button_diagram(d, 160, y + 70, W - 320)
    d.text((W // 2, y + 30), HOLD_LEFT, font=F_BODY, fill=INK, anchor="mm")
    d.text((W // 2, y + 80), "Hold the right button for 3 seconds to set up Wi-Fi again.",
           font=F_BODY, fill=INK, anchor="mm")

    y += 150
    tips = [
        "It updates every 2 hours from 5am to 9pm, and once after sunset.",
        "The screen takes about 15 seconds to change, so give it a moment.",
        "Today's forecast stays up until sunset, then it switches to tomorrow.",
        "When the screen says \"Charge me\", plug in the USB-C cable.",
        f"Change your spots any time at {SITE}",
    ]
    for t in tips:
        d.ellipse([92, y + 16, 108, y + 32], fill=YELLOW, outline=INK, width=3)
        d.text((130, y), t, font=F_BODY, fill=INK)
        y += 64
    d.text((W - 60, H - 40), "Data: OpenSwells, Open-Meteo, NOAA, OpenStreetMap",
           font=F_SMALL, fill=MUTED, anchor="rs")
    return img


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    f, b = front(), back()
    f.save(os.path.join(out, "setup_card_front.png"), dpi=(DPI, DPI))
    b.save(os.path.join(out, "setup_card_back.png"), dpi=(DPI, DPI))
    f.save(os.path.join(out, "setup_card.pdf"), save_all=True, append_images=[b], resolution=DPI)
    print("wrote", out)


if __name__ == "__main__":
    main()
