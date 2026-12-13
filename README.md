# Duck-Dive
Open source surf forecast e-ink display

A battery-powered 7.5" e-ink display showing a 5-day surf forecast for
Ocean Beach, Palo Marin and Rodeo Beach (San Francisco / Marin), built on the
[Seeed reTerminal E1001](https://www.seeedstudio.com/reTerminal-E1001-p-6534.html)
(ESP32-S3, 800x480 black/white).

![Layout](docs/layout.png)

## What it shows
- One row per spot, one column per day (today stays up until sunset, then it rolls to tomorrow)
- Surf height range, swell period and direction (14s+ periods highlighted)
- 7am wind with an offshore / cross / onshore tag based on each beach's facing
- Daily high/low tides (NOAA San Francisco), water temperature in the header

## Data sources (free, no API keys)
- [Open-Meteo Marine](https://open-meteo.com/en/docs/marine-weather-api): waves, swell, sea surface temperature
- [Open-Meteo Forecast](https://open-meteo.com/en/docs): wind, sunset
- [NOAA CO-OPS](https://api.tidesandcurrents.noaa.gov/api/prod/): tide predictions (9414290 San Francisco, 9414958 Bolinas Lagoon)

Surf heights are currently a rough placeholder (0.8-1.0x the modelled wave height).
Per-spot multipliers based on swell direction and period are planned.

## Firmware
PlatformIO project in `firmware/`.

1. `cp firmware/include/secrets.example.h firmware/include/secrets.h` and set your Wi-Fi.
2. `cd firmware && pio run -e e1002 -t upload   (or -e e1001 for black/white)`

Behaviour: wakes every 2 hours between 5am and 9pm (plus once just after sunset),
fetches, redraws and deep-sleeps. The left button (KEY0) forces a refresh.
A battery icon appears below 3.45 V; below 3.30 V it shows "Charge me" and stops refreshing.
Spots, schedule and thresholds live in `firmware/include/config.h`.

## Tools
- `tools/fetch_surf.py`: pulls the same data on a computer and prints a JSON bundle
- `tools/render_forecast.py`: renders that bundle to an 800x480 PNG for layout work

```
python3 tools/fetch_surf.py > /tmp/bundle.json
python3 tools/render_forecast.py /tmp/bundle.json /tmp/preview.png
```
