# Duck-Dive status and plan

Goal: a finished, gift-wrapped display by Christmas 2026, set up entirely from the website.

## Done
- **Hardware:** reTerminal E1002 (color) ordered. E1001 (b/w) also supported.
- **Layout (v5, from Eamonn's sister's design):** overview page with a card per
  spot (rating icon + tag, today's surf, 7a/12p/4p wind, 5 days, best day outlined
  red) and a tide card; one detail page per spot (beach map, 5-day trend, 8 cards).
  Screens in `screens/`. Pages turn with the left/middle buttons.
- **Data:** OpenSwells surf heights per spot; Open-Meteo for swell shape, wind,
  water temp, sunset; NOAA tides. See README for the table.
- **Firmware v0.3.5:** fetch/draw/deep sleep, QR hotspot Wi-Fi setup, pairing code,
  settings pulled from the backend, battery level always shown, forecast saved to flash so
  page turns need no Wi-Fi, ratings and weather codes. Compiles for both models;
  installer images in `site/firmware/`. Screens are checked with `tools/host_render`.
- **Backend:** Cloudflare Worker live at `duckdive.andromedaarchive.net/api/*`.
- **Website:** live at `duckdive.andromedaarchive.net` (install, pair, pick spots).

## Next
1. **Test on the real device** when it arrives: spacing, colors, refresh time,
   battery reading, a few days of real refreshes, setup flow end to end.
2. **Box card:** a one-page setup guide for the gift.
3. **Server:** `npx wrangler deploy` in `backend/` so new pairing codes never
   hand out the demo code SURF-0000.
4. **Weather card:** confirm the WMO weather codes look right with live data.

## Parked ideas
- "Best session" callout, live buoy reading, wetsuit suggestion.
- More color themes selectable on the website.
- Non-US tides (NOAA is US-only).

## Decisions worth remembering
- Surf heights come from OpenSwells, not our own model (no multipliers).
- Spots must come from the OpenSwells directory. Defaults: Ocean Beach, Fort Cronkite, North Beach (Pt Reyes).
- Site and API share one host; the address is built into the firmware, so changing
  it means re-flashing displays.
- Wi-Fi setup is on the device (hotspot + QR), not through the browser installer.
- Beach facing is worked out automatically from the OSM coastline (`/api/facing`,
  cached 90 days per location); the site only shows a slider behind "Adjust", or
  when no coastline is found.
- Buttons (match the case labels): left = back (hold 1 s = overview), middle = next, right/green = refresh (hold 3 s = Wi-Fi setup).
- Best day gets a red border (no dithered fill).
