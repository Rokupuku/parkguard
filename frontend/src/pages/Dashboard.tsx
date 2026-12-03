import { AlertOctagon, ArrowUpRight, Camera, CarFront, Clock3 } from "lucide-react";
import { Link } from "react-router-dom";
import ErrorState from "../components/ErrorState";
import { useApiQuery } from "../hooks/useApiQuery";
import { getAlerts, getDashboard, getLocations } from "../services";
import type { AlertEvent } from "../types";

const statusText = { sent: "전송 완료", pending: "전송 대기", failed: "전송 실패" };

export default function Dashboard() {
  const statsQuery = useApiQuery(getDashboard, 3000);
  const alertQuery = useApiQuery(getAlerts, 3000);
  const locationQuery = useApiQuery(getLocations, 3000);
  const stats = statsQuery.data;
  const alerts = alertQuery.data ?? [];
  const location = locationQuery.data?.find((item) => item.id === "B") ?? locationQuery.data?.[0];
  const error = statsQuery.error || alertQuery.error || locationQuery.error;
  const loading = !stats && (statsQuery.loading || alertQuery.loading || locationQuery.loading);

  const cards = stats ? [
    { label: "누적 탐지 차량", value: stats.detections, sub: "오늘 기준", icon: CarFront, color: "blue" },
    { label: "현재 감시 차량", value: stats.watching, sub: "정차 여부 확인 중", icon: Clock3, color: "orange" },
    { label: "오늘 단속 이벤트", value: stats.alertsToday, sub: "단속 이벤트 발생", icon: AlertOctagon, color: "red" },
    { label: "온라인 CCTV", value: `${stats.cameraOnline}/${stats.cameraTotal}`, sub: "연결된 카메라", icon: Camera, color: "green" }
  ] : [];

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>운영 현황</h2>
          <p>AI 차량 탐지 및 불법 주정차 감시 현황입니다.</p>
        </div>
        <span className="date-chip">● 저장된 운영 기록</span>
      </div>
      {error && <ErrorState message={error} onRetry={() => { statsQuery.reload(); alertQuery.reload(); locationQuery.reload(); }} />}
      {loading && <div className="notice"><AlertOctagon size={17} /><span>운영 현황을 불러오는 중입니다.</span></div>}
      {stats && (
        <section className="stat-grid">
          {cards.map((card) => (
            <article className="stat-card" key={card.label}>
              <div className={`stat-icon ${card.color}`}><card.icon size={20} /></div>
              <div className="stat-label">{card.label}</div>
              <div className="stat-value">{card.value}</div>
              <div className="stat-sub">{card.sub}</div>
            </article>
          ))}
        </section>
      )}
      <section className="content-grid">
        <article className="panel">
          <div className="panel-heading">
            <div>
              <h3>최근 단속 이벤트</h3>
              <p>최근 감지된 이벤트 목록</p>
            </div>
            <Link to="/alerts" className="text-link">전체 보기 <ArrowUpRight size={14} /></Link>
          </div>
          <AlertTable alerts={alerts} />
        </article>
        <article className="panel camera-panel">
          <div className="panel-heading">
            <div>
              <h3>CCTV 연결 상태</h3>
              <p>{location ? `장소 ${location.id} · ${location.name}` : "장소 B · 카메라 현황"}</p>
            </div>
            <Camera size={19} />
          </div>
          <div className="camera-summary">
            <strong>{stats?.cameraOnline ?? 0}</strong>
            <span>/ {stats?.cameraTotal ?? 0} ONLINE</span>
          </div>
          <div className="progress"><i style={{ width: `${stats?.cameraTotal ? (stats.cameraOnline / stats.cameraTotal) * 100 : 0}%` }} /></div>
          {(location?.cameras ?? []).map((camera) => (
            <div className="camera-line" key={camera.id}>
              <span>{camera.id}</span>
              <span className={camera.online ? "online" : "offline"}>● {camera.online ? "ONLINE" : "OFFLINE"}</span>
            </div>
          ))}
        </article>
      </section>
      <div className="notice">
        <AlertOctagon size={17} />
        <span><b>운영 기록:</b> 탐지 수, 감시 중, 오늘 단속은 분석으로 쌓인 기록을 집계합니다. 영상을 선택하거나 설정에 영상 주소를 저장하면 주차면 밖 정차가 여기 반영됩니다.</span>
      </div>
    </div>
  );
}

function AlertTable({ alerts }: { alerts: AlertEvent[] }) {
  return (
    <div className="table-wrap">
      <table>
        <thead>
          <tr><th>사건 ID</th><th>장소</th><th>차량 ID</th><th>정차 시간</th><th>전송 상태</th></tr>
        </thead>
        <tbody>
          {alerts.length === 0 && (
            <tr><td colSpan={5}>아직 단속 기록이 없습니다.</td></tr>
          )}
          {alerts.map((alert) => (
            <tr key={alert.eventId}>
              <td className="mono">{alert.eventId}</td>
              <td>{alert.locationId}</td>
              <td>#{alert.trackId}</td>
              <td>{alert.dwellSeconds.toFixed(1)}초</td>
              <td><span className={`pill ${alert.status}`}>{statusText[alert.status]}</span></td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}
