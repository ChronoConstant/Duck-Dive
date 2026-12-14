# Duck-Dive status and plan

Goal: a finished, gift-wrapped display by Christmas 2026, set up entirely from the website.

## Done
- **Hardware:** reTerminal E1002 (color) ordered. E1001 (b/w) also supported.
- **Layout:** 5-day grid per spot with hourly swell graph, 3-block wind strip,
  tide row, Tropical color theme (`layout.png`, other themes in `design/`).
- **Data:** OpenSwells surf heights per spot; Open-Meteo for swell shape, wind,
  water temp, sunset; NOAA tides. See README for the table.
- **Firmware:** fetch/draw/deep sleep, QR hotspot Wi-Fi setup, pairing code,
  settings pulled from the backend, battery warnings. Compiles for both models.
- **Backend:** Cloudflare Worker live at `duckdive.andromedaarchive.net/api/*`.
- **Website:** live at `duckdive.andromedaarchive.net` (install, pair, pick spots).

## Next
1. **Test on the real device** when it arrives: spacing, colors, refresh time,
   battery reading, a few days of real refreshes, setup flow end to end.
2. **Box card:** a one-page setup guide for the gift.
3. **Design review:** Eamonn's sister is looking over the layout.

## Parked ideas
- Use spare space for a "best session" callout, live buoy reading, tide curve, or
  sunrise/sunset and wetsuit suggestion.
- More color themes selectable on the website.
- Non-US tides (NOAA is US-only).

## Decisions worth remembering
- Surf heights come from OpenSwells, not our own model (no multipliers).
- Spots must come from the OpenSwells directory; Palo Marin uses "RCA".
- Site and API share one host; the address is built into the firmware, so changing
  it means re-flashing displays.
- Wi-Fi setup is on the device (hotspot + QR), not through the browser installer.
- Beach facing is worked out automatically from the OSM coastline (`/api/facing`,
  cached 90 days per location); the site only shows a slider behind "Adjust", or
  when no coastline is found.
