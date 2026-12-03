import type { Polygon, RoiFile, RoiZone, ZoneTarget, ZoneType } from "../types";

type Pt = [number, number];

export const zoneMeta: { type: ZoneType; label: string; color: string; target: ZoneTarget; prefix: string }[] = [
  { type: "inside_line", label: "주차 구역", color: "#22c55e", target: "parking_spots", prefix: "P" },
  { type: "outside_line", label: "제한 구역", color: "#f59e0b", target: "restricted_zones", prefix: "R" },
  { type: "enforcement", label: "단속 구역", color: "#ef4444", target: "enforcement_zones", prefix: "E" },
  { type: "ignore", label: "제외 구역", color: "#a78bfa", target: "ignored_zones", prefix: "I" }
];

const expectedType: Record<ZoneTarget, ZoneType> = {
  parking_spots: "inside_line",
  restricted_zones: "outside_line",
  enforcement_zones: "enforcement",
  ignored_zones: "ignore"
};

export function emptyRoi(width: number, height: number): RoiFile {
  return {
    image_size: [width, height],
    reviewed: false,
    parking_spots: [],
    restricted_zones: [],
    enforcement_zones: [],
    ignored_zones: []
  };
}

export function zonesOf(file: RoiFile, target: ZoneTarget): RoiZone[] {
  return file[target];
}

export function allZones(file: RoiFile): RoiZone[] {
  return zoneMeta.flatMap((meta) => file[meta.target]);
}

function cross(o: Pt, a: Pt, b: Pt) {
  return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

function onSeg(a: Pt, b: Pt, p: Pt) {
  return Math.min(a[0], b[0]) - 1e-9 <= p[0] && p[0] <= Math.max(a[0], b[0]) + 1e-9
    && Math.min(a[1], b[1]) - 1e-9 <= p[1] && p[1] <= Math.max(a[1], b[1]) + 1e-9;
}

/** roi.cpp segIntersect. 꼭짓점에서 닿기만 해도 교차다. */
export function segmentsIntersect(a: Pt, b: Pt, c: Pt, d: Pt) {
  const d1 = cross(a, b, c);
  const d2 = cross(a, b, d);
  const d3 = cross(c, d, a);
  const d4 = cross(c, d, b);
  if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) return true;
  if (d1 === 0 && onSeg(a, b, c)) return true;
  if (d2 === 0 && onSeg(a, b, d)) return true;
  if (d3 === 0 && onSeg(c, d, a)) return true;
  if (d4 === 0 && onSeg(c, d, b)) return true;
  return false;
}

/** roi.cpp isSimplePolygon. 이웃한 변은 꼭짓점을 공유하므로 검사에서 뺀다. */
export function isSimplePolygon(points: Polygon) {
  const n = points.length;
  if (n < 3) return false;
  let area = 0;
  for (let i = 0; i < n; i += 1) {
    const a = points[i];
    const b = points[(i + 1) % n];
    area += a[0] * b[1] - b[0] * a[1];
  }
  if (Math.abs(area) < 1e-9) return false;
  for (let i = 0; i < n; i += 1) {
    for (let j = i + 1; j < n; j += 1) {
      if (j === i + 1 || (i === 0 && j === n - 1)) continue;
      if (segmentsIntersect(points[i], points[(i + 1) % n], points[j], points[(j + 1) % n])) return false;
    }
  }
  return true;
}

/** 시작점 8px 이내의 닫기용 점은 도형을 꼬이게 하므로 저장 전에 제거한다. */
export function dropClosingPoint(points: Polygon): { points: Polygon; dropped: boolean } {
  if (points.length > 3) {
    const first = points[0];
    const last = points[points.length - 1];
    if (Math.hypot(first[0] - last[0], first[1] - last[1]) < 8) {
      return { points: points.slice(0, -1), dropped: true };
    }
  }
  return { points, dropped: false };
}

export function polygonError(points: Polygon) {
  if (points.length < 3) return "꼭짓점이 3개 이상이어야 합니다.";
  let area = 0;
  for (let i = 0; i < points.length; i += 1) {
    const a = points[i];
    const b = points[(i + 1) % points.length];
    area += a[0] * b[1] - b[0] * a[1];
  }
  if (Math.abs(area) < 1e-9) return "다각형 면적이 0입니다.";
  if (!isSimplePolygon(points)) return "다각형의 변이 교차합니다.";
  return "";
}

