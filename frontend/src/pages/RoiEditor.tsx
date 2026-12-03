import { useEffect, useRef, useState, type MouseEvent } from "react";
import { CheckCircle2, Download, ImagePlus, MousePointer2, RotateCcw, Trash2, Upload } from "lucide-react";
import ErrorState from "../components/ErrorState";
import {
  allZones,
  dropClosingPoint,
  emptyRoi,
  hasEnforcement,
  nextZoneId,
  normalizeRoi,
  pointInRange,
  polygonError,
  validateRoiFile,
  zoneMeta,
  zonesOf
} from "../lib/roiValidate";
import { getLocationRoi, putLocationRoi, reviewLocationRoi } from "../services";
import type { RoiFile, RoiZone, ZoneType } from "../types";

const locationId = "B";

export default function RoiEditor() {
  const [imageUrl, setImageUrl] = useState("");
  const [imageSize, setImageSize] = useState<[number, number]>([1920, 1080]);
  const [roi, setRoi] = useState<RoiFile>(emptyRoi(1920, 1080));
  const [zoneType, setZoneType] = useState<ZoneType>("enforcement");
  const [zoneId, setZoneId] = useState("E1");
  const [idEdited, setIdEdited] = useState(false);
  const [draft, setDraft] = useState<[number, number][]>([]);
  const [stageReady, setStageReady] = useState(false);
  const [message, setMessage] = useState("원본 CCTV 이미지를 업로드한 뒤 단속 구역을 그려주세요.");
  const [serverError, setServerError] = useState("");
  const svgRef = useRef<SVGSVGElement>(null);

  const colored = zoneMeta.flatMap((meta) => zonesOf(roi, meta.target).map((zone) => ({
    ...zone,
    color: meta.color,
    label: meta.label
  })));
  const issues = stageReady ? validateRoiFile(roi) : [];

  useEffect(() => {
    if (idEdited) return;
    const suggestion = nextZoneId(zoneType, roi);
    setZoneId((current) => (current === suggestion ? current : suggestion));
  }, [zoneType, roi, idEdited]);

  useEffect(() => {
    const onKey = (event: KeyboardEvent) => {
      const tag = (event.target as HTMLElement | null)?.tagName;
      if (tag === "INPUT" || tag === "TEXTAREA" || tag === "SELECT") return;
      if (event.key === "Escape") setDraft([]);
      if ((event.key === "Backspace" || event.key === "u") && draft.length > 0) {
        event.preventDefault();
        setDraft((points) => points.slice(0, -1));
      }
    };
    window.addEventListener("keydown", onKey);
    return () => window.removeEventListener("keydown", onKey);
  }, [draft.length]);

  const onImage = (file?: File) => {
    if (!file) return;
    const url = URL.createObjectURL(file);
    const img = new Image();
    img.onload = () => {
      setImageUrl((current) => {
        if (current) URL.revokeObjectURL(current);
        return url;
      });
      setImageSize([img.naturalWidth, img.naturalHeight]);
      setRoi(emptyRoi(img.naturalWidth, img.naturalHeight));
      setDraft([]);
      setIdEdited(false);
      setStageReady(true);
      setServerError("");
      setMessage(`원본 이미지 ${img.naturalWidth}×${img.naturalHeight}`);
    };
    img.onerror = () => {
      URL.revokeObjectURL(url);
      setMessage("이미지를 읽지 못했습니다.");
    };
    img.src = url;
  };

  const applyDocument = (next: RoiFile, note: string) => {
    const normalized = { ...normalizeRoi(next), reviewed: false as const };
    setRoi(normalized);
    setImageSize(normalized.image_size);
    setDraft([]);
    setIdEdited(false);
    setStageReady(normalized.image_size[0] > 0 && normalized.image_size[1] > 0);
    setMessage(note);
  };

  const pointFromEvent = (event: MouseEvent<SVGSVGElement>): [number, number] => {
    const svg = svgRef.current;
    if (!svg) return [0, 0];
    const rect = svg.getBoundingClientRect();
    const x = rect.width ? ((event.clientX - rect.left) / rect.width) * imageSize[0] : 0;
    const y = rect.height ? ((event.clientY - rect.top) / rect.height) * imageSize[1] : 0;
    return [
      Math.min(imageSize[0], Math.max(0, Math.round(x))),
      Math.min(imageSize[1], Math.max(0, Math.round(y)))
    ];
  };

  const addPoint = (event: MouseEvent<SVGSVGElement>) => {
    if (!stageReady) return;
    setDraft((points) => [...points, pointFromEvent(event)]);
  };

  const finish = () => {
    const closed = dropClosingPoint(draft);
    const error = polygonError(closed.points);
    if (error) {
      setMessage(error);
      return;
    }
    if (closed.points.some((point) => !pointInRange(point, imageSize[0], imageSize[1]))) {
      setMessage(`ROI 범위 초과: ${zoneId.trim() || "(id 없음)"}`);
      return;
    }
    const id = zoneId.trim();
    if (!id) {
      setMessage("구역 ID를 입력하세요.");
      return;
    }
    if (allZones(roi).some((zone) => zone.id === id)) {
      setMessage(`중복 ROI ID: ${id}`);
      return;
    }
    const meta = zoneMeta.find((item) => item.type === zoneType)!;
    const zone: RoiZone = { id, type: zoneType, polygon: closed.points };
    setRoi((current) => ({
      ...current,
      image_size: imageSize,
      reviewed: false,
      [meta.target]: [...current[meta.target], zone]
    }));
    setDraft([]);
    setIdEdited(false);
    setMessage(closed.dropped
      ? "시작점 8px 이내의 닫기용 점을 제거한 뒤 구역을 추가했습니다. 저장 전 원본 영상과 영역이 일치하는지 검토하세요."
      : "구역을 추가했습니다. 저장 전 원본 영상과 영역이 일치하는지 검토하세요.");
  };

  const removeZone = (id: string, type: ZoneType) => {
    const meta = zoneMeta.find((item) => item.type === type)!;
    setRoi((current) => ({
      ...current,
      reviewed: false,
      [meta.target]: current[meta.target].filter((zone) => zone.id !== id)
    }));
  };

  const guardForSave = () => {
    if (!stageReady) {
      setMessage("먼저 원본 이미지를 업로드하세요.");
      return null;
    }
    const output: RoiFile = { ...roi, image_size: imageSize, reviewed: false };
    const errors = validateRoiFile(output);
    if (errors.length) {
      setMessage(errors[0]);
      return null;
    }
    if (!hasEnforcement(output)) {
      setMessage("단속 구역(enforcement 또는 outside_line)을 하나 이상 추가하세요.");
      return null;
    }
    return output;
  };

  const download = () => {
    const output = guardForSave();
    if (!output) return;
    const blob = new Blob([JSON.stringify(output, null, 2)], { type: "application/json" });
    const url = URL.createObjectURL(blob);
    const link = document.createElement("a");
    link.href = url;
    link.download = "roi.json";
    link.click();
    URL.revokeObjectURL(url);
    setMessage("roi.json을 다운로드했습니다. reviewed=false 이므로 운영 전 원본 영상을 검토해야 하며, 검증 실행은 --allow-draft-roi가 필요합니다. buildZones()가 종횡비·교차·범위·중복 ID를 다시 검사합니다.");
  };

  const reviewServer = async () => {
    try {
      const stored = await reviewLocationRoi(locationId);
      setRoi(stored);
      setServerError("");
      setMessage("검토를 완료했습니다. runtime/roi_B.json의 reviewed가 true입니다. C++은 이 파일로 초안 옵션 없이 실행할 수 있습니다.");
    } catch (err) {
      const text = err instanceof Error ? err.message : "검토 완료 처리에 실패했습니다.";
      setServerError(text);
      setMessage(text);
    }
  };

  const saveServer = async () => {
    const output = guardForSave();
    if (!output) return;
    try {
      const stored = await putLocationRoi(locationId, output);
      setRoi(stored);
      setServerError("");
      setMessage("ROI를 서버 저장소에 반영했습니다. 검토 완료를 누르기 전에는 reviewed가 false입니다.");
    } catch (err) {
      const text = err instanceof Error ? err.message : "ROI 저장에 실패했습니다.";
      setServerError(text);
      setMessage(text);
    }
  };

  const loadServer = async () => {
    try {
      const loaded = await getLocationRoi(locationId);
      applyDocument(loaded, `장소 ${locationId} ROI를 불러왔습니다. 저장 문서는 reviewed=false입니다. 배경 이미지가 없으면 좌표만 표시됩니다.`);
      setServerError("");
    } catch (err) {
      setServerError(err instanceof Error ? err.message : "ROI를 불러오지 못했습니다.");
    }
  };

  const importJson = async (file?: File) => {
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text()) as unknown;
      const loaded = normalizeRoi(parsed);
      if (!(loaded.image_size[0] > 0) || !(loaded.image_size[1] > 0)) {
        setMessage("ROI에 image_size=[원본너비,원본높이]가 필요합니다.");
        return;
      }
      applyDocument(loaded, "JSON을 불러왔습니다. reviewed는 false로 맞췄고, 아래 검사 메시지는 buildZones()와 같은 규칙입니다.");
    } catch {
      setMessage("ROI JSON을 읽지 못했습니다.");
    }
  };

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>ROI 구역 편집기</h2>
          <p>원본 영상 위에 다각형을 그려 주차·단속·제외 구역을 정의합니다.</p>
        </div>
        <label className="button primary">
          <ImagePlus size={16} /> 원본 이미지 업로드
          <input type="file" accept="image/*" hidden onChange={(event) => onImage(event.target.files?.[0])} />
        </label>
      </div>
      {serverError && <ErrorState message={serverError} />}
      <div className="roi-layout">
        <section className="panel roi-canvas-panel">
          <div className="panel-heading">
            <div>
              <h3>영상 좌표 편집</h3>
              <p>원본 크기 {imageSize[0]} × {imageSize[1]} px · JSON에는 이 픽셀 좌표가 저장됩니다</p>
            </div>
            <span className="pill pending">DRAFT</span>
          </div>
          <div className="roi-stage">
            {stageReady ? (
              <div className={`roi-image-wrap ${imageUrl ? "" : "blank"}`} style={imageUrl ? undefined : { aspectRatio: `${imageSize[0]} / ${imageSize[1]}` }}>
                {imageUrl && <img src={imageUrl} alt="ROI 원본" draggable={false} />}
                <svg ref={svgRef} viewBox={`0 0 ${imageSize[0]} ${imageSize[1]}`} preserveAspectRatio="none" onClick={addPoint} onContextMenu={(event) => { event.preventDefault(); setDraft((points) => points.slice(0, -1)); }}>
                  {colored.map((zone) => (
                    <g key={zone.id}>
                      <polygon points={zone.polygon.map((point) => point.join(",")).join(" ")} fill={zone.color} fillOpacity={0.18} stroke={zone.color} strokeWidth={4} vectorEffect="non-scaling-stroke" />
                      <text x={zone.polygon[0]?.[0] || 0} y={(zone.polygon[0]?.[1] || 0) - 8} fill={zone.color} fontSize="28">{zone.id}</text>
                    </g>
                  ))}
                  {draft.length > 0 && (
                    <>
                      <polyline points={draft.map((point) => point.join(",")).join(" ")} fill="none" stroke="#38bdf8" strokeWidth="4" vectorEffect="non-scaling-stroke" />
                      {draft.map((point, index) => <circle key={`${point[0]}-${point[1]}-${index}`} cx={point[0]} cy={point[1]} r="7" fill="#38bdf8" />)}
                    </>
                  )}
                </svg>
              </div>
            ) : (
              <div className="video-placeholder">
                <ImagePlus size={38} />
                <b>ROI 기준 이미지를 업로드하세요</b>
                <span>가능하면 실제 CCTV와 동일한 해상도의 프레임을 사용하세요.</span>
              </div>
            )}
          </div>
          <div className="video-toolbar">
            <button className="button secondary" onClick={() => onImageFromSample()}>
              <ImagePlus size={15} /> 샘플 프레임
            </button>
            <label className="button secondary">
              <Upload size={15} /> JSON 불러오기
              <input type="file" accept="application/json,.json" hidden onChange={(event) => importJson(event.target.files?.[0])} />
            </label>
            <button className="button secondary" onClick={() => setDraft([])}><RotateCcw size={15} /> 현재 도형 취소</button>
            <button className="button secondary" onClick={() => setDraft((points) => points.slice(0, -1))}><Trash2 size={15} /> 마지막 점 취소</button>
            <button className="button primary" disabled={draft.length < 3} onClick={finish}><CheckCircle2 size={15} /> 다각형 완성</button>
          </div>
          <p className="helper-text">이미지를 클릭해 꼭짓점을 추가하고, 다각형 완성 버튼을 누르세요. 마지막 점에서 시작점으로 자동 연결됩니다. 시작점 8px 이내를 다시 찍으면 닫기용 점으로 보고 저장 시 제거합니다. 우클릭 또는 Backspace로 마지막 점을 취소합니다.</p>
        </section>
        <aside className="panel roi-tools">
          <div className="panel-heading">
            <div>
              <h3>구역 속성</h3>
              <p>추가할 구역의 유형 선택</p>
            </div>
            <MousePointer2 size={18} />
          </div>
          <div className="zone-options">
            {zoneMeta.map((meta) => (
              <button key={meta.type} className={`zone-option ${zoneType === meta.type ? "selected" : ""}`} onClick={() => { setZoneType(meta.type); setIdEdited(false); }}>
                <i style={{ background: meta.color }} />
                <span>{meta.label}</span>
                <small>{meta.type}</small>
              </button>
            ))}
          </div>
          <div className="divider-line" />
          <label className="zone-id">
            <span className="section-label">구역 ID</span>
            <input value={zoneId} onChange={(event) => { setZoneId(event.target.value); setIdEdited(true); }} />
          </label>
          <div className="section-label">등록된 구역 ({colored.length})</div>
          {colored.length === 0 && <p className="empty-small">아직 등록된 구역이 없습니다.</p>}
          {colored.map((zone) => (
            <div className="zone-row" key={zone.id}>
              <i style={{ background: zone.color }} />
              <div>
                <b>{zone.label}</b>
                <small>{zone.id} · {zone.polygon.length}개 꼭짓점</small>
              </div>
              <button className="icon-button" onClick={() => removeZone(zone.id, zone.type)} aria-label="구역 삭제"><Trash2 size={15} /></button>
            </div>
          ))}
          <div className="divider-line" />
          <div className="roi-meta">
            <span>검토 상태</span>
            <b className={roi.reviewed ? "" : "warning-text"}>{roi.reviewed ? "검토 완료 (reviewed=true)" : "미검토 (reviewed=false)"}</b>
          </div>
          <button className="button primary full" onClick={download}><Download size={16} /> ROI JSON 다운로드</button>
          <div className="video-toolbar" style={{ padding: "10px 0 0" }}>
            <button className="button secondary" onClick={loadServer}>서버에서 불러오기</button>
            <button className="button secondary" onClick={saveServer}>서버에 저장</button>
            <button className="button secondary" onClick={reviewServer}>검토 완료</button>
          </div>
          <p className="helper-text">{message}</p>
          {issues.length > 0 && <ul className="issue-list">{issues.map((issue) => <li key={issue}>{issue}</li>)}</ul>}
        </aside>
      </div>
    </div>
  );

  async function onImageFromSample() {
    const response = await fetch("/sample-frame.png");
    if (!response.ok) {
      setMessage("샘플 프레임을 불러오지 못했습니다.");
      return;
    }
    const blob = await response.blob();
    onImage(new File([blob], "sample-frame.png", { type: "image/png" }));
  }
}
