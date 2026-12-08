import { useCallback, useEffect, useRef, useState } from "react";
import type { MonitoringFrame } from "../types";
import { USE_MOCK } from "../services/config";
import { createMockFrame, monitoringSocketUrl, parseMonitoringMessage } from "../services/monitoring";

export type SocketPhase = "mock" | "connecting" | "open" | "closed" | "error";

const emptyFrame: MonitoringFrame = { frameWidth: 1920, frameHeight: 1080, detections: [] };

export function useMonitoringSocket(locationId = "B") {
  const [frame, setFrame] = useState<MonitoringFrame>(USE_MOCK ? createMockFrame(0) : emptyFrame);
  const [phase, setPhase] = useState<SocketPhase>(USE_MOCK ? "mock" : "connecting");
  const [error, setError] = useState<string | null>(null);
  const tick = useRef(0);

  const refresh = useCallback(() => {
    if (!USE_MOCK) return;
    tick.current = 0;
    setFrame(createMockFrame(0));
    setError(null);
  }, []);

  useEffect(() => {
    if (USE_MOCK) {
      setPhase("mock");
      setError(null);
      tick.current = 0;
      setFrame(createMockFrame(0));
      const timer = window.setInterval(() => {
        tick.current += 1;
        setFrame(createMockFrame(tick.current));
      }, 1000);
      return () => window.clearInterval(timer);
    }

    let socket: WebSocket | null = null;
    let stopped = false;
    let retryTimer = 0;
    let attempt = 0;

    const connect = () => {
      setPhase("connecting");
      socket = new WebSocket(monitoringSocketUrl(locationId));
      socket.onopen = () => {
        attempt = 0;
        setPhase("open");
        setError(null);
      };
      socket.onmessage = (event) => {
        try {
          const payload = JSON.parse(String(event.data)) as unknown;
          setFrame((previous) => parseMonitoringMessage(payload, previous));
        } catch (err) {
          setPhase("error");
          setError(err instanceof Error ? err.message : "실시간 메시지를 해석하지 못했습니다.");
        }
      };
      socket.onerror = () => {
        setPhase("error");
        setError("실시간 모니터링 연결에 실패했습니다.");
      };
      socket.onclose = () => {
        if (stopped) {
          setPhase("closed");
          return;
        }
        attempt += 1;
        const delay = Math.min(10000, 1000 * 2 ** attempt);
        if (attempt >= 2) {
          setPhase("error");
          setError("실시간 연결이 끊어졌습니다. 다시 연결을 시도합니다.");
        } else {
          setPhase("connecting");
          setError(null);
        }
        retryTimer = window.setTimeout(connect, delay);
      };
    };

    connect();
    return () => {
      stopped = true;
      window.clearTimeout(retryTimer);
      socket?.close();
    };
  }, [locationId]);

  return {
    detections: frame.detections,
    frameWidth: frame.frameWidth,
    frameHeight: frame.frameHeight,
    phase,
    error,
    refresh
  };
}
