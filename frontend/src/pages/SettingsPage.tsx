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
          <p>C++ 실행 옵션과 연결될 설정 항목의 UI 초안입니다.</p>
        </div>
        <span className="pill pending">LOCAL ONLY</span>
      </div>
      {query.error && <ErrorState message={query.error} onRetry={query.reload} />}
      {saveError && <ErrorState message={saveError} />}
      {!draft && query.loading && <div className="notice"><AlertOctagon size={17} /><span>설정을 불러오는 중입니다.</span></div>}
      {draft && <section className="panel settings-panel">
        <div className="panel-heading">
          <div>
            <h3><SlidersHorizontal size={17} /> AI 탐지 및 단속 기준</h3>
            <p>현재 값은 화면 상태이며 C++ 프로그램에 자동 반영되지 않습니다.</p>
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
        <div className="settings-actions">
          <span className="muted-text">저장 시 Mock 모드에서는 브라우저 메모리에, API 모드에서는 PUT /api/settings로 전달됩니다. C++ 프로세스에는 자동 반영되지 않습니다.</span>
          <button className="button primary" onClick={save}><Save size={16} /> 설정 저장</button>
        </div>
        {saved && <p className="success-text">설정 입력값을 저장했습니다. 실행 중인 C++ 탐지 프로세스에는 아직 자동으로 전달되지 않습니다.</p>}
      </section>}
    </div>
  );
}
