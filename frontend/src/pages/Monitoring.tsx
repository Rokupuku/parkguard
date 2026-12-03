import { useCallback, useEffect, useRef, useState } from "react";
import { Camera, CircleStop, Play, Radio, RefreshCw, Upload } from "lucide-react";
import BoundingBoxOverlay from "../components/BoundingBoxOverlay";
import ErrorState from "../components/ErrorState";
import VehicleList from "../components/VehicleList";
import { useMonitoringSocket } from "../hooks/useMonitoringSocket";
import { aspectMismatch } from "../lib/frameMapping";
import { detectVideoFrame } from "../services/monitoring";
import type { MonitoringFrame } from "../types";

function grabFrame(video: HTMLVideoElement): Promise<Blob> {
  const scale = Math.min(1, 960 / video.videoWidth);
  const width = Math.max(1, Math.round(video.videoWidth * scale));
  const height = Math.max(1, Math.round(video.videoHeight * scale));
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = height;
  const context = canvas.getContext("2d");
  if (!context) return Promise.reject(new Error("프레임을 읽지 못했습니다."));
  context.drawImage(video, 0, 0, width, height);
  return new Promise((resolve, reject) => {
    let settled = false;
    const finish = (blob: Blob | null) => {
      if (settled) return;
      settled = true;
      if (blob) resolve(blob);
      else reject(new Error("프레임을 읽지 못했습니다."));
    };
    const timer = window.setTimeout(() => {
      try {
        const dataUrl = canvas.toDataURL("image/jpeg", 0.85);
        const binary = atob(dataUrl.split(",")[1] ?? "");
        const bytes = new Uint8Array(binary.length);
        for (let index = 0; index < binary.length; index += 1) bytes[index] = binary.charCodeAt(index);
        finish(new Blob([bytes], { type: "image/jpeg" }));
      } catch (err) {
        if (!settled) {
          settled = true;
          reject(err instanceof Error ? err : new Error("프레임을 읽지 못했습니다."));
        }
      }
    }, 500);
    canvas.toBlob((blob) => {
      window.clearTimeout(timer);
      finish(blob);
    }, "image/jpeg", 0.85);
  });
}

