"""설정에 영상 주소가 있으면 그 영상을 읽어 같은 탐지·단속 경로로 넘긴다."""

from __future__ import annotations

import threading
import time

from services.frame_analysis import analyze_image
from services.store import settings


def source_loop(stop: threading.Event):
    capture = None
    current = ""
    live = False
    last = 0.0
    while not stop.is_set():
        url = str(settings().get("streamUrl") or "").strip()
        if not url:
            if capture is not None:
                capture.release()
                capture = None
                current = ""
            stop.wait(0.8)
            continue
        import cv2

        if url != current or capture is None or not capture.isOpened():
            if capture is not None:
                capture.release()
            capture = cv2.VideoCapture(url)
            current = url
            live = url.startswith(("rtsp://", "http://", "https://"))
            last = 0.0
            if not capture.isOpened():
                capture.release()
                capture = None
                stop.wait(2)
                continue
        ok, frame = capture.read()
        if not ok or frame is None:
            capture.release()
            capture = None
            if not live:
                while not stop.is_set() and str(settings().get("streamUrl") or "").strip() == url:
                    stop.wait(1)
            continue
        now = time.time()
        if now - last < 0.5:
            continue
        last = now
        video_time = now if live else float(capture.get(cv2.CAP_PROP_POS_MSEC) or 0) / 1000.0
        try:
            analyze_image(frame, video_time, False)
        except Exception:
            stop.wait(1)
