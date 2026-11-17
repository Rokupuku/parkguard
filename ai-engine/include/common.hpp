// 공통 설정과 기하 계산 도구.  (파이썬 프로젝트의 config.py + dwell_state.py 상단 함수들에 해당)
#pragma once
#include <opencv2/opencv.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <iomanip>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace pg {

// ── 설정값: 파이썬 config.py와 같은 이름·같은 기본값 ─────────────────────────
struct Config {
    // 모델
    std::string modelPath = "models/stage1_736x1280.onnx";
    int inferH = 736, inferW = 1280;          // ONNX를 내보낼 때 정한 입력 크기(세로, 가로)와 같아야 한다
    float confThreshold = 0.4f;               // CONFIDENCE_THRESHOLD
    float nmsIou = 0.7f;                      // ultralytics 기본값
    std::vector<std::string> classNames{"car", "person"};   // 0=car, 1=person

    // 불법 주정차 판정
    double outsideDwellSeconds = 10.0;        // OUTSIDE_LINE_DWELL_SECONDS (시연값)
    double carInSpotIoa = 0.35;               // CAR_IN_SPOT_IOA_THRESHOLD
    double enforcementMinBoxIoa = 0.50;       // ENFORCEMENT_MIN_BOX_IOA
    double carOutsideIoa = 0.20;              // CAR_OUTSIDE_IOA_THRESHOLD
    double edgeMarginPx = 2.0;                // EDGE_MARGIN_PX (1920 폭 기준. 팀원 기본값은 10이지만 화면 끝 차량을 놓쳐서 2로 낮춤)
    double minBoxSidePx = 18.0;               // MIN_BOX_SIDE_PX (1920 폭 기준)
    double movementDiagonalRatio = 0.06;      // MOVEMENT_DIAGONAL_RATIO
    double maxObservationGapSeconds = 0.75;   // MAX_OBSERVATION_GAP_SECONDS
    double reidMaxGapSeconds = 3.0;           // REID_MAX_GAP_SECONDS
    double reidIouThreshold = 0.5;            // REID_IOU_THRESHOLD
    double departureConfirmSeconds = 3.0;     // DEPARTURE_CONFIRM_SECONDS
    double incidentAbsenceSeconds = 60.0;     // INCIDENT_ABSENCE_SECONDS
    double trackTimeoutSeconds = 10.0;        // TRACK_TIMEOUT_SECONDS
    int motionConfirmFrames = 3;              // MOTION_CONFIRM_FRAMES (카메라 보정 모드에서만 사용)

    std::string alertServerUrl = "http://127.0.0.1:8000/alert";
};
inline Config& cfg() { static Config c; return c; }   // 전역 설정 (파이썬의 `import config`와 같은 역할)

// ── 박스와 기하 ────────────────────────────────────────────────────────────
struct Box {
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    double w() const { return x2 - x1; }
    double h() const { return y2 - y1; }
    double area() const { return std::max(0.0, w()) * std::max(0.0, h()); }
    cv::Point2d center() const { return {(x1 + x2) / 2, (y1 + y2) / 2}; }
    double diagonal() const { return std::hypot(w(), h()); }
};

inline double iou(const Box& a, const Box& b) {
    double iw = std::max(0.0, std::min(a.x2, b.x2) - std::max(a.x1, b.x1));
    double ih = std::max(0.0, std::min(a.y2, b.y2) - std::max(a.y1, b.y1));
    double inter = iw * ih, total = a.area() + b.area() - inter;
    return total > 0 ? inter / total : 0.0;
}
inline double dist(cv::Point2d a, cv::Point2d b) { return std::hypot(a.x - b.x, a.y - b.y); }

inline double median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

// ── 문자열·시간·ID ──────────────────────────────────────────────────────────
inline std::string uuid4() {   // 사건(event_id)마다 겹치지 않는 고유 번호
    static std::mt19937_64 rng{std::random_device{}()};
    uint64_t a = rng(), b = rng();
    a = (a & 0xFFFFFFFFFFFF0FFFULL) | 0x0000000000004000ULL;   // version 4
    b = (b & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;   // variant
    char buf[40];
    std::snprintf(buf, sizeof buf, "%08x-%04x-%04x-%04x-%012llx", (unsigned)(a >> 32), (unsigned)((a >> 16) & 0xFFFF),
                  (unsigned)(a & 0xFFFF), (unsigned)(b >> 48), (unsigned long long)(b & 0xFFFFFFFFFFFFULL));
    return buf;
}

inline std::string isoUtcNow() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[40];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S+00:00", &tm);
    return buf;
}

inline std::string timestampNow() {   // 결과 폴더 이름용: 20261022_153045
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y%m%d_%H%M%S", &tm);
    return buf;
}

inline std::string jsonEscape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char)c;   // 한글 등 UTF-8 바이트는 그대로 둔다
        }
    }
    return o;
}

inline std::string num(double v, int prec = 3) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(prec) << v;
    std::string s = ss.str();
    if (s.find('.') != std::string::npos) {   // 뒤쪽 0 제거: 10.000 -> 10
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s;
}

}  // namespace pg
