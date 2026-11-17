# API

기본 주소는 `http://localhost:8000`입니다. 화면이 읽는 JSON은 camelCase입니다. C++ `AlertClient`가 보내는 `POST /alert`만 기존 snake_case를 유지합니다.

`VITE_USE_MOCK=true`이면 브라우저는 이 주소로 요청하지 않고 `frontend/src/services`의 Mock 저장소를 사용합니다.

## REST

### `GET /api/dashboard`

```json
{
  "detections": 128,
  "watching": 7,
  "alertsToday": 12,
  "pending": 2,
  "cameraOnline": 3,
  "cameraTotal": 4
}
```

### `GET /api/locations`

```json
[
  {
    "id": "B",
    "name": "지혜관과 복지관 사이",
    "cameras": [{ "id": "CAM-B-01", "online": true }]
  }
]
```

### `GET /api/alerts`

### `GET /api/alerts/{eventId}`

없는 사건이면 404와 `{"detail":"단속 이벤트를 찾을 수 없습니다."}`입니다.

```json
{
  "eventId": "evt-1001",
  "locationId": "B",
  "zoneId": "E1",
  "zoneType": "outside_line",
  "trackId": 15,
  "className": "car",
  "dwellSeconds": 12.4,
  "videoTime": 1730000000,
  "bbox": [120, 200, 300, 350],
  "status": "sent",
  "label": "주차구역 밖 장기 정차 의심"
}
```

`status`는 `pending`, `sent`, `failed` 중 하나입니다. `bbox`는 `[x1, y1, x2, y2]`입니다.

### `GET /api/locations/{locationId}/roi`

### `PUT /api/locations/{locationId}/roi`

본문과 응답은 ROI JSON입니다. 서버는 저장 시 `reviewed`를 false로 덮어씁니다. 중복 ID, 자기 교차, 범위 밖 좌표, 빈 `image_size`, 단속 구역 없음은 400입니다.

### `GET /api/settings`

### `PUT /api/settings`

```json
{
  "confThreshold": 0.4,
  "dwellSeconds": 10,
  "edgeMarginPx": 2,
  "backend": "opencv"
}
```

`backend`는 `opencv`, `openvino`, `cuda`입니다. 신뢰도는 0.1–0.95, 정차 시간은 1–600초, 가장자리 여백은 0–100px입니다. 이 값은 저장될 뿐 실행 중인 C++ 프로세스에 바로 주입되지 않습니다.

## 엔진 수신

### `POST /alert`

C++이 보내는 필드입니다.

```json
{
  "event_id": "uuid",
  "location_id": "B",
  "zone_id": "E1",
  "zone_type": "outside_line",
  "track_id": 15,
  "class_name": "car",
  "dwell_seconds": 10.25,
  "video_time": 1730000000,
  "bbox": [120, 200, 300, 350],
  "label": "주차구역 밖 장기 정차 의심"
}
```

성공 응답은 `{"status":"ok"}`, 같은 `event_id`가 이미 있으면 `{"status":"duplicate"}`입니다. 화면의 단속 목록은 이 기록을 camelCase로 다시 내보냅니다.

## WebSocket

`/ws/monitoring?locationId=B`

서버가 프레임마다 다음 JSON을 보냅니다.

```json
{
  "frameWidth": 1920,
  "frameHeight": 1080,
  "detections": [
    {
      "trackId": 15,
      "className": "car",
      "confidence": 0.94,
      "bbox": [120, 200, 300, 350],
      "status": "watching",
      "reason": "candidate",
      "observedSeconds": 8.5
    }
  ]
}
```

클라이언트는 차량 한 대의 객체나 배열도 받아들입니다. `frameWidth`와 `frameHeight`가 없으면 직전 프레임 크기를 유지합니다. 박스 좌표는 이 프레임 픽셀 기준입니다.

연결이 실패하거나 본문을 해석하지 못하면 모니터링 화면에 오류를 표시합니다. Mock 모드에서는 소켓을 열지 않고 같은 형태의 예시 프레임을 1초마다 갱신합니다.
