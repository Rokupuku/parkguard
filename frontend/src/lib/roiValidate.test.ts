import assert from "node:assert/strict";
import { dropClosingPoint, isSimplePolygon, validateRoiFile } from "./roiValidate.ts";
import type { RoiFile } from "../types/index.ts";

function file(zones: RoiFile["enforcement_zones"], extra: Partial<RoiFile> = {}): RoiFile {
  return {
    image_size: [100, 100],
    reviewed: false,
    parking_spots: [],
    restricted_zones: [],
    enforcement_zones: zones,
    ignored_zones: [],
    ...extra
  };
}

const square = { id: "E1", type: "enforcement" as const, polygon: [[0, 0], [100, 0], [100, 100], [0, 100]] as [number, number][] };
assert.deepEqual(validateRoiFile(file([square])), []);
assert.equal(isSimplePolygon([[0, 0], [10, 0], [0, 10], [10, 10]]), false);

const outside = { ...square, polygon: [[0, 0], [101, 0], [101, 10], [0, 10]] as [number, number][] };
assert.ok(validateRoiFile(file([outside])).some((message) => message.includes("범위 초과")));

const closed = {
  ...square,
  polygon: [[0, 0], [50, 0], [50, 50], [0, 50], [2, 2]] as [number, number][]
};
const dropped = dropClosingPoint(closed.polygon);
assert.equal(dropped.dropped, true);
assert.equal(isSimplePolygon(dropped.points), true);

const touching = {
  ...square,
  polygon: [[0, 0], [10, 0], [10, 10], [5, 0], [0, 10]] as [number, number][]
};
assert.equal(isSimplePolygon(touching.polygon), false);

const duplicate = file(
  [square, { ...square, id: "E1", polygon: [[0, 0], [10, 0], [10, 10]] }],
  { parking_spots: [{ id: "E1", type: "inside_line", polygon: [[1, 1], [2, 1], [2, 2]] }] }
);
assert.ok(validateRoiFile(duplicate).some((message) => message.includes("중복 ROI ID")));
assert.ok(validateRoiFile(file([], { image_size: [0, 10] })).some((message) => message.includes("image_size")));

console.log("roiValidate ok");
