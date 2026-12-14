import { test } from "node:test";
import assert from "node:assert/strict";
import { validateSpots, normalizeCode, haversineKm, pairCodeFrom, DEMO_CODE } from "../src/index.js";

test("pair codes accept loose input", () => {
  assert.equal(normalizeCode("surf-0629"), "SURF-0629");
  assert.equal(normalizeCode(" 0629 "), "SURF-0629");
  assert.equal(normalizeCode("12345"), null);
});

test("spots are validated and defaulted", () => {
  const [s] = validateSpots([{ name: "Ocean Beach", openswells_id: "ocean-beach-usa-california-sf-marin",
    lat: 37.755, lon: -122.52, facing: 270, tide_station: "9414290" }]);
  assert.equal(s.openswells_id, "ocean-beach-usa-california-sf-marin");
  assert.equal(s.surf_model, undefined);
  assert.throws(() => validateSpots([{ name: "Pin", lat: 37.7, lon: -122.5, facing: 270 }]));
  assert.throws(() => validateSpots([]));
  assert.throws(() => validateSpots([{ openswells_id: "x", lat: 99, lon: 0, facing: 0 }]));
  assert.throws(() => validateSpots(new Array(4).fill({ openswells_id: "x", lat: 1, lon: 1, facing: 1 })));
});

test("distance", () => {
  assert.ok(Math.abs(haversineKm(37.755, -122.52, 37.8063, -122.4659) - 7.4) < 0.5);
});

import { facingFromCoastline } from "../src/facing.js";

test("facing: straight west-facing beach (land east, water west)", () => {
  // OSM: land on the left. Travelling north with water on the right means water is EAST.
  // For a west-facing beach travel SOUTH along the shore.
  const way = [{ lat: 37.77, lon: -122.51 }, { lat: 37.75, lon: -122.51 }, { lat: 37.73, lon: -122.51 }];
  const r = facingFromCoastline(37.75, -122.52, [way]);
  assert.equal(r.facing, 270);
  assert.ok(Math.abs(r.distance_m - 880) < 20);
});

test("facing: south-facing beach, segments split across ways", () => {
  // Travelling east with water on the right means water is SOUTH.
  const a = [{ lat: 37.9, lon: -122.72 }, { lat: 37.9, lon: -122.71 }];
  const b = [{ lat: 37.9, lon: -122.71 }, { lat: 37.9, lon: -122.70 }];
  assert.equal(facingFromCoastline(37.899, -122.71, [a, b]).facing, 180);
});

test("facing: averages a kinked shore", () => {
  // Shore bends: one segment faces SW (225), the next faces S (180) -> in between.
  const way = [{ lat: 37.905, lon: -122.705 }, { lat: 37.9, lon: -122.7 }, { lat: 37.9, lon: -122.694 }];
  const f = facingFromCoastline(37.8995, -122.7, [way]).facing;
  assert.ok(f > 180 && f < 225, `got ${f}`);
});

// A rock ring (counter-clockwise, land on the left) just off the spot.
function rock(lat, lon, r = 0.0004) {
  const pts = [];
  for (let i = 0; i <= 8; i++) {
    const a = (i % 8) * Math.PI / 4;
    pts.push({ lat: lat + r * Math.sin(a), lon: lon + r * Math.cos(a) });
  }
  return pts;
}

test("facing: a sea stack next to the spot doesn't flip the beach (Rodeo case)", () => {
  // West-facing beach along lon -122.539 (travel south), spot just offshore,
  // a rock 60 m NW of the spot: the rock is nearer than the beach.
  const beach = [{ lat: 37.86, lon: -122.539 }, { lat: 37.83, lon: -122.539 }, { lat: 37.80, lon: -122.539 }];
  const f = facingFromCoastline(37.8309, -122.5397, [beach, rock(37.8313, -122.5402)]).facing;
  assert.ok(f >= 255 && f <= 285, `got ${f}`);
});

test("facing: a cove faces out of its mouth", () => {
  // U-shaped cove open to the south; the spot sits near the back wall.
  // Water on the right of travel: up the west arm (water east), across the
  // back (water south), down the east arm (water west).
  const way = [
    { lat: 37.79, lon: -122.53 },
    { lat: 37.81, lon: -122.53 },
    { lat: 37.81, lon: -122.52 },
    { lat: 37.79, lon: -122.52 },
  ];
  // Spot near the back wall, in the middle.
  const r = facingFromCoastline(37.8095, -122.525, [way]);
  assert.ok(r.facing >= 170 && r.facing <= 190, `got ${r.facing}`);
});

test("facing: no coastline -> null", () => {
  assert.equal(facingFromCoastline(37.9, -122.7, []), null);
});

test("facing: a lagoon bank behind a sand-spit beach loses to the ocean side", () => {
  // Ocean coast faces west (travel south along lon -122.5395). A lagoon
  // (mapped as coastline, ~1.2 x 1 km) sits 60 m east,
  // so its banks are as close to the spot as the beach.
  const ocean = [{ lat: 37.86, lon: -122.5395 }, { lat: 37.80, lon: -122.5395 }];
  // Lagoon ring: water inside, so travel clockwise (water on the right).
  const L = [
    { lat: 37.8335, lon: -122.5388 }, { lat: 37.8335, lon: -122.525 },
    { lat: 37.8245, lon: -122.525 }, { lat: 37.8245, lon: -122.5388 },
    { lat: 37.8335, lon: -122.5388 },
  ];
  const f = facingFromCoastline(37.8309, -122.5392, [ocean, L]).facing;
  assert.ok(f >= 255 && f <= 285, `got ${f}`);
});

test("pair codes never collide with the demo code", () => {
  for (const n of [0, 9999, 19998, 4294967295, 12345]) {
    const c = pairCodeFrom(n);
    assert.match(c, /^SURF-\d{4}$/);
    assert.notEqual(c, DEMO_CODE);
  }
});
