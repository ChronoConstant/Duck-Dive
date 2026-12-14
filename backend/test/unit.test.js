import { test } from "node:test";
import assert from "node:assert/strict";
import { validateSpots, normalizeCode, haversineKm } from "../src/index.js";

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

test("facing: averages a kinked shore and ignores far-away coast", () => {
  // Shore bends: one segment faces SW (225), the next faces S (180) -> ~ between.
  const way = [{ lat: 37.905, lon: -122.705 }, { lat: 37.9, lon: -122.7 }, { lat: 37.9, lon: -122.694 }];
  const f = facingFromCoastline(37.8995, -122.7, [way]).facing;
  assert.ok(f > 180 && f < 225, `got ${f}`);
  // A far coastline (other side of a bay, facing north) must not count.
  const far = [{ lat: 37.88, lon: -122.69 }, { lat: 37.88, lon: -122.71 }];
  const g = facingFromCoastline(37.8995, -122.7, [way, far]).facing;
  assert.equal(g, f);
});

test("facing: no coastline -> null", () => {
  assert.equal(facingFromCoastline(37.9, -122.7, []), null);
});
