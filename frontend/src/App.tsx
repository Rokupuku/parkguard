import { Activity, AlertTriangle, Camera, CarFront, ChevronRight, LayoutDashboard, Map, Settings, ShieldCheck } from "lucide-react";
import { NavLink, Route, Routes, useLocation } from "react-router-dom";
import { useApiQuery } from "./hooks/useApiQuery";
import Alerts from "./pages/Alerts";
import Dashboard from "./pages/Dashboard";
import Monitoring from "./pages/Monitoring";
import NotFound from "./pages/NotFound";
import RoiEditor from "./pages/RoiEditor";
import SettingsPage from "./pages/SettingsPage";
import { USE_MOCK, getAlerts } from "./services";

const nav = [
  { to: "/", label: "대시보드", icon: LayoutDashboard, end: true },
  { to: "/monitoring", label: "실시간 모니터링", icon: Camera },
  { to: "/roi", label: "ROI 구역 설정", icon: Map },
  { to: "/alerts", label: "단속 기록", icon: AlertTriangle },
  { to: "/settings", label: "시스템 설정", icon: Settings }
];

const titles: Record<string, string> = {
  "/": "대시보드",
  "/monitoring": "실시간 모니터링",
  "/roi": "ROI 구역 설정",
  "/alerts": "단속 기록",
  "/settings": "시스템 설정"
};

export default function App() {
  const location = useLocation();
  const alerts = useApiQuery(getAlerts);

  return (
    <div className="app-shell">
      <aside className="sidebar">
        <div className="brand">
          <div className="brand-mark"><CarFront size={23} /></div>
          <div><b>PARKGUARD</b><small>AI PARKING CONTROL</small></div>
        </div>
        <div className="side-caption">WORKSPACE</div>
        <nav>
          {nav.map((item) => (
            <NavLink key={item.to} to={item.to} end={item.end} className={({ isActive }) => `nav-link ${isActive ? "active" : ""}`}>
              <item.icon size={18} />
              <span>{item.label}</span>
              {item.to === "/alerts" && alerts.data && <i className="nav-count">{alerts.data.length}</i>}
            </NavLink>
          ))}
        </nav>
        <div className="sidebar-bottom">
          <div className="secure-icon"><ShieldCheck size={18} /></div>
          <div><b>시스템 보호 상태</b><small>{USE_MOCK ? "로컬 개발 모드" : "API 연결 모드"}</small></div>
          <span className="green-dot" />
        </div>
      </aside>
      <main className="main-area">
        <header className="topbar">
          <div>
            <div className="breadcrumb">PARKGUARD <ChevronRight size={13} /> CONTROL CENTER</div>
            <h1>{titles[location.pathname] || "페이지를 찾을 수 없습니다"}</h1>
          </div>
          <div className="top-actions">
            <span className="connection"><i className="green-dot" /> {USE_MOCK ? "MOCK 데이터 모드" : "API 연결 모드"}</span>
            <div className="avatar">AD</div>
          </div>
        </header>
        <div className="page-content">
          <Routes>
            <Route path="/" element={<Dashboard />} />
            <Route path="/monitoring" element={<Monitoring />} />
            <Route path="/roi" element={<RoiEditor />} />
            <Route path="/alerts" element={<Alerts />} />
            <Route path="/settings" element={<SettingsPage />} />
            <Route path="*" element={<NotFound />} />
          </Routes>
        </div>
        <footer className="footer">
          <span><Activity size={13} /> PARKGUARD Monitoring System</span>
          <span>Mock/API 분리 · WebSocket 준비</span>
        </footer>
      </main>
    </div>
  );
}
