# 프론트엔드 계획

## 화면

| 경로 | 역할 | 데이터 |
| --- | --- | --- |
| `/` | 통계, 최근 단속, 카메라 상태 | `GET /api/dashboard`, `GET /api/alerts`, `GET /api/locations` |
| `/monitoring` | 영상 위 박스, 차량 목록 | WebSocket `/ws/monitoring` |
| `/roi` | 원본 프레임에 다각형 ROI 작성 | `GET/PUT /api/locations/{id}/roi`, JSON 파일 |
| `/alerts` | 검색과 사건 상세 | `GET /api/alerts`, `GET /api/alerts/{eventId}` |
| `/settings` | 신뢰도, 정차 시간, 가장자리, 추론 백엔드 | `GET/PUT /api/settings` |

## 코드 위치

- `src/pages`: 화면
- `src/components`: 오류 배너, 차량 목록, 박스 캔버스
- `src/hooks/useApiQuery.ts`: 조회 상태와 다시 시도
- `src/hooks/useMonitoringSocket.ts`: Mock 갱신, WebSocket 연결, 해제, 재시도
- `src/services`: HTTP와 Mock 분기. 페이지는 주소를 직접 만들지 않습니다.
- `src/lib/roiValidate.ts`: `roi.cpp`의 다각형·범위·중복 ID 검사
- `src/lib/frameMapping.ts`: 프레임 좌표를 화면의 contain 영역으로 변환

## 좌표

모니터링 캔버스는 영상 요소와 같은 크기로 겹칩니다. 영상은 `object-fit: contain`이라 요소 비율과 원본 비율이 다르면 여백이 생깁니다. 박스는 요소 전체가 아니라 그 여백을 뺀 영상 영역에 그립니다. 기준 좌표는 메시지 또는 Mock의 `frameWidth`, `frameHeight`입니다.

ROI 편집기는 SVG `viewBox`를 원본 픽셀 크기로 두고, 클릭 위치를 표시 크기 대비 비율로 원본 좌표에 되돌립니다. 다운로드 JSON에는 화면 좌표를 넣지 않습니다.

## Mock

`VITE_USE_MOCK`이 `false`가 아니면 서비스 함수가 네트워크를 호출하지 않습니다. 설정과 ROI 저장은 그 탭의 메모리에 남습니다. API 모드에서 연결이 실패하면 각 화면의 오류 배너와 다시 시도 버튼이 나타납니다. 모니터링은 소켓이 닫히면 오류를 표시하고 지수 간격으로 다시 연결합니다.

## 아직 화면에 없는 것

- 실제 CCTV 스트림 (MJPEG, WebRTC, HLS)
- 증거 이미지와 review 영상 URL
- 설정 값을 실행 중인 C++ 프로세스에 주입
- 엔진이 만드는 프레임별 추적 JSON을 WebSocket으로 올리는 송신단

이 항목은 백엔드 계약은 준비되어 있고, 엔진 출력과 스트림 주소가 정해지면 서비스 구현만 교체하면 됩니다.