export default function Monitoring() {
  const { detections, frameWidth, frameHeight, phase, error, refresh } = useMonitoringSocket("B");
  const [videoUrl, setVideoUrl] = useState("");
  const [running, setRunning] = useState(false);
  const [media, setMedia] = useState({ width: 0, height: 0 });
  const [analyzed, setAnalyzed] = useState<MonitoringFrame | null>(null);
  const [analyzeError, setAnalyzeError] = useState<string | null>(null);
  const [analyzing, setAnalyzing] = useState(false);
  const videoRef = useRef<HTMLVideoElement>(null);
  const stageRef = useRef<HTMLDivElement>(null);
  const busy = useRef(false);
  const rerun = useRef(false);
  const resetNext = useRef(false);
  const usingVideo = Boolean(videoUrl);
  const shown = usingVideo ? (analyzed?.detections ?? []) : detections;
  const shownWidth = usingVideo ? (analyzed?.frameWidth || media.width || frameWidth) : frameWidth;
  const shownHeight = usingVideo ? (analyzed?.frameHeight || media.height || frameHeight) : frameHeight;
  const contentWidth = usingVideo ? shownWidth : (media.width || frameWidth);
  const contentHeight = usingVideo ? shownHeight : (media.height || frameHeight);
  const mismatched = !usingVideo && media.width > 0 && aspectMismatch(media.width, media.height, frameWidth, frameHeight);

  const onFile = (file?: File) => {
    if (!file) return;
    setVideoUrl((current) => {
      if (current) URL.revokeObjectURL(current);
      return URL.createObjectURL(file);
    });
    setRunning(false);
    setMedia({ width: 0, height: 0 });
    setAnalyzed(null);
    setAnalyzeError(null);
    resetNext.current = true;
  };

  const analyze = useCallback(async () => {
    const video = videoRef.current;
    if (!video || video.videoWidth === 0) return;
    if (busy.current) {
      rerun.current = true;
      return;
    }
    busy.current = true;
    setAnalyzing(true);
    let emptyTries = 0;
    try {
      do {
        rerun.current = false;
        const shouldReset = resetNext.current;
        resetNext.current = false;
        await new Promise((resolve) => requestAnimationFrame(() => resolve(undefined)));
        const current = videoRef.current;
        if (!current || current.videoWidth === 0) break;
        const blob = await grabFrame(current);
        const frame = await detectVideoFrame(blob, current.currentTime || 0, shouldReset);
        setAnalyzed(frame);
        setAnalyzeError(null);
        if (frame.detections.length === 0 && emptyTries < 1) {
          emptyTries += 1;
          rerun.current = true;
          await new Promise((resolve) => window.setTimeout(resolve, 300));
        }
      } while (rerun.current);
    } catch (err) {
      setAnalyzeError(err instanceof Error ? err.message : "프레임 분석에 실패했습니다.");
    } finally {
      busy.current = false;
      setAnalyzing(false);
    }
  }, []);

  useEffect(() => {
    if (!videoUrl) return;
    const video = videoRef.current;
    if (!video) return;
    let stopped = false;
    const kick = () => {
      if (!stopped) void analyze();
    };
    const start = () => requestAnimationFrame(() => requestAnimationFrame(kick));
    if (video.readyState >= 2) start();
    video.addEventListener("loadeddata", start);
    video.addEventListener("seeked", kick);
    const timer = window.setInterval(() => {
      if (!video.paused && !video.ended) kick();
    }, 700);
    return () => {
      stopped = true;
      video.removeEventListener("loadeddata", start);
      video.removeEventListener("seeked", kick);
      window.clearInterval(timer);
    };
  }, [analyze, videoUrl]);

  return (
    <div className="stack-lg">
      <div className="welcome-row">
        <div>
          <h2>실시간 차량 모니터링</h2>
          <p>탐지 차량의 위치, 고유 ID, 정차 상태를 확인합니다.</p>
        </div>
        <span className="live-indicator"><i /> MONITORING</span>
      </div>
      {error && !usingVideo && <ErrorState message={error} />}
      {analyzeError && <ErrorState message={analyzeError} />}
      <div className="monitor-layout">
        <section className="panel video-panel">
          <div className="panel-heading">
            <div>
              <h3><Camera size={17} /> CAM-B-01 · 테스트 영상</h3>
              <p>
                {usingVideo
                  ? `선택 영상 ${media.width || "…"}×${media.height || "…"} · 재생 중인 프레임의 차량 박스를 갱신합니다`
                  : `예시 스트림 · 프레임 ${frameWidth}×${frameHeight}`}
              </p>
            </div>
            <span className={`pill ${phase === "error" && !usingVideo ? "failed" : "pending"}`}>
              {usingVideo ? (analyzing ? "분석 중" : "영상 분석") : phase === "mock" ? "LOCAL PREVIEW" : phase === "open" ? "LIVE" : phase === "connecting" ? "CONNECTING" : "DISCONNECTED"}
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
                <span>파일을 고르면 그 프레임의 차량을 탐지합니다. 파일을 고르기 전에는 예시 스트림이 표시됩니다.</span>
              </div>
            )}
            <BoundingBoxOverlay
              stageRef={stageRef}
              detections={shown}
              frameWidth={shownWidth}
              frameHeight={shownHeight}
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
              if (video.paused) void video.play();
              else video.pause();
            }}>{running ? <CircleStop size={15} /> : <Play size={15} />} 재생 제어</button>
            <button className="button secondary" onClick={() => {
              if (usingVideo) void analyze();
              else refresh();
            }}><RefreshCw size={15} /> {usingVideo ? "현재 프레임 다시 분석" : "탐지 예시 새로고침"}</button>
          </div>
        </section>
        <section className="panel vehicle-panel">
          <div className="panel-heading">
            <div>
              <h3>탐지 차량 목록</h3>
              <p>{usingVideo ? (analyzing && shown.length === 0 ? "프레임 분석 중" : `${shown.length}대 감지`) : `${detections.length}대 감지 예시`}</p>
            </div>
            <Radio size={18} />
          </div>
          <VehicleList detections={shown} />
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
        <span>주차면 안에 있는 차는 초록으로 둡니다. 주차 구역 밖에 있는 차만 주황으로 감시하고, 그 자리에서 설정한 시간만큼 머물면 빨강으로 단속합니다. 파일을 고르기 전에는 예시 스트림이 표시됩니다.</span>
      </div>
    </div>
  );
}
