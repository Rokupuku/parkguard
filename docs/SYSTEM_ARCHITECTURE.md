# 시스템 구조

```text
CCTV / 영상 파일
    -> ai-engine (YOLO 탐지, ByteTrack 추적, ROI 판정, 정차 시간)
        -> POST /alert          단속 이벤트 (기존 C++ AlertClient)
        -> 향후 추적 프레임 전달
    -> backend
        -> GET/PUT /api/...     React가 조회하고 설정을 저장
        -> WebSocket /ws/monitoring
    -> frontend
```

C++ 프로세스는 브라우저로 소켓을 열지 않습니다. 추적 좌표와 단속 이벤트는 백엔드가 받아 화면에 나눠 줍니다. 현재 엔진은 단속 순간을 `POST /alert`로 보내고, 프레임별 박스는 로컬 화면과 `tracks.jsonl`에만 남깁니다. `/ws/monitoring`은 그 프레임을 백엔드가 중계할 자리이며, 엔진 출력이 연결되기 전까지 백엔드가 예시 프레임을 보냅니다.

## 상태 의미

엔진 `main.cpp`의 표시 규칙을 화면에 맞춘 값입니다.

| status | 엔진 조건 | 화면 색 |
| --- | --- | --- |
| normal | 정차 측정 전 | 초록 `#22c55e` |
| watching | 정차 시간 측정 중 | 주황 `#f59e0b` |
| alert | 기준 시간을 넘겨 알림이 발생 | 빨강 `#ef4444` |

판정 이유(`reason`)는 `parked`, `candidate`, `frame_edge`, `outside_scope`처럼 엔진 `RoiPolicy::classify`가 남기는 문자열을 그대로 보여 줍니다.

## ROI

편집기 JSON은 `roi.cpp`의 `RoiFile`과 같은 키를 사용합니다.

- `image_size`: 좌표를 찍은 원본 해상도
- `reviewed`: 편집기 저장본은 항상 false
- `parking_spots`: `inside_line`
- `restricted_zones`: `outside_line`
- `enforcement_zones`: `enforcement`
- `ignored_zones`: `ignore`

`buildZones()`는 실행 시 다시 확인합니다.

1. `image_size`가 0보다 커야 합니다.
2. 영상과 ROI의 종횡비 차이가 0.01을 넘으면 거부합니다.
3. 구역 ID는 파일 전체에서 한 번만 쓸 수 있습니다.
4. 마지막 점이 첫 점과 8px 미만이면 닫기용 점으로 보고 제거합니다.
5. 꼭짓점 3개 미만, 면적 0, 변의 교차 또는 맞닿음은 거부합니다. 맞붙은 변만 예외입니다.
6. 좌표는 0 이상이고 `image_size`의 너비·높이 이하여야 합니다.

운영 실행은 `reviewed == true`일 때만 통과합니다. false인 파일은 `--allow-draft-roi`로 검증할 수 있습니다. 단속 타입이 `enforcement` 또는 `outside_line`인 구역이 하나도 없으면 엔진이 시작을 거부합니다.

## 디렉터리

엔진을 이 저장소로 옮기면서 구현 파일은 `ai-engine/`에, 헤더는 `ai-engine/include/`에 두었습니다. `alert_client`, `location_manager`, `zoom_view`, `draw_roi`, `lot_tool`도 같이 두어 파이프라인이 헤더만 남지 않게 했습니다. 모델 파일과 영상은 포함하지 않습니다.
