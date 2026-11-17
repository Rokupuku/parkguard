# PARKGUARD

AI로 불법 주정차를 탐지하고 관리하는 시스템입니다. C++ 엔진이 영상에서 차량을 찾고 정차 시간을 재며, 백엔드가 그 결과를 보관합니다. React 화면은 백엔드만 조회합니다. 브라우저와 C++ 프로그램은 서로 직접 통신하지 않습니다.

## 구성

```text
parkguard/
├── frontend/     React, TypeScript, Vite. 운영 화면
├── backend/      FastAPI. REST와 모니터링 WebSocket
├── ai-engine/    YOLO 탐지, ByteTrack 추적, ROI 판정, 정차 시간
├── configs/      장소와 ROI 예시
└── docs/         API, 화면 데이터 흐름, 시스템 구조
```

| 경로 | 하는 일 |
| --- | --- |
| `/` | 오늘 탐지·감시·단속 수, 최근 사건, 카메라 상태 |
| `/monitoring` | 영상 위 차량 박스. 정상은 초록, 감시 중은 주황, 단속 발생은 빨강 |
| `/roi` | 원본 프레임에 주차·제한·단속·제외 구역을 그리고 JSON으로 저장 |
| `/alerts` | 단속 사건 검색과 상세 |
| `/settings` | 탐지 신뢰도, 정차 기준 시간, 화면 가장자리, 추론 백엔드 |

자세한 계약은 [docs/API_SPEC.md](docs/API_SPEC.md), 화면 데이터 흐름은 [docs/FRONTEND_PLAN.md](docs/FRONTEND_PLAN.md), 엔진과 서버의 연결은 [docs/SYSTEM_ARCHITECTURE.md](docs/SYSTEM_ARCHITECTURE.md)에 있습니다.

## 화면만 실행

백엔드 없이 예시 데이터로 다섯 화면을 볼 수 있습니다.

```powershell
cd frontend
npm install
Copy-Item .env.example .env
npm run dev
```

브라우저에서 `http://localhost:5173`을 엽니다. `.env`의 `VITE_USE_MOCK` 기본값은 `true`입니다.

## API와 함께 실행

Python 3.10 이상이 필요합니다.

```powershell
cd backend
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
python -m uvicorn app.main:app --reload --port 8000
```

다른 터미널에서 `frontend/.env`를 다음처럼 바꾼 뒤 `npm run dev`를 실행합니다.

```text
VITE_API_BASE_URL=http://localhost:8000
VITE_USE_MOCK=false
VITE_WS_URL=ws://localhost:8000/ws/monitoring
```

화면이 호출하는 주소는 다음과 같습니다.

- `GET /api/dashboard`
- `GET /api/locations`
- `GET /api/alerts`
- `GET /api/alerts/{eventId}`
- `GET /api/locations/{locationId}/roi`
- `PUT /api/locations/{locationId}/roi`
- `GET /api/settings`
- `PUT /api/settings`
- WebSocket `/ws/monitoring`

C++ 엔진이 원래 쓰던 `POST http://127.0.0.1:8000/alert`도 받습니다. 성공하면 `{"status":"ok"}`, 같은 사건이면 `{"status":"duplicate"}`를 돌려줍니다. 연결에 실패하면 각 화면에 오류와 다시 시도가 표시됩니다.

현재 백엔드는 프로세스 메모리에만 데이터를 둡니다. 서버를 재시작하면 예시 값으로 돌아갑니다. 실시간 박스는 엔진이 프레임을 넘기기 전까지 예시 좌표를 사용합니다.

## ROI

편집기는 `roi.cpp`의 JSON을 저장합니다.

- `image_size`: 좌표를 찍은 원본 해상도
- `reviewed`: 편집기에서 저장하면 항상 `false`
- `parking_spots`, `restricted_zones`, `enforcement_zones`, `ignored_zones`

좌표는 화면 크기가 아니라 원본 영상 픽셀입니다. 저장 전에 중복 ID, 변의 교차, 좌표 범위, 꼭짓점 수를 검사하고, 엔진의 `buildZones()`가 실행 시 종횡비까지 다시 검사합니다. `reviewed`가 `false`인 파일은 운영에 바로 쓸 수 없고, 검토 전 검증에는 `--allow-draft-roi`가 필요합니다.

예시 파일은 `configs/locations.example.json`, `configs/roi.example.json`입니다.

## 엔진

`ai-engine`은 OpenCV C++ 파이프라인입니다. 구현 파일은 `ai-engine/`, 헤더는 `ai-engine/include/`에 있습니다. 웹 서버가 아니므로 React와 소켓으로 직접 연결하지 않습니다. 빌드에는 C++17, CMake, OpenCV가 필요하고, include 경로에 `ai-engine/include`를 넣습니다. 모델 파일과 영상은 이 저장소에 포함되어 있지 않습니다.
