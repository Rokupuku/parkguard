#include "roi.hpp"
#include <fstream>
#include <set>
#include <stdexcept>

namespace pg {

// ── 도형 검사 ───────────────────────────────────────────────────────────────
static double cross(cv::Point2d o, cv::Point2d a, cv::Point2d b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
static bool onSeg(cv::Point2d a, cv::Point2d b, cv::Point2d p) {
    return std::min(a.x, b.x) - 1e-9 <= p.x && p.x <= std::max(a.x, b.x) + 1e-9 && std::min(a.y, b.y) - 1e-9 <= p.y && p.y <= std::max(a.y, b.y) + 1e-9;
}
static bool segIntersect(cv::Point2d a, cv::Point2d b, cv::Point2d c, cv::Point2d d) {   // 닿기만 해도 교차로 본다
    double d1 = cross(a, b, c), d2 = cross(a, b, d), d3 = cross(c, d, a), d4 = cross(c, d, b);
    if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) return true;
    if (d1 == 0 && onSeg(a, b, c)) return true;
    if (d2 == 0 && onSeg(a, b, d)) return true;
    if (d3 == 0 && onSeg(c, d, a)) return true;
    if (d4 == 0 && onSeg(c, d, b)) return true;
    return false;
}

bool isSimplePolygon(const std::vector<cv::Point2d>& p) {
    const int n = (int)p.size();
    if (n < 3) return false;
    double area = 0;
    for (int i = 0; i < n; ++i) { auto a = p[i], b = p[(i + 1) % n]; area += a.x * b.y - b.x * a.y; }
    if (std::abs(area) < 1e-9) return false;
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (j == i + 1 || (i == 0 && j == n - 1)) continue;   // 이웃한 변은 꼭짓점을 공유하므로 제외
            if (segIntersect(p[i], p[(i + 1) % n], p[j], p[(j + 1) % n])) return false;
        }
    }
    return true;
}

// 칸을 그릴 때 마지막에 시작점 근처를 한 번 더 클릭해 생기는 '닫기용 점'은 도형을 꼬이게 하므로 지운다
static std::vector<cv::Point2d> dropClosingPoint(std::vector<cv::Point2d> p) {
    if (p.size() > 3 && dist(p.front(), p.back()) < 8.0) p.pop_back();
    return p;
}

// ── JSON 읽기/쓰기 (OpenCV FileStorage) ─────────────────────────────────────
static void readZones(const cv::FileNode& arr, const std::string& defaultType, std::vector<RoiZoneRaw>& out) {
    for (auto it = arr.begin(); it != arr.end(); ++it) {
        cv::FileNode z = *it;
        RoiZoneRaw r;
        r.id = (std::string)z["id"];
        r.type = z["type"].empty() ? defaultType : (std::string)z["type"];
        for (auto p = z["polygon"].begin(); p != z["polygon"].end(); ++p) r.poly.emplace_back((double)(*p)[0], (double)(*p)[1]);
        out.push_back(std::move(r));
    }
}

RoiFile RoiFile::load(const std::string& path) {
    cv::FileStorage fs(path, cv::FileStorage::READ | cv::FileStorage::FORMAT_JSON);
    if (!fs.isOpened()) throw std::runtime_error("ROI 파일을 열 수 없습니다: " + path);
    RoiFile f;
    cv::FileNode root = fs.root();
    if (root["image_size"].size() == 2) f.imageSize = cv::Size((int)root["image_size"][0], (int)root["image_size"][1]);
    f.reviewed = (int)root["reviewed"] != 0;
    readZones(root["parking_spots"], "inside_line", f.parking);
    readZones(root["restricted_zones"], "outside_line", f.restricted);
    readZones(root["enforcement_zones"], "enforcement", f.enforcement);
    readZones(root["ignored_zones"], "ignore", f.ignored);
    return f;
}

static std::string zonesJson(const std::vector<RoiZoneRaw>& zs) {
    std::ostringstream o;
    for (size_t i = 0; i < zs.size(); ++i) {
        o << "  {\"id\": \"" << jsonEscape(zs[i].id) << "\", \"type\": \"" << jsonEscape(zs[i].type) << "\", \"polygon\": [";
        for (size_t k = 0; k < zs[i].poly.size(); ++k) o << (k ? ", " : "") << "[" << num(zs[i].poly[k].x, 1) << ", " << num(zs[i].poly[k].y, 1) << "]";
        o << "]}" << (i + 1 < zs.size() ? "," : "") << "\n";
    }
    return o.str();
}

std::string RoiFile::toJson() const {
    std::ostringstream o;
    o << "{\n \"image_size\": [" << imageSize.width << ", " << imageSize.height << "],\n";
    o << " \"reviewed\": " << (reviewed ? "true" : "false") << ",\n";
    o << " \"parking_spots\": [\n" << zonesJson(parking) << " ],\n";
    if (!restricted.empty()) o << " \"restricted_zones\": [\n" << zonesJson(restricted) << " ],\n";
    o << " \"enforcement_zones\": [\n" << zonesJson(enforcement) << " ],\n";
    o << " \"ignored_zones\": [\n" << zonesJson(ignored) << " ]\n}\n";
    return o.str();
}

void RoiFile::save(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("ROI 파일을 쓸 수 없습니다: " + path);
    f << toJson();
}

