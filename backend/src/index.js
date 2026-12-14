// Duck-Dive API (Cloudflare Worker + KV).
//
// Device side
//   POST /api/device/register          {device_id}          -> {token, pair_code}
//   GET  /api/device/config            Bearer <token>       -> {paired, pair_code?, spots}
// Owner side (website)
//   POST /api/pair                     {code}               -> {device_id, owner_key}
//   GET  /api/devices/:id              Bearer <owner_key>   -> {device_id, spots}
//   PUT  /api/devices/:id/spots        Bearer <owner_key>   {spots:[...]} -> {ok}
//        each spot: {name, openswells_id, lat, lon, facing, tide_station, tide_name}
// Lookups (cached)
//   GET  /api/spots                    OpenSwells spot directory
//   GET  /api/tide-station?lat=&lon=   nearest NOAA tide prediction station
//   GET  /api/facing?lat=&lon=         beach facing from OSM coastline {facing, distance_m}
//
// KV keys
//   dev:<device_id>   {token_hash, owner_key_hash?, spots, pair_code, created}
//   tok:<token_hash>  device_id
//   pair:<code>       device_id   (expires after 24 h)
//   facing2:<lat>,<lon> {facing, distance_m} or {facing:null}  (cached 90 days)

import { OVERPASS, overpassQuery, facingFromCoastline } from "./facing.js";

const OPENSWELLS = "https://openswells.com";
const NOAA_STATIONS =
  "https://api.tidesandcurrents.noaa.gov/mdapi/prod/webapi/stations.json?type=tidepredictions";
const PAIR_TTL_S = 24 * 3600;
const MAX_SPOTS = 3;

export default {
  async fetch(req, env, ctx) {
    if (req.method === "OPTIONS") return cors(new Response(null, { status: 204 }));
    try {
      return cors(await route(req, env, ctx));
    } catch (e) {
      if (e instanceof HttpError) return cors(json({ error: e.message }, e.status));
      console.error(e);
      return cors(json({ error: "internal error" }, 500));
    }
  },
};

class HttpError extends Error {
  constructor(status, message) { super(message); this.status = status; }
}

async function route(req, env, ctx) {
  const url = new URL(req.url);
  const p = url.pathname;
  const m = req.method;

  if (m === "POST" && p === "/api/device/register") return register(req, env);
  if (m === "GET" && p === "/api/device/config") return deviceConfig(req, env);
  if (m === "POST" && p === "/api/pair") return pair(req, env);

  let mm = p.match(/^\/api\/devices\/([A-F0-9]{6,12})$/);
  if (m === "GET" && mm) return getDevice(req, env, mm[1]);
  mm = p.match(/^\/api\/devices\/([A-F0-9]{6,12})\/spots$/);
  if (m === "PUT" && mm) return putSpots(req, env, mm[1]);

  if (m === "GET" && p === "/api/spots") return cachedProxy(`${OPENSWELLS}/api/spots`, 86400, ctx);
  if (m === "GET" && p === "/api/tide-station") return tideStation(url, env, ctx);
  if (m === "GET" && p === "/api/facing") return facingLookup(url, env, ctx);

  throw new HttpError(404, "not found");
}

// ---------- device ----------

async function register(req, env) {
  const body = await readJson(req);
  const id = String(body.device_id || "").toUpperCase();
  if (!/^[A-F0-9]{6,12}$/.test(id)) throw new HttpError(400, "bad device_id");

  const token = randomToken(24);
  const code = await newPairCode(env, id);
  const existing = await getDev(env, id);
  if (existing?.token_hash) await env.KV.delete(`tok:${existing.token_hash}`);

  const dev = {
    ...(existing || { spots: null, created: Date.now() }),
    token_hash: await sha256(token),
    owner_key_hash: null,       // re-registering (e.g. factory reset) unpairs the old owner
    pair_code: code,
  };
  await putDev(env, id, dev);
  await env.KV.put(`tok:${dev.token_hash}`, id);
  return json({ token, pair_code: code });
}

async function deviceConfig(req, env) {
  const id = await env.KV.get(`tok:${await sha256(bearer(req))}`);
  if (!id) throw new HttpError(401, "unknown token");
  const dev = await getDev(env, id);
  const paired = !!dev.owner_key_hash;
  let code = dev.pair_code;
  if (!paired && !(await env.KV.get(`pair:${code}`))) {
    code = await newPairCode(env, id);  // old code expired: issue a fresh one
    dev.pair_code = code;
    await putDev(env, id, dev);
  }
  return json({ paired, pair_code: paired ? undefined : code, spots: dev.spots });
}

