#!/usr/bin/env python3
"""Turn tools/sample_bundle.json into C++ that fills the firmware's Bundle, for the host renderer."""
import json, sys
from datetime import datetime

b = json.load(open(sys.argv[1]))
FACING = {"Ocean Beach": 263, "Fort Cronkite": 219, "North Beach": 288}   # from the site's coastline lookup
TIDE = {"Ocean Beach": ("9414290", "SF"), "Fort Cronkite": ("9414290", "SF"), "North Beach": ("9415020", "Pt Reyes")}
WEATHER = [2, 3, 61, 0, 1, 45, 95]   # stand-ins, only used if the bundle has no weather_code
o = ['#include "model.h"', "void fillBundle(Bundle& b, struct tm& now) {", "  memset(&b, 0, sizeof(b));"]
gen = datetime.fromisoformat(b["generated"])
o.append(f"  now = {{}}; now.tm_year = {gen.year - 1900}; now.tm_mon = {gen.month - 1}; now.tm_mday = {gen.day};"
         f" now.tm_hour = {gen.hour}; now.tm_min = {gen.minute}; now.tm_isdst = -1; b.fetched = mktime(&now);")
ss = datetime.fromisoformat(b["sunset_today"])
o.append(f"  b.sunsetHour = {ss.hour}; b.sunsetMinute = {ss.minute}; b.ok = true; b.numSpots = {len(b['spots'])};")
o.append(f"  settings.numSpots = {len(b['spots'])};")
for i, s in enumerate(b["spots"]):
    st, tn = TIDE[s["name"]]
    o.append(f'  strcpy(settings.spots[{i}].name, "{s["name"]}"); settings.spots[{i}].facing = {FACING[s["name"]]};'
             f' strcpy(settings.spots[{i}].tideStation, "{st}"); strcpy(settings.spots[{i}].tideName, "{tn}");'
             f' settings.spots[{i}].lat = 37.8f; settings.spots[{i}].lon = -122.5f;')
    o.append(f"  {{ SpotForecast& f = b.spots[{i}]; f.waterTempF = {s['water_temp_f']}; f.numDays = {len(s['days'])};")
    if i == 0:
        o.append(f"    b.waterTempF = {s['water_temp_f']};")
    for k, d in enumerate(s["days"]):
        osd = s.get("openswells", {}).get(d["date"])
        o.append(f'    {{ DayForecast& d = f.days[{k}]; strcpy(d.date, "{d["date"]}"); d.waveMaxFt = {float(d["wave_max_ft"])}f;'
                 f' d.periodS = {d["period_s"]}; d.swellMaxFt = {float(d["swell_max_ft"])}f; d.swellPeriodS = {d["swell_period_s"]};'
                 f' d.swellDirDeg = {d["swell_dir_deg"]}; d.weatherCode = {d.get("weather_code") if d.get("weather_code") is not None else WEATHER[k % len(WEATHER)]};')
        if osd:
            o.append(f"      d.hasSurf = true; d.surfLo = {osd[0]}; d.surfHi = {osd[1]}; d.surfHiFt = {float(osd[2])}f;")
            cond, score = (osd[4], osd[5]) if len(osd) > 5 else ("", -1)
            o.append(f'      strncpy(d.condition, "{cond[:7]}", 7); d.score = {score if score is not None else -1};')
        else:
            o.append("      d.score = -1;")
        for j, w in enumerate(d.get("wind_strip") or []):
            if w:
                o.append(f"      d.hasWind[{j}] = true; d.windMph[{j}] = {w['mph']}; d.windDir[{j}] = {w['dir_deg']};")
        o.append("    }")
    hw = s["hourly_wave_ft"][:168]
    o.append(f"    f.numHours = {len(hw)};")
    o.append("    static const float hw[] = {" + ", ".join("NAN" if h is None else f"{float(h)}f" for h in hw) + "};")
    o.append("    memcpy(f.hourlyWaveFt, hw, sizeof(hw)); }")
    o.append(f"  {{ TideTable& t = b.tides[{i}]; t.count = 0;")
    for t in s["tides"][:40]:
        o.append(f'    {{ TideEvent& e = t.events[t.count++]; strncpy(e.date, "{t["time"][:10]}", 10); e.date[10] = 0;'
                 f' e.hour = {int(t["time"][11:13])}; e.minute = {int(t["time"][14:16])}; e.ft = {float(t["ft"])}f; e.type = \'{t["type"]}\'; }}')
    o.append("  }")
o.append("}")
open(sys.argv[2], "w").write("\n".join(o) + "\n")