// ── 구역 만들기 ─────────────────────────────────────────────────────────────
static RoiZone makeZone(const RoiZoneRaw& raw, double sx, double sy, cv::Size frame) {
    RoiZone z;
    z.id = raw.id; z.type = raw.type;
    std::vector<cv::Point> ipts;
    for (auto& p : raw.poly) {
        z.poly.emplace_back((float)(p.x * sx), (float)(p.y * sy));
        ipts.emplace_back(cvRound(p.x * sx), cvRound(p.y * sy));
    }
    z.mask = cv::Mat::zeros(frame, CV_8U);
    cv::fillPoly(z.mask, std::vector<std::vector<cv::Point>>{ipts}, cv::Scalar(1), cv::LINE_8);
    cv::integral(z.mask, z.integral, CV_32S);
    return z;
}

std::vector<RoiZone> buildZones(const RoiFile& f, cv::Size frame) {
    if (f.imageSize.width <= 0 || f.imageSize.height <= 0)
        throw std::runtime_error("ROI에 image_size=[원본너비,원본높이]가 필요합니다.");
    const double rw = f.imageSize.width, rh = f.imageSize.height;
    if (std::abs((double)frame.width / frame.height - rw / rh) > 0.01)
        throw std::runtime_error("ROI/영상 종횡비 불일치: 크롭·회전 영상에는 ROI를 다시 설정하세요.");
    const double sx = frame.width / rw, sy = frame.height / rh;

    std::vector<RoiZone> zones;
    std::set<std::string> ids;
    auto add = [&](const std::vector<RoiZoneRaw>& list) {
        for (auto raw : list) {
            if (!ids.insert(raw.id).second) throw std::runtime_error("중복 ROI ID: " + raw.id);
            raw.poly = dropClosingPoint(raw.poly);
            if (!isSimplePolygon(raw.poly)) throw std::runtime_error("유효하지 않은 ROI 폴리곤(점 순서/교차): " + raw.id);
            for (auto& p : raw.poly)
                if (p.x < 0 || p.y < 0 || p.x > rw || p.y > rh) throw std::runtime_error("ROI 범위 초과: " + raw.id);
            zones.push_back(makeZone(raw, sx, sy, frame));
        }
    };
    add(f.parking); add(f.restricted); add(f.enforcement); add(f.ignored);
    return zones;
}

// ── 판정 ────────────────────────────────────────────────────────────────────
double boxZoneIoa(const RoiZone& z, const Box& b) {
    const double area = b.area();
    if (area <= 0) return 0.0;
    const int W = z.mask.cols, H = z.mask.rows;
    const int x0 = std::clamp(cvRound(b.x1), 0, W), x1 = std::clamp(cvRound(b.x2), 0, W);
    const int y0 = std::clamp(cvRound(b.y1), 0, H), y1 = std::clamp(cvRound(b.y2), 0, H);
    if (x1 <= x0 || y1 <= y0) return 0.0;
    const cv::Mat& I = z.integral;
    const double inter = I.at<int>(y1, x1) - I.at<int>(y0, x1) - I.at<int>(y1, x0) + I.at<int>(y0, x0);
    return inter / area;   // 분모는 화면 밖으로 나간 부분까지 포함한 박스 전체 면적 (shapely와 같은 의미)
}

static bool covers(const RoiZone& z, double x, double y) {
    int xi = std::clamp((int)std::floor(x), 0, z.mask.cols - 1), yi = std::clamp((int)std::floor(y), 0, z.mask.rows - 1);
    return z.mask.at<uchar>(yi, xi) != 0;
}

RoiPolicy::RoiPolicy(const std::vector<RoiZone>& zones, cv::Size frame) : zones_(zones), frame_(frame) {
    parking_.mask = cv::Mat::zeros(frame, CV_8U);
    for (auto& z : zones_) {
        if (z.type == "inside_line") cv::bitwise_or(parking_.mask, z.mask, parking_.mask);   // 주차칸 합집합
    }
    cv::integral(parking_.mask, parking_.integral, CV_32S);
    for (auto& z : zones_) {
        if (z.type == "enforcement" || z.type == "outside_line") enforcement_.push_back(&z);
        else if (z.type == "ignore") ignored_.push_back(&z);
    }
}

Classification RoiPolicy::classify(const Box& b, double conf) const {
    if (b.x2 <= b.x1 || b.y2 <= b.y1) return {"invalid_box", ""};
    const double factor = frame_.width / 1920.0;
    const Config& c = cfg();
    if (conf < c.confThreshold || std::min(b.w(), b.h()) < c.minBoxSidePx * factor) return {"low_quality", ""};
    const double m = c.edgeMarginPx * factor;   // 화면 가장자리에 잘린 차는 어느 칸인지 알 수 없다
    if (b.x1 <= m || b.y1 <= m || b.x2 >= frame_.width - m || b.y2 >= frame_.height - m) return {"frame_edge", ""};

    const cv::Point2d foot((b.x1 + b.x2) / 2, b.y2);   // 바닥 접점: 박스 중심보다 도로 판정에 적합
    for (auto* z : ignored_)
        if (covers(*z, foot.x, foot.y) || boxZoneIoa(*z, b) >= 0.5) return {"ignored", ""};

    const RoiZone* scope = nullptr;
    bool anyFoot = false;
    for (auto* z : enforcement_) {
        if (!covers(*z, foot.x, foot.y)) continue;
        anyFoot = true;
        if (!scope && boxZoneIoa(*z, b) >= c.enforcementMinBoxIoa) scope = z;
    }
    if (!anyFoot) return {"outside_scope", ""};
    if (!scope) return {"scope_boundary", ""};   // 바닥점만 걸친 경계 오탐 방지

    const double ioa = boxZoneIoa(parking_, b);
    if (ioa >= c.carInSpotIoa) return {"parked", ""};
    if (ioa > c.carOutsideIoa) return {"boundary_uncertain", ""};
    return {"candidate", scope->id};
}

}  // namespace pg
