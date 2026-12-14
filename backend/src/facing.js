// Beach facing from OpenStreetMap coastline geometry.
//
// OSM draws natural=coastline ways with land on the LEFT and water on the
// RIGHT, so the seaward normal of a segment is its bearing + 90 degrees.
// We find the coastline point nearest the spot, then average the seaward
// normals of all segments within SMOOTH_M of it (weighted by length), which
// irons out rocks and small kinks and gives the direction the beach faces.

// Public Overpass servers, tried in order.
export const OVERPASS = [
  "https://overpass-api.de/api/interpreter",
  "https://overpass.private.coffee/api/interpreter",
  "https://maps.mail.ru/osm/tools/overpass/api/interpreter",
];
const SEARCH_M = 3000;  // look for coastline this far from the spot
const SMOOTH_M = 400;   // average the shore over this radius

export function overpassQuery(lat, lon) {
  return `[out:json][timeout:20];way["natural"="coastline"](around:${SEARCH_M},${lat},${lon});out geom;`;
}

// ways: [[{lat, lon}, ...], ...] in OSM order. Returns {facing, distance_m} or null.
export function facingFromCoastline(lat, lon, ways) {
  // Local flat projection in metres around the spot (fine at this scale).
  const kx = 111320 * Math.cos((lat * Math.PI) / 180), ky = 110540;
  const xy = (p) => [(p.lon - lon) * kx, (p.lat - lat) * ky];

  const segs = [];
  for (const way of ways) {
    for (let i = 1; i < way.length; i++) {
      const a = xy(way[i - 1]), b = xy(way[i]);
      const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
      if (len > 0) segs.push({ a, b, len });
    }
  }
  if (!segs.length) return null;

  // Nearest point on the coastline to the spot (the spot is at 0,0).
  let near = null;
  for (const s of segs) {
    const p = closest(s, [0, 0]);
    const d = Math.hypot(p[0], p[1]);
    if (!near || d < near.d) near = { d, p };
  }

  // Length-weighted seaward normal of the shore around that point.
  let sx = 0, sy = 0;
  for (const s of segs) {
    const q = closest(s, near.p);
    if (Math.hypot(q[0] - near.p[0], q[1] - near.p[1]) > SMOOTH_M) continue;
    const dx = (s.b[0] - s.a[0]) / s.len, dy = (s.b[1] - s.a[1]) / s.len;
    // Rotate the direction of travel 90 degrees clockwise: water side.
    sx += dy * s.len;
    sy += -dx * s.len;
  }
  if (Math.hypot(sx, sy) < 1e-6) return null;
  // Compass bearing: 0 = north, 90 = east (x = east, y = north).
  const facing = (Math.round((Math.atan2(sx, sy) * 180) / Math.PI) + 360) % 360;
  return { facing, distance_m: Math.round(near.d) };
}

function closest(s, p) {
  const [ax, ay] = s.a, [bx, by] = s.b;
  const t = Math.max(0, Math.min(1, ((p[0] - ax) * (bx - ax) + (p[1] - ay) * (by - ay)) / (s.len * s.len)));
  return [ax + t * (bx - ax), ay + t * (by - ay)];
}