export function pointInRange(point: Pt, width: number, height: number) {
  return point[0] >= 0 && point[1] >= 0 && point[0] <= width && point[1] <= height;
}

export function nextZoneId(type: ZoneType, file: RoiFile) {
  const prefix = zoneMeta.find((meta) => meta.type === type)?.prefix ?? "Z";
  const used = new Set(allZones(file).map((zone) => zone.id));
  let n = 1;
  while (used.has(`${prefix}${n}`)) n += 1;
  return `${prefix}${n}`;
}

/**
 * buildZones()가 다시 하는 검사 중, 영상 프레임 없이 확인할 수 있는 항목.
 * 종횡비는 원본 영상과 image_size를 맞춰야 하며 엔진이 실행 시 한 번 더 본다.
 */
export function validateRoiFile(file: RoiFile): string[] {
  const errors: string[] = [];
  const [width, height] = file.image_size;
  if (!(width > 0) || !(height > 0)) {
    errors.push("ROI에 image_size=[원본너비,원본높이]가 필요합니다.");
    return errors;
  }
  const seen = new Set<string>();
  (Object.keys(expectedType) as ZoneTarget[]).forEach((target) => {
    file[target].forEach((zone) => {
      const id = zone.id?.trim() ?? "";
      if (!id) {
        errors.push("ROI ID가 비어 있습니다.");
        return;
      }
      if (seen.has(id)) errors.push(`중복 ROI ID: ${id}`);
      seen.add(id);
      if (zone.type !== expectedType[target]) {
        errors.push(`구역 ${id}의 type이 배열과 다릅니다. 기대값 ${expectedType[target]}, 실제 ${zone.type}`);
      }
      const poly = dropClosingPoint(zone.polygon).points;
      if (!isSimplePolygon(poly)) errors.push(`유효하지 않은 ROI 폴리곤(점 순서/교차): ${id}`);
      if (poly.some((point) => !pointInRange(point, width, height))) errors.push(`ROI 범위 초과: ${id}`);
    });
  });
  return errors;
}

export function hasEnforcement(file: RoiFile) {
  return file.enforcement_zones.length > 0 || file.restricted_zones.length > 0;
}

function asPolygon(value: unknown): Polygon | null {
  if (!Array.isArray(value) || value.length < 3) return null;
  const points: Polygon = [];
  for (const item of value) {
    if (!Array.isArray(item) || item.length < 2) return null;
    const x = Number(item[0]);
    const y = Number(item[1]);
    if (!Number.isFinite(x) || !Number.isFinite(y)) return null;
    points.push([x, y]);
  }
  return points;
}

function asZones(value: unknown, fallback: ZoneType): RoiZone[] {
  if (!Array.isArray(value)) return [];
  return value.flatMap((item) => {
    if (!item || typeof item !== "object") return [];
    const row = item as Record<string, unknown>;
    const polygon = asPolygon(row.polygon);
    if (!polygon) return [];
    const type = typeof row.type === "string" && row.type ? row.type : fallback;
    return [{ id: String(row.id ?? ""), type: type as ZoneType, polygon }];
  });
}

/** 엔진이 없는 키는 빈 배열로 읽는다. 초안 저장은 reviewed=false, 검토 완료만 true다. */
export function normalizeRoi(raw: unknown, fallbackSize: [number, number] = [0, 0]): RoiFile {
  const row = raw && typeof raw === "object" ? raw as Record<string, unknown> : {};
  const size = Array.isArray(row.image_size) ? row.image_size : fallbackSize;
  const width = Number(size[0]);
  const height = Number(size[1]);
  return {
    image_size: [Number.isFinite(width) ? width : 0, Number.isFinite(height) ? height : 0],
    reviewed: row.reviewed === true,
    parking_spots: asZones(row.parking_spots, "inside_line"),
    restricted_zones: asZones(row.restricted_zones, "outside_line"),
    enforcement_zones: asZones(row.enforcement_zones, "enforcement"),
    ignored_zones: asZones(row.ignored_zones, "ignore")
  };
}
