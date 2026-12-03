import { useEffect, useState } from "react";
import { Eye, FileVideo, Search } from "lucide-react";
import ErrorState from "../components/ErrorState";
import { useApiQuery } from "../hooks/useApiQuery";
import { getAlert, getAlerts, API_BASE } from "../services";
import type { AlertEvent } from "../types";

const statusText = { sent: "전송 완료", pending: "대기", failed: "실패" };

export default function Alerts() {
  const query = useApiQuery(getAlerts, 3000);
  const [queryText, setQueryText] = useState("");
  const [selected, setSelected] = useState<AlertEvent | null>(null);
  const [detailError, setDetailError] = useState("");
  const rows = query.data ?? [];
  const filtered = rows.filter((row) => `${row.eventId} ${row.locationId} ${row.trackId}`.toLowerCase().includes(queryText.toLowerCase()));

  useEffect(() => {
    if (!selected) return;
    let alive = true;
    getAlert(selected.eventId)
      .then((detail) => { if (alive) setSelected(detail); })
      .catch((err: unknown) => { if (alive) setDetailError(err instanceof Error ? err.message : "상세 정보를 불러오지 못했습니다."); });
    return () => { alive = false; };
  }, [selected?.eventId]);

  const open = (row: AlertEvent) => {
    setDetailError("");
    setSelected(row);
  };

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>단속 이벤트 기록</h2>
          <p>단속 이벤트와 증거 데이터 처리 상태를 확인합니다.</p>
        </div>
        <span className="date-chip">{rows.length}개 이벤트</span>
      </div>
      {query.error && <ErrorState message={query.error} onRetry={query.reload} />}
      <section className="panel">
        <div className="filter-bar">
          <div className="search-box">
            <Search size={16} />
            <input placeholder="사건 ID, 장소, 차량 ID 검색" value={queryText} onChange={(event) => setQueryText(event.target.value)} />
          </div>
          <span className="muted-text">{query.loading ? "기록을 불러오는 중" : "저장된 단속 기록"}</span>
        </div>
        <div className="table-wrap">
          <table>
            <thead>
              <tr><th>사건 ID</th><th>장소</th><th>차량</th><th>구역 ID</th><th>정차 관측 시간</th><th>발생 시각</th><th>전송 상태</th><th>상세</th></tr>
            </thead>
            <tbody>
              {filtered.length === 0 && (
                <tr><td colSpan={8}>아직 단속 기록이 없습니다.</td></tr>
              )}
              {filtered.map((row) => (
                <tr key={row.eventId}>
                  <td className="mono">{row.eventId}</td>
                  <td>{row.locationId}</td>
                  <td>{row.className} #{row.trackId}</td>
                  <td>{row.zoneId}</td>
                  <td>{row.dwellSeconds.toFixed(1)}초</td>
                  <td>{new Date(row.videoTime * 1000).toLocaleString("ko-KR")}</td>
                  <td><span className={`pill ${row.status}`}>{statusText[row.status]}</span></td>
                  <td><button className="icon-button" onClick={() => open(row)}><Eye size={16} /></button></td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </section>
      {selected && (
        <section className="panel detail-panel">
          <div className="panel-heading">
            <div>
              <h3>이벤트 상세 · {selected.eventId}</h3>
              <p>{selected.evidenceUrl ? "단속 순간의 프레임" : "이 기록에는 증거 이미지가 없습니다."}</p>
            </div>
            <button className="button secondary" onClick={() => setSelected(null)}>닫기</button>
          </div>
          {detailError && <ErrorState message={detailError} />}
          <div className="detail-grid">
            <div><small>차량 ID</small><b>#{selected.trackId}</b></div>
            <div><small>장소 / 구역</small><b>{selected.locationId} / {selected.zoneId}</b></div>
            <div><small>정차 관측 시간</small><b>{selected.dwellSeconds.toFixed(1)}초</b></div>
            <div><small>차량 종류</small><b>{selected.className}</b></div>
          </div>
          {selected.evidenceUrl ? (
            <img className="evidence-shot" src={`${API_BASE}${selected.evidenceUrl}`} alt={`${selected.eventId} 증거 화면`} />
          ) : (
            <div className="evidence-placeholder">
              <FileVideo size={26} />
              <span>
                {selected.label ? `${selected.label}. ` : ""}
                bbox [{selected.bbox.join(", ")}]
              </span>
            </div>
          )}
        </section>
      )}
    </div>
  );
}
