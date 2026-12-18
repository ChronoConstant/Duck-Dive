This software is untested on a physical device. Still awaiting hardware for testing.

# Duck-Dive
Open source surf forecast e-ink display

A battery-powered e-ink display showing a 5-day surf forecast for up to three
spots, built on the Seeed reTerminal E1002 (7.3" six-color) or E1001
(7.5" black/white). Owners set it up from a website: no code, no cables after install.

**Live setup site:** https://duckdive.andromedaarchive.net

![Overview page](docs/screens/overview.png)

![Spot detail page](docs/screens/spot.png)

## What the display shows
**Overview page:** one card per spot (up to 3) with today's surf, a rating icon and tag
(flat / poor / fair / good / epic from OpenSwells), wind at 7am, noon and 4pm colored
offshore / cross / onshore, and the next days with the best day outlined in red.
A tide card shows the curve plus each day's high and low. Today stays up until sunset,
then it rolls to tomorrow.

**Spot pages (one per spot):** a map of which way the beach faces with the swell coming
in, a 5-day trend with an hourly swell line, and cards for surf, wind, tide, water temp,
weather, swell power, sunset and consistency.

The header shows water temp, when it last updated, which page you're on and battery.

## Data sources (free, no API keys)
| What | Source |
|---|---|
| Surf height per spot | [OpenSwells](https://openswells.com) |
| Hourly swell shape (scaled to OpenSwells), period, direction, water temp | [Open-Meteo Marine](https://open-meteo.com) |
| Wind, sunset, weather | [Open-Meteo Forecast](https://open-meteo.com) |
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
| `tools/` | `host_render/` draws the real firmware screens to PNG on a computer; `make_fonts.py` regenerates the display fonts; `fetch_surf.py` fetches live data; `build_web_firmware.sh` rebuilds the installer images |
| `docs/` | `PLAN.md` (status and next steps), `DEPLOY.md` (Cloudflare setup), `screens/` (current screens) |

## Display behaviour
- Refreshes every 2 hours from 5am to 9pm, plus once just after sunset.
- Buttons on top: left = previous page (hold 1 s = back to the overview), middle = next page (instant, from the saved
  forecast, no Wi-Fi), right (green) = refresh now, hold green 3 s = redo Wi-Fi setup.
- A scheduled refresh goes back to the overview page.
- The last forecast is saved on the device, so pages still work offline.
- Settings (Wi-Fi, spots) live on the device and keep working if the backend is down.
- Built-in default spots: Ocean Beach, Fort Cronkite (Rodeo Beach), Point Reyes North Beach.
- Schedule, battery thresholds and addresses: `firmware/include/config.h`.

## Previewing screen changes
`tools/host_render` compiles the real `firmware/src/render.cpp` on a computer with
stand-ins for the display, using `tools/sample_bundle.json`. Run `pio run -e e1002`
once first so the libraries are downloaded.
```
tools/host_render/run.sh /tmp/screens              # color, all pages
tools/host_render/run.sh /tmp/screens e1001        # black/white
tools/host_render/run.sh /tmp/screens e1002 SURF-4821   # as an unpaired display
```
