#!/usr/bin/env python3
"""Fetch the same data the display uses and print it as a JSON bundle (stdlib only).

Use sparingly: these are free community APIs. For layout work, render
tools/sample_bundle.json with tools/host_render/run.sh instead of fetching.

Sources (free, no API key):
  - OpenSwells: per-spot daily surf height
  - Open-Meteo Marine: hourly wave height, swell period/direction, sea surface temp
  - Open-Meteo Forecast: wind speed/direction/gusts
  - NOAA CO-OPS: tide high/low predictions
Usage: python3 tools/fetch_surf.py > bundle.json
"""
import json
import re
import urllib.parse
import urllib.request
from datetime import datetime, timedelta
from zoneinfo import ZoneInfo

TZ = "America/Los_Angeles"
SPOTS = [
    # name, marine lat/lon, wind lat/lon (on the beach), NOAA tide station
    {"name": "Ocean Beach", "os": "ocean-beach-usa-california-sf-marin", "lat": 37.755, "lon": -122.52, "wlat": 37.755, "wlon": -122.51, "tide": "9414290"},  # San Francisco
    {"name": "Fort Cronkite", "os": "fort-cronkite-rodeo-beach", "lat": 37.83, "lon": -122.545, "wlat": 37.83, "wlon": -122.54, "tide": "9414290"},  # San Francisco
    {"name": "North Beach", "os": "north-beach-pt-reyes", "lat": 38.078, "lon": -122.9754, "wlat": 38.078, "wlon": -122.98, "tide": "9415020"},  # Point Reyes
]


def get_json(url, params):
    full = url + ("?" + urllib.parse.urlencode(params) if params else "")
    req = urllib.request.Request(full, headers={"User-Agent": "surf-eink-display/0.1"})
    with urllib.request.urlopen(req, timeout=20) as r:
        return json.load(r)


def multi(url, lat_key, lon_key, params):
    """Open-Meteo accepts comma-separated coordinates; one call for all spots."""
    p = dict(params)
    p["latitude"] = ",".join(str(s[lat_key]) for s in SPOTS)
    p["longitude"] = ",".join(str(s[lon_key]) for s in SPOTS)
    p["timezone"] = TZ
    data = get_json(url, p)
    return data if isinstance(data, list) else [data]


def tides(station, date):
    data = get_json("https://api.tidesandcurrents.noaa.gov/api/prod/datagetter", {
        "product": "predictions", "application": "surf_eink_display",
        "begin_date": date, "range": 24 * 8, "datum": "MLLW", "station": station,
        "time_zone": "lst_ldt", "units": "english", "interval": "hilo", "format": "json",
    })
    return [{"time": p["t"], "ft": round(float(p["v"]), 1), "type": p["type"]}
            for p in data.get("predictions", [])]


WIND_STRIP_HOURS = (7, 12, 16)


def wind_at(hourly, date, hour):
    key = f"{date}T{hour:02d}:00"
    if key not in hourly["time"]:
        return None
    i = hourly["time"].index(key)
    return {"mph": round(hourly["wind_speed_10m"][i]), "gust_mph": round(hourly["wind_gusts_10m"][i]),
            "dir_deg": hourly["wind_direction_10m"][i]}


def daily(md, hourly, wd, i):
    date = md["time"][i]
    return {
        "weather_code": wd["weather_code"][i] if i < len(wd["weather_code"]) else None,
        "date": date,
        "wave_max_ft": round(md["wave_height_max"][i], 1),
        "period_s": round(md["wave_period_max"][i]),
        "dir_deg": md["wave_direction_dominant"][i],
        "swell_max_ft": round(md["swell_wave_height_max"][i], 1),
        "swell_period_s": round(md["swell_wave_period_max"][i]),
        "swell_dir_deg": md["swell_wave_direction_dominant"][i],
        "wind_strip": [wind_at(hourly, date, h) for h in WIND_STRIP_HOURS],  # morning, midday, afternoon
    }


def openswells_days(spot_id):
    """Per-spot daily surf from OpenSwells: {date: (lo, hi, hi_ft, surf_text, condition, score)}."""
    try:
        d = get_json(f"https://openswells.com/api/spots/{spot_id}", {})
    except Exception:
        return {}
    out = {}
    for day in d.get("days", []):
        nums = [int(n) for n in re.findall(r"\d+", day.get("surf", ""))]
        if not nums:
            continue
        lo, hi = (0, nums[0]) if "<" in day["surf"] else (nums[0], nums[-1])
        out[day["date"]] = (lo, max(hi, lo + 1), day.get("height_ft", hi), day["surf"],
                            (day.get("condition") or "").lower(), day.get("score", -1))
    return out


def main():
    now = datetime.now(ZoneInfo(TZ))
    marine = multi("https://marine-api.open-meteo.com/v1/marine", "lat", "lon", {
        "current": "wave_height,wave_period,wave_direction,swell_wave_height,"
                   "swell_wave_period,swell_wave_direction,sea_surface_temperature",
        "daily": "wave_height_max,wave_period_max,wave_direction_dominant,"
                 "swell_wave_height_max,swell_wave_period_max,swell_wave_direction_dominant",
        "hourly": "wave_height,swell_wave_height",
        "forecast_days": 7, "length_unit": "imperial",
    })
    wind = multi("https://api.open-meteo.com/v1/forecast", "wlat", "wlon", {
        "current": "wind_speed_10m,wind_direction_10m,wind_gusts_10m",
        "hourly": "wind_speed_10m,wind_direction_10m,wind_gusts_10m",
        "daily": "sunset,weather_code",
        "forecast_days": 7, "wind_speed_unit": "mph",
    })
    tide_cache = {}
    out = {"generated": now.isoformat(timespec="minutes"),
           "sunset_today": wind[0]["daily"]["sunset"][0], "spots": []}
    for spot, m, w in zip(SPOTS, marine, wind):
        st = spot["tide"]
        if st not in tide_cache:
            tide_cache[st] = tides(st, (now - timedelta(days=1)).strftime("%Y%m%d"))
        mc, wc, md = m["current"], w["current"], m["daily"]
        sst_c = mc["sea_surface_temperature"]
        out["spots"].append({
            "name": spot["name"],
            "grid_cell": [m["latitude"], m["longitude"]],
            "waves": {"ft": round(mc["wave_height"], 1), "period_s": round(mc["wave_period"]),
                      "dir_deg": mc["wave_direction"]},
            "swell": {"ft": round(mc["swell_wave_height"], 1), "period_s": round(mc["swell_wave_period"]),
                      "dir_deg": mc["swell_wave_direction"]},
            "water_temp_f": round(sst_c * 9 / 5 + 32) if sst_c is not None else None,
            "wind": {"mph": round(wc["wind_speed_10m"]), "gust_mph": round(wc["wind_gusts_10m"]),
                     "dir_deg": wc["wind_direction_10m"]},
            "tides": tide_cache[st],
            "days": [daily(md, w["hourly"], w["daily"], i) for i in range(len(md["time"]))],
            "openswells": openswells_days(spot["os"]),
            "hourly_wave_ft": [round(h, 1) if h is not None else None for h in m["hourly"]["wave_height"]],
        })
    json.dump(out, __import__("sys").stdout, indent=2)
    print()


if __name__ == "__main__":
    main()
