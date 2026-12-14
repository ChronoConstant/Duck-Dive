// Beach facing from OpenStreetMap coastline geometry.
//
// OSM draws natural=coastline ways with land on the LEFT and water on the
// RIGHT, so the seaward normal of a segment is its bearing + 90 degrees.
//
// 1. Drop small islets and sea stacks (closed rings under ISLET_M around):
//    a rock just off the beach would otherwise be the "nearest coast" and
//    point the beach back at the shore.
// 2. Take the shore points near the spot (the nearest, and any within
//    NEAR_SLACK_M more), and for each the shore's seaward normal, averaged
//    SMOOTH_M along the coastline either side.
// 3. Look out to sea: cast rays across the half circle around that normal and
//    measure how far each one travels before hitting land (capped at
//    FETCH_M). The facing is the fetch-weighted average of those directions,
//    i.e. where the open water is. On a straight beach this is the same as
//    the normal; in a cove it points out of the cove mouth, which is where
//    swell actually comes from. Of the candidate shores, the one facing the
//    most open water wins, so a lagoon bank behind a beach loses to the beach.

// Public Overpass servers, tried in order.
export const OVERPASS = [
  "https://overpass-api.de/api/interpreter",
  "https://overpass.private.coffee/api/interpreter",
  "https://maps.mail.ru/osm/tools/overpass/api/interpreter",
];
const SEARCH_M = 4000;  // fetch coastline this far from the spot
const SMOOTH_M = 300;   // shore normal is averaged over this radius
const ISLET_M = 3000;   // closed rings shorter than this are rocks/islets
const FETCH_M = 3000;   // rays look this far out to sea
const NEAR_SLACK_M = 300; // other shores this much farther than the nearest still count
const STEP_DEG = 5;

export function overpassQuery(lat, lon) {
  return `[out:json][timeout:20];way["natural"="coastline"](around:${SEARCH_M},${lat},${lon});out geom;`;
}

// ways: [[{lat, lon}, ...], ...] in OSM order. Returns {facing, distance_m} or null.
export function facingFromCoastline(lat, lon, ways) {
  // Local flat projection in metres around the spot (fine at this scale).
  const kx = 111320 * Math.cos((lat * Math.PI) / 180), ky = 110540;
  const xy = (p) => [(p.lon - lon) * kx, (p.lat - lat) * ky];

  const all = [], shore = [];
  for (const way of ways) {
    const pts = way.map(xy);
    const segs = [];
    let arc = 0;
    for (let i = 1; i < pts.length; i++) {
      const a = pts[i - 1], b = pts[i];
      const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
      if (len > 0) { segs.push({ a, b, len, arc0: arc, way: segs }); arc += len; }
    }
    const first = way[0], last = way[way.length - 1];
    const closed = way.length > 3 && first.lat === last.lat && first.lon === last.lon;
    all.push(...segs);                                    // everything blocks rays
    if (!(closed && arc < ISLET_M)) shore.push(...segs);  // islets can't be "the beach"
  }
  if (!shore.length) return null;

  // Candidate shore points: the nearest one, plus any other shore within
  // NEAR_SLACK_M of that distance (the other side of a sand spit, a lagoon
  // bank, the next cove over). Each is scored by how much open water it faces.
  const cands = [];
  let dmin = Infinity;
  for (const s of shore) {
    const p = closest(s, [0, 0]);
    s.near = p; s.d = Math.hypot(p[0], p[1]);
    dmin = Math.min(dmin, s.d);
  }
  for (const s of shore.filter((s) => s.d <= dmin + NEAR_SLACK_M).sort((a, b) => a.d - b.d)) {
    if (cands.some((c) => Math.hypot(c.p[0] - s.near[0], c.p[1] - s.near[1]) < 40)) continue;
    cands.push({ p: s.near, seg: s, d: s.d });
  }

  let best = null;
  for (const c of cands) {
    const n = shoreNormal(c.seg, c.p);
    if (!n) continue;
    const look = lookOut(c.p, n, all);
    // Prefer more open water; break near-ties toward the closer shore.
    const score = look.total - c.d * 20;
    if (!best || score > best.score) best = { score, look, d: c.d };
  }
  if (!best) return null;
  const facing = (Math.round((Math.atan2(best.look.vx, best.look.vy) * 180) / Math.PI) + 360) % 360;
  return { facing, distance_m: Math.round(best.d) };
}

// Seaward normal averaged along the same way, SMOOTH_M either side (by path
// distance, so the far bank of a thin spit doesn't get mixed in).
function shoreNormal(seg, p) {
  const at = seg.arc0 + Math.hypot(p[0] - seg.a[0], p[1] - seg.a[1]);
  let nx = 0, ny = 0;
  for (const s of seg.way) {
    if (s.arc0 > at + SMOOTH_M || s.arc0 + s.len < at - SMOOTH_M) continue;
    // Direction of travel rotated 90 degrees clockwise: the water side.
    nx += s.b[1] - s.a[1];
    ny += -(s.b[0] - s.a[0]);
  }
  const l = Math.hypot(nx, ny);
  return l < 1e-6 ? null : [nx / l, ny / l];
}

// Cast rays across the half circle around the normal from just off the shore.
function lookOut(p, n, segs) {
  const o = [p[0] + n[0] * 15, p[1] + n[1] * 15];
  const normalDeg = (Math.atan2(n[0], n[1]) * 180) / Math.PI;
  let vx = 0, vy = 0, total = 0;
  for (let d = -85; d <= 85; d += STEP_DEG) {
    const rad = ((normalDeg + d) * Math.PI) / 180;
    const dir = [Math.sin(rad), Math.cos(rad)];
    const fetch = rayHit(o, dir, segs);
    vx += dir[0] * fetch; vy += dir[1] * fetch; total += fetch;
  }
  if (Math.hypot(vx, vy) < 1) { vx = n[0]; vy = n[1]; }
  return { vx, vy, total };
}

// Distance along the ray to the first coastline crossing, capped at FETCH_M.
function rayHit(o, dir, segs) {
  let best = FETCH_M;
  for (const s of segs) {
    const ex = s.b[0] - s.a[0], ey = s.b[1] - s.a[1];
    const den = dir[0] * ey - dir[1] * ex;
    if (Math.abs(den) < 1e-9) continue;
    const wx = s.a[0] - o[0], wy = s.a[1] - o[1];
    const t = (wx * ey - wy * ex) / den;         // distance along the ray
    const u = (wx * dir[1] - wy * dir[0]) / den; // position along the segment
    if (t > 0 && t < best && u >= 0 && u <= 1) best = t;
  }
  return best;
}

function closest(s, p) {
  const [ax, ay] = s.a, [bx, by] = s.b;
  const t = Math.max(0, Math.min(1, ((p[0] - ax) * (bx - ax) + (p[1] - ay) * (by - ay)) / (s.len * s.len)));
  return [ax + t * (bx - ax), ay + t * (by - ay)];
}
