import { test } from "node:test";
import assert from "node:assert/strict";
import { validateSpots, normalizeCode, haversineKm } from "../src/index.js";

test("pair codes accept loose input", () => {
  assert.equal(normalizeCode("surf-0629"), "SURF-0629");
  assert.equal(normalizeCode(" 0629 "), "SURF-0629");
  assert.equal(normalizeCode("12345"), null);
});

test("spots are validated and defaulted", () => {
  const [s] = validateSpots([{ name: "Ocean Beach", lat: 37.755, lon: -122.52, facing: 270, tide_station: "9414290" }]);
  assert.deepEqual(s.surf_model, { default: [0.8, 1.0], by_direction: [] });
  assert.throws(() => validateSpots([]));
  assert.throws(() => validateSpots([{ lat: 99, lon: 0, facing: 0 }]));
  assert.throws(() => validateSpots(new Array(4).fill({ lat: 1, lon: 1, facing: 1 })));
});

test("distance", () => {
  assert.ok(Math.abs(haversineKm(37.755, -122.52, 37.8063, -122.4659) - 7.4) < 0.5);
});
