import { useEffect, useState } from "react";
import { AlertOctagon, Save, SlidersHorizontal } from "lucide-react";
import ErrorState from "../components/ErrorState";
import { useApiQuery } from "../hooks/useApiQuery";
import { getSettings, putSettings } from "../services";
import { initialSettings } from "../services/mockData";
import type { InferenceBackend, Settings } from "../types";

export default function SettingsPage() {
  const query = useApiQuery(getSettings);
  const [draft, setDraft] = useState<Settings | null>(null);
  const [saved, setSaved] = useState(false);
  const [saveError, setSaveError] = useState("");

  useEffect(() => {
    if (query.data) setDraft(query.data);
  }, [query.data]);

  const update = (patch: Partial<Settings>) => {
    setSaved(false);
    setDraft((current) => ({ ...(current ?? initialSettings), ...patch }));
  };

  const save = async () => {
    if (!draft) return;
    setSaveError("");
    setSaved(false);
    try {
      const stored = await putSettings(draft);
      setDraft(stored);
      setSaved(true);
    } catch (err) {
      setSaveError(err instanceof Error ? err.message : "설정을 저장하지 못했습니다.");
    }
  };

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>탐지 시스템 설정</h2>
          <p>탐지 기준과 영상 소스를 서버에 저장합니다.</p>
        </div>
        <span className="pill pending">SERVER</span>
      </div>
      {query.error && <ErrorState message={query.error} onRetry={query.reload} />}
      {saveError && <ErrorState message={saveError} />}
      {!draft && query.loading && <div className="notice"><AlertOctagon size={17} /><span>설정을 불러오는 중입니다.</span></div>}
      {draft && <section className="panel settings-panel">
        <div className="panel-heading">
          <div>
            <h3><SlidersHorizontal size={17} /> AI 탐지 및 단속 기준</h3>
            <p>저장하면 서버 기록과 runtime/engine.json에 남습니다. 영상 주소를 넣으면 그 영상을 분석합니다.</p>
          </div>
        </div>
        <div className="setting-row">
          <div>
            <b>탐지 신뢰도 기준 (--conf)</b>
            <small>낮을수록 더 많은 객체가 탐지될 수 있습니다.</small>
          </div>
          <div className="setting-control">
            <input type="range" min={0.1} max={0.95} step={0.05} value={draft.confThreshold} onChange={(event) => update({ confThreshold: Number(event.target.value) })} />
            <strong>{draft.confThreshold.toFixed(2)}</strong>
          </div>
        </div>
        <div className="setting-row">
          <div>
            <b>정차 판정 시간 (--dwell)</b>
            <small>코드의 outsideDwellSeconds와 연동할 값입니다.</small>
          </div>
          <div className="setting-control">
            <input type="number" min={1} max={600} value={draft.dwellSeconds} onChange={(event) => update({ dwellSeconds: Number(event.target.value) })} />
            <strong>초</strong>
          </div>
        </div>
        <div className="setting-row">
          <div>
            <b>화면 가장자리 여백 (--edge-margin)</b>
            <small>1920px 폭 기준 픽셀 단위</small>
          </div>
          <div className="setting-control">
            <input type="number" min={0} max={100} value={draft.edgeMarginPx} onChange={(event) => update({ edgeMarginPx: Number(event.target.value) })} />
            <strong>px</strong>
          </div>
        </div>
        <div className="setting-row">
          <div>
            <b>추론 백엔드 (--backend)</b>
            <small>실제 설치 환경에서 지원 여부를 확인해야 합니다.</small>
          </div>
          <select value={draft.backend} onChange={(event) => update({ backend: event.target.value as InferenceBackend })}>
            <option value="opencv">OpenCV CPU</option>
            <option value="openvino">OpenVINO</option>
            <option value="cuda">CUDA</option>
          </select>
        </div>
        <div className="setting-row">
          <div>
            <b>영상 소스 주소</b>
            <small>파일 경로, http, rtsp 주소를 넣으면 서버가 그 영상을 분석해 모니터링과 단속 기록에 반영합니다. 비우면 중지됩니다.</small>
          </div>
          <input value={draft.streamUrl ?? ""} placeholder="rtsp:// 또는 영상 파일 경로" onChange={(event) => update({ streamUrl: event.target.value })} />
        </div>
        <div className="settings-actions">
          <span className="muted-text">신뢰도, 정차 시간, 영상 주소는 서버에 저장되고 runtime/engine.json에도 기록됩니다.</span>
          <button className="button primary" onClick={save}><Save size={16} /> 설정 저장</button>
        </div>
        {saved && <p className="success-text">설정을 저장했습니다. 영상 주소가 있으면 서버 분석이 그 영상으로 바뀌고, C++ 실행 시 runtime/engine.json 값을 사용합니다.</p>}
      </section>}
    </div>
  );
}