// ---------- owner ----------

async function pair(req, env) {
  const body = await readJson(req);
  const code = normalizeCode(body.code);
  const id = code && (await env.KV.get(`pair:${code}`));
  if (!id) throw new HttpError(404, "That code wasn't found. Check the display and try again.");
  const dev = await getDev(env, id);
  const ownerKey = randomToken(24);
  dev.owner_key_hash = await sha256(ownerKey);
  dev.pair_code = null;
  await putDev(env, id, dev);
  await env.KV.delete(`pair:${code}`);
  return json({ device_id: id, owner_key: ownerKey });
}

async function ownedDevice(req, env, id) {
  const dev = await getDev(env, id);
  if (!dev || !dev.owner_key_hash || dev.owner_key_hash !== (await sha256(bearer(req))))
    throw new HttpError(403, "not your device");
  return dev;
}

async function getDevice(req, env, id) {
  const dev = await ownedDevice(req, env, id);
  return json({ device_id: id, spots: dev.spots });
}

async function putSpots(req, env, id) {
  const dev = await ownedDevice(req, env, id);
  const body = await readJson(req);
  dev.spots = validateSpots(body.spots);
  await putDev(env, id, dev);
  return json({ ok: true });
}

export function validateSpots(spots) {
  if (!Array.isArray(spots) || spots.length < 1 || spots.length > MAX_SPOTS)
    throw new HttpError(400, `pick 1 to ${MAX_SPOTS} spots`);
  return spots.map((s) => {
    const lat = Number(s.lat), lon = Number(s.lon), facing = Number(s.facing);
    if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) throw new HttpError(400, "bad coordinates");
    if (!(facing >= 0 && facing < 360)) throw new HttpError(400, "bad facing");
    const osId = String(s.openswells_id || "");
    if (!/^[a-z0-9-]{1,80}$/.test(osId)) throw new HttpError(400, "pick spots from the OpenSwells list");
    return {
      name: String(s.name || "Spot").slice(0, 23),
      openswells_id: osId,
      lat, lon, facing: Math.round(facing),
      tide_station: /^\d{7}$/.test(String(s.tide_station || "")) ? String(s.tide_station) : "",
      tide_name: String(s.tide_name || "").slice(0, 11),
    };
  });
}

// ---------- lookups ----------

async function tideStation(url, env, ctx) {
  const lat = Number(url.searchParams.get("lat")), lon = Number(url.searchParams.get("lon"));
  if (!isFinite(lat) || !isFinite(lon)) throw new HttpError(400, "lat and lon required");
  let list = await env.KV.get("noaa:stations", "json");
  if (!list) {
    const r = await fetch(NOAA_STATIONS);
    if (!r.ok) throw new HttpError(502, "NOAA unavailable");
    const data = await r.json();
    list = data.stations.map((s) => [s.id, s.name, +s.lat, +s.lng]);
    ctx.waitUntil(env.KV.put("noaa:stations", JSON.stringify(list), { expirationTtl: 7 * 86400 }));
  }
  let best = null;
  for (const [id, name, slat, slon] of list) {
    const d = haversineKm(lat, lon, slat, slon);
    if (!best || d < best.km) best = { id, name, km: d };
  }
  if (!best || best.km > 150) return json({ station: null });
  return json({ station: { id: best.id, name: best.name, km: Math.round(best.km * 10) / 10 } });
}

