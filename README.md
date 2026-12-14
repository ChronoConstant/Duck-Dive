# Duck-Dive
Open source surf forecast e-ink display

A battery-powered e-ink display showing a 5-day surf forecast for up to three
spots, built on the Seeed reTerminal E1002 (7.3" six-color) or E1001
(7.5" black/white). Owners set it up from a website: no code, no cables after install.

**Live setup site:** https://duckdive.andromedaarchive.net

![Layout](docs/layout.png)

## What the display shows
- One row per spot, one column per day. Today stays up until sunset, then it rolls to tomorrow.
- Surf height range per spot and day, plus an hourly swell graph (daylight solid, night dotted)
- Swell period and direction (14s+ periods highlighted)
- Wind at 7am, noon and 4pm, colored offshore / cross / onshore for each beach
- Daily high/low tides, water temperature, a low-battery warning
- Rows stretch to fill the screen when fewer than 3 spots are picked

## Data sources (free, no API keys)
| What | Source |
|---|---|
| Surf height per spot | [OpenSwells](https://openswells.com) |
| Hourly swell shape (scaled to OpenSwells), period, direction, water temp | [Open-Meteo Marine](https://open-meteo.com) |
| Wind, sunset | [Open-Meteo Forecast](https://open-meteo.com) |
| Tides | [NOAA CO-OPS](https://tidesandcurrents.noaa.gov) |
| Beach facing (for offshore/onshore wind), looked up once per spot at setup | [OpenStreetMap](https://www.openstreetmap.org/copyright) coastline via Overpass, cached by our API |

Each display calls these directly (about 7 small requests per refresh, 9 refreshes a day).
Open-Meteo's free tier is for non-commercial use.

## How it fits together
```
 setup site (site/)  ──►  backend (backend/)  ◄──  display (firmware/)
 install, pair,           pairing codes,           fetches forecasts directly,
 pick spots               each display's spots     pulls its spots from the backend
```

1. **Install:** plug the display into a computer and press Install on the site (Chrome/Edge).
2. **Wi-Fi:** the display shows a QR code; scan it, and a page on your phone asks for your Wi-Fi.
3. **Pair:** the display shows a `SURF-1234` code; type it on the site.
4. **Spots:** pick up to 3 spots on the map; the display picks them up on its next refresh.

## Repo layout
| Folder | What |
|---|---|
| `firmware/` | PlatformIO project (ESP32-S3). `pio run -e e1002` or `-e e1001` |
| `backend/` | Cloudflare Worker + KV: pairing and per-display spots. `npm test` |
| `site/` | Setup website (Cloudflare Pages), including installer images in `site/firmware/` |
| `tools/` | `preview.py` renders the layout to PNG; `fetch_surf.py` fetches live data; `build_web_firmware.sh` rebuilds the installer images |
| `docs/` | `PLAN.md` (status and next steps), `DEPLOY.md` (Cloudflare setup), design images |

## Display behaviour
- Refreshes every 2 hours from 5am to 9pm, plus once just after sunset.
- Left button: short press refreshes, hold 3 s to redo Wi-Fi setup.
- Settings (Wi-Fi, spots) live on the device and keep working if the backend is down.
- Built-in default spots: Ocean Beach, Palo Marin (OpenSwells "RCA"), Rodeo Beach.
- Schedule, battery thresholds and addresses: `firmware/include/config.h`.

## Previewing layout changes
```
python3 tools/preview.py tools/sample_bundle.json /tmp/preview.png          # color (Tropical)
python3 tools/preview.py tools/sample_bundle.json /tmp/preview.png mono     # black/white
```
