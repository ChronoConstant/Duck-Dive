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
