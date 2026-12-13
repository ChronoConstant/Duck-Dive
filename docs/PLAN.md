# Duck-Dive plan

Duck-Dive is a battery-powered e-ink surf forecast display for people who are
not technical. Owners set it up and change it entirely from a companion website.

## Done
1. **Data sources**: Open-Meteo Marine (waves, swell, water temp), Open-Meteo
   Forecast (wind, sunset), NOAA CO-OPS (tides). Free, no API keys.
2. **Hardware**: Seeed reTerminal E1001 (ESP32-S3, 7.5" 800x480 b/w, 2000 mAh,
   3 buttons, case included).
3. **Layout**: 5-day grid, one row per spot (see `layout.png`). Today's column
   stays until sunset.
4. **Firmware v0**: fetch, draw, deep sleep. Wi-Fi and spots are hard-coded for now.

## Next: onboarding through a companion website
1. **Install from the browser.** A GitHub Pages site with an Install button
   (ESP Web Tools). It flashes the firmware over USB and sets Wi-Fi via Improv
   Serial in the same flow. Chrome / Edge on desktop.
2. **Pair.** On first boot with no settings, the display shows a pairing code
   (e.g. `SURF-4821`) and a QR code to the site. The owner enters it on the site.
3. **Pick spots on a map.** Up to 3 spots. For each spot the site fills in
   the nearest NOAA tide station and the beach facing, with editable defaults.
   Changes reach the device on its next wake.
4. **Backend.** A small Cloudflare Worker + KV stores pairing codes and
   per-device settings. The device fetches its settings on each wake (one
   small request); forecasts still come straight from Open-Meteo and NOAA.

## Leave room for: a smarter spot picker
The goal is to turn offshore swell into a per-spot surf height. The spot
settings schema carries this from day one, so the picker can get smarter
without firmware changes:

```json
{
  "name": "Ocean Beach",
  "lat": 37.755, "lon": -122.52,
  "facing": 270,
  "tide_station": "9414290",
  "surf_model": {
    "version": 1,
    "default": [0.8, 1.0],
    "by_direction": [
      {"from": 180, "to": 240, "min_period": 12, "factor": [0.9, 1.2]}
    ]
  }
}
```

- The device applies `surf_model` to the forecast swell (height x factor range,
  first matching rule wins, else `default`).
- v1 picker: everyone gets the default, plus presets for known spots.
- Later: the backend derives factors from location (coastline exposure,
  shadowing by headlands/islands), and from calibration logs (Surfline's public
  heights and owners' own reports next to our offshore swell).

## Surf heights and spot list: OpenSwells
[OpenSwells](https://openswells.com/developers) offers a free, no-key API with
per-spot surf heights (GFS-Wave based) and a directory of ~5,900 spots with
coordinates and beach facing.
- Our backend calls OpenSwells, caches responses (they update every 6 h and are
  rate-limited per IP) and serves them to devices. Devices never call it directly.
- If OpenSwells is unavailable, the device falls back to Open-Meteo plus our
  `surf_model` factors.
- Attribution: their fair-use terms ask apps to link back to openswells.com, so
  the website and README link to it and the display shows "data: openswells.com".
- Fair use is fine for API access with caching. The repo states no license, so
  we read their spot list through `/api/spots` rather than copying their code or
  data files into this repo.

## Layout and color
- Layout v3: hourly swell graph across 5 days per spot row (`layout_v3.png`).
- Two hardware models: reTerminal E1001 (black/white, $69) and E1002
  (7.3" six-color, $99, ~12 s refresh). One firmware build per model.
- Color theme: **Tropical** is the default (`color_themes.png`, option B).
  Themes are data, so more can be added and picked on the website later.

## Open questions / limits
- NOAA tides are US-only. Other regions need another tide source.
- Web flashing needs Chrome or Edge on a computer (not iOS Safari).