// Looked up once per spot location and cached, so OSM's Overpass API sees at
// most one request per new spot anyone picks.
async function facingLookup(url, env, ctx) {
  const lat = Number(url.searchParams.get("lat")), lon = Number(url.searchParams.get("lon"));
  if (!(Math.abs(lat) <= 90 && Math.abs(lon) <= 180)) throw new HttpError(400, "lat and lon required");
  const key = `facing2:${lat.toFixed(4)},${lon.toFixed(4)}`;
  const hit = await env.KV.get(key, "json");
  if (hit) return json(hit);
  const query = "data=" + encodeURIComponent(overpassQuery(lat.toFixed(5), lon.toFixed(5)));
  const tried = [];
  let data = null;
  for (const endpoint of OVERPASS) {
    try {
      const r = await fetch(endpoint, {
        method: "POST",
        headers: {
          "Content-Type": "application/x-www-form-urlencoded",
          Accept: "application/json",
          "User-Agent": "Duck-Dive/0.3 (surf display setup; +https://duckdive.andromedaarchive.net)",
        },
        body: query,
      });
      const text = r.ok ? await r.text() : "";
      let body = null;
      try { body = JSON.parse(text); } catch {}
      if (body && !body.remark) { data = body; break; }
      // Say what came back, so a busy or odd server is easy to tell apart.
      const why = body?.remark ? `: ${body.remark.slice(0, 80)}`
        : r.ok ? ` not JSON (${r.headers.get("content-type") || "?"}): ${text.replace(/\s+/g, " ").slice(0, 80)}` : "";
      tried.push(`${new URL(endpoint).host} ${r.status}${why}`);
    } catch (e) {
      tried.push(`${new URL(endpoint).host} ${e.message}`);
    }
  }
  if (!data) throw new HttpError(502, `coastline lookup unavailable (${tried.join("; ")})`);
  const ways = (data.elements || []).filter((e) => e.geometry).map((e) => e.geometry);
  const result = facingFromCoastline(lat, lon, ways) || { facing: null };
  ctx.waitUntil(env.KV.put(key, JSON.stringify(result), { expirationTtl: 90 * 86400 }));
  return json(result);
}

async function cachedProxy(target, ttl, ctx) {
  const cache = caches.default;
  const key = new Request(target);
  let res = await cache.match(key);
  if (!res) {
    const up = await fetch(target, { headers: { "User-Agent": "duck-dive/0.1" } });
    if (!up.ok) throw new HttpError(502, "upstream unavailable");
    res = new Response(up.body, up);
    res.headers.set("Cache-Control", `public, max-age=${ttl}`);
    ctx.waitUntil(cache.put(key, res.clone()));
  }
  return new Response(res.body, res);
}

// ---------- helpers ----------

// SURF-0000 is the website's demo code, so it is never given to a real display.
export const DEMO_CODE = "SURF-0000";

export function pairCodeFrom(n) {
  return `SURF-${String(1 + (n % 9999)).padStart(4, "0")}`;  // 0001-9999
}

async function newPairCode(env, id) {
  for (let i = 0; i < 10; i++) {
    const code = pairCodeFrom(crypto.getRandomValues(new Uint32Array(1))[0]);
    if (!(await env.KV.get(`pair:${code}`))) {
      await env.KV.put(`pair:${code}`, id, { expirationTtl: PAIR_TTL_S });
      return code;
    }
  }
  throw new HttpError(503, "try again");
}

export function normalizeCode(c) {
  const digits = String(c || "").replace(/\D/g, "");
  return digits.length === 4 ? `SURF-${digits}` : null;
}

export function haversineKm(a1, o1, a2, o2) {
  const r = Math.PI / 180, dA = (a2 - a1) * r, dO = (o2 - o1) * r;
  const h = Math.sin(dA / 2) ** 2 + Math.cos(a1 * r) * Math.cos(a2 * r) * Math.sin(dO / 2) ** 2;
  return 12742 * Math.asin(Math.sqrt(h));
}

const getDev = (env, id) => env.KV.get(`dev:${id}`, "json");
const putDev = (env, id, dev) => env.KV.put(`dev:${id}`, JSON.stringify(dev));

function bearer(req) {
  const h = req.headers.get("Authorization") || "";
  const t = h.startsWith("Bearer ") ? h.slice(7).trim() : "";
  if (!t) throw new HttpError(401, "missing token");
  return t;
}

async function readJson(req) {
  try { return await req.json(); } catch { throw new HttpError(400, "invalid JSON"); }
}

function randomToken(bytes) {
  return [...crypto.getRandomValues(new Uint8Array(bytes))].map((b) => b.toString(16).padStart(2, "0")).join("");
}

async function sha256(s) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  return [...new Uint8Array(d)].map((b) => b.toString(16).padStart(2, "0")).join("");
}

function json(obj, status = 200) {
  return new Response(JSON.stringify(obj), { status, headers: { "Content-Type": "application/json" } });
}

function cors(res) {
  const r = new Response(res.body, res);
  r.headers.set("Access-Control-Allow-Origin", "*");
  r.headers.set("Access-Control-Allow-Methods", "GET, POST, PUT, OPTIONS");
  r.headers.set("Access-Control-Allow-Headers", "Authorization, Content-Type");
  return r;
}
