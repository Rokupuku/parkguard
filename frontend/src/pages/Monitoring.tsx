import { useRef, useState } from "react";
import { Camera, CircleStop, Play, Radio, RefreshCw, Upload } from "lucide-react";
import BoundingBoxOverlay from "../components/BoundingBoxOverlay";
import ErrorState from "../components/ErrorState";
import VehicleList from "../components/VehicleList";
import { useMonitoringSocket } from "../hooks/useMonitoringSocket";
import { aspectMismatch } from "../lib/frameMapping";

export default function Monitoring() {
  const { detections, frameWidth, frameHeight, phase, error, refresh } = useMonitoringSocket("B");
  const [videoUrl, setVideoUrl] = useState("");
  const [running, setRunning] = useState(false);
  const [media, setMedia] = useState({ width: 0, height: 0 });
  const videoRef = useRef<HTMLVideoElement>(null);
  const stageRef = useRef<HTMLDivElement>(null);
  const contentWidth = media.width || frameWidth;
  const contentHeight = media.height || frameHeight;
  const mismatched = media.width > 0 && aspectMismatch(media.width, media.height, frameWidth, frameHeight);

  const onFile = (file?: File) => {
    if (!file) return;
    setVideoUrl((current) => {
      if (current) URL.revokeObjectURL(current);
      return URL.createObjectURL(file);
    });
    setRunning(false);
    setMedia({ width: 0, height: 0 });
  };

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>실시간 차량 모니터링</h2>
          <p>탐지 차량의 위치, 고유 ID, 정차 상태를 확인합니다.</p>
        </div>
        <span className="live-indicator"><i /> MONITORING</span>
      </div>
      {error && <ErrorState message={error} />}
      <div className="monitor-layout">
        <section className="panel video-panel">
          <div className="panel-heading">
            <div>
              <h3><Camera size={17} /> CAM-B-01 · 테스트 영상</h3>
              <p>영상 파일 미리보기 · Mock 탐지 오버레이 · 프레임 {frameWidth}×{frameHeight}</p>
            </div>
            <span className={`pill ${phase === "error" ? "failed" : "pending"}`}>
              {phase === "mock" ? "LOCAL PREVIEW" : phase === "open" ? "LIVE" : phase === "connecting" ? "CONNECTING" : "DISCONNECTED"}
            </span>
          </div>
          <div className="video-stage" ref={stageRef}>
            {videoUrl ? (
              <video
                ref={videoRef}
                src={videoUrl}
                controls
                onPlay={() => setRunning(true)}
                onPause={() => setRunning(false)}
                onLoadedMetadata={(event) => setMedia({
                  width: event.currentTarget.videoWidth,
                  height: event.currentTarget.videoHeight
                })}
              />
            ) : (
              <div className="video-placeholder">
                <Camera size={42} />
                <b>영상 파일을 선택해 주세요</b>
                <span>실제 CCTV 스트리밍은 백엔드 연동이 필요합니다. 박스 좌표는 프레임 {frameWidth}×{frameHeight} 기준입니다.</span>
              </div>
            )}
            <BoundingBoxOverlay
              stageRef={stageRef}
              detections={detections}
              frameWidth={frameWidth}
              frameHeight={frameHeight}
              contentWidth={contentWidth}
              contentHeight={contentHeight}
            />
          </div>
          <div className="video-toolbar">
            <label className="button secondary">
              <Upload size={15} /> 영상 선택
              <input type="file" accept="video/*" hidden onChange={(event) => onFile(event.target.files?.[0])} />
            </label>
            <button className="button secondary" onClick={() => {
              const video = videoRef.current;
              if (!video) return;
              if (video.paused) video.play();
              else video.pause();
            }}>{running ? <CircleStop size={15} /> : <Play size={15} />} 재생 제어</button>
            <button className="button secondary" onClick={refresh}><RefreshCw size={15} /> 탐지 예시 새로고침</button>
          </div>
        </section>
        <section className="panel vehicle-panel">
          <div className="panel-heading">
            <div>
              <h3>탐지 차량 목록</h3>
              <p>{detections.length}대 감지 예시</p>
            </div>
            <Radio size={18} />
          </div>
          <VehicleList detections={detections} />
        </section>
      </div>
      {mismatched && (
        <div className="notice error">
          <Radio size={17} />
          <span>탐지 프레임({frameWidth}×{frameHeight})과 영상({media.width}×{media.height})의 종횡비 차이가 0.01을 넘습니다. C++ buildZones()는 이 경우 실행을 거부합니다.</span>
        </div>
      )}
      <div className="notice">
        <Radio size={17} />
        <span>초록은 정상, 주황은 감시 중, 빨강은 단속 발생입니다. 박스는 프레임 좌표를 화면의 contain 영역에 맞춰 그립니다. 실시간 수신은 WebSocket 훅으로 분리되어 있고, 지금은 Mock 프레임을 사용합니다.</span>
      </div>
    </div>
  );
}
