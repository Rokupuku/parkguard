// ROI 그리기 도구.  (파이썬 tools/draw_roi.py에 해당)
// 영상/사진의 첫 화면에서 마우스로 주차칸·단속구역·제외구역 모서리를 클릭해 ROI JSON에 저장한다.
//
//   draw_roi --source video/B_raw.mp4 --kind parking_spots --out configs/rois/B.json
//   draw_roi --source video/B_raw.mp4 --kind enforcement_zones --out configs/rois/B.json
//
// 조작: 왼쪽 클릭=점 추가 | 오른쪽 클릭 또는 u=마지막 점 취소 | n=도형 확정 | d=직전에 확정한 도형 삭제 | s=저장 | q/ESC=저장하고 종료
#include "roi.hpp"
#include <filesystem>
#include <iostream>
#include <set>

namespace fs = std::filesystem;
using namespace pg;

struct State {
    std::vector<cv::Point2d> current;               // 지금 그리는 도형 (원본 좌표)
    std::vector<std::vector<cv::Point2d>> done;     // 이번 실행에서 확정한 도형
    double scale = 1.0;
    std::string message;
};

static void onMouse(int event, int x, int y, int, void* p) {
    State& s = *static_cast<State*>(p);
    if (event == cv::EVENT_LBUTTONDOWN) s.current.emplace_back(x / s.scale, y / s.scale);   // 화면 좌표 -> 원본 좌표
    else if (event == cv::EVENT_RBUTTONDOWN && !s.current.empty()) s.current.pop_back();
}

static int nextIndex(const std::vector<RoiZoneRaw>& zs, const std::string& prefix) {   // spot_7까지 있으면 8
    int mx = 0;
    for (auto& z : zs)
        if (z.id.rfind(prefix, 0) == 0) { try { mx = std::max(mx, std::stoi(z.id.substr(prefix.size()))); } catch (...) {} }
    return mx + 1;
}

static void drawZones(cv::Mat& img, const std::vector<RoiZoneRaw>& zs, double sc, cv::Scalar col, bool label) {
    for (auto& z : zs) {
        std::vector<cv::Point> pts;
        for (auto& p : z.poly) pts.emplace_back(cvRound(p.x * sc), cvRound(p.y * sc));
        cv::polylines(img, pts, true, col, 1);
        if (label && !pts.empty()) cv::putText(img, z.id, pts[0], cv::FONT_HERSHEY_SIMPLEX, 0.4, col, 1);
    }
}

int main(int argc, char** argv) {
    std::string source, kind = "parking_spots", out;
    int maxW = 1280, maxH = 720;
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        auto val = [&]() { if (i + 1 >= argc) { std::cerr << k << " 값이 필요합니다\n"; std::exit(1); } return std::string(argv[++i]); };
        if (k == "--source") source = val();
        else if (k == "--kind") kind = val();
        else if (k == "--out") out = val();
        else if (k == "--max-width") maxW = std::stoi(val());
        else if (k == "--max-height") maxH = std::stoi(val());
        else { std::cerr << "사용법: draw_roi --source 영상|사진|번호 --kind parking_spots|enforcement_zones|ignored_zones --out ROI.json\n"; return k == "--help" ? 0 : 1; }
    }
    if (source.empty() || out.empty()) { std::cerr << "--source와 --out이 필요합니다\n"; return 1; }
    if (kind != "parking_spots" && kind != "enforcement_zones" && kind != "ignored_zones") { std::cerr << "--kind 오류\n"; return 1; }

    // 첫 화면 읽기. 사진은 imread가 EXIF 회전 정보를 반영해서 폰 사진이 거꾸로 나오지 않는다.
    cv::Mat frame;
    std::string ext = fs::u8path(source).extension().string();
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" || ext == ".bmp" || ext == ".webp") frame = cv::imread(source, cv::IMREAD_COLOR);
    else {
        cv::VideoCapture cap;
        if (!source.empty() && std::all_of(source.begin(), source.end(), [](unsigned char c) { return std::isdigit(c); })) cap.open(std::stoi(source));
        else cap.open(source);
        if (cap.isOpened()) cap.read(frame);
    }
    if (frame.empty()) { std::cerr << "첫 화면을 읽지 못했습니다: " << source << "\n"; return 1; }
    const cv::Size size(frame.cols, frame.rows);

    RoiFile roi;
    const fs::path outPath = fs::u8path(out);
    if (fs::exists(outPath)) {
        roi = RoiFile::load(out);
        if (roi.imageSize.width > 0 && roi.imageSize != size) {
            std::cerr << "기존 파일은 " << roi.imageSize.width << "x" << roi.imageSize.height << " 기준이고 지금 화면은 " << size.width << "x" << size.height
                      << "입니다. 해상도가 다르면 좌표가 어긋나므로 새 파일로 그리세요.\n";
            return 1;
        }
    }
    roi.imageSize = size;

    State st;
    st.scale = std::min({(double)maxW / size.width, (double)maxH / size.height, 1.0});   // 화면에 맞게 축소해서 보여준다
    const std::string prefix = kind == "parking_spots" ? "spot_" : kind == "enforcement_zones" ? "enforcement_" : "ignored_";
    std::vector<RoiZoneRaw>& target = kind == "parking_spots" ? roi.parking : kind == "enforcement_zones" ? roi.enforcement : roi.ignored;
    const std::string type = kind == "parking_spots" ? "inside_line" : kind == "enforcement_zones" ? "enforcement" : "ignore";
    int nextId = nextIndex(target, prefix);

    auto save = [&]() {
        fs::create_directories(outPath.has_parent_path() ? outPath.parent_path() : fs::path("."));
        roi.save(out);
        std::cout << "저장: " << out << " (주차칸 " << roi.parking.size() << ", 단속구역 " << roi.enforcement.size() << ", 제외구역 " << roi.ignored.size() << ")\n";
    };

    cv::namedWindow("draw_roi", cv::WINDOW_AUTOSIZE);
    cv::setMouseCallback("draw_roi", onMouse, &st);
    std::cout << "[" << kind << "] 왼쪽 클릭=점, 오른쪽 클릭/u=점 취소, n=도형 확정, d=직전 도형 삭제, s=저장, q=저장 후 종료\n";
    for (;;) {
        cv::Mat view;
        cv::resize(frame, view, cv::Size(), st.scale, st.scale);
        drawZones(view, roi.parking, st.scale, {0, 200, 0}, true);
        drawZones(view, roi.enforcement, st.scale, {255, 180, 0}, true);
        drawZones(view, roi.ignored, st.scale, {220, 80, 220}, true);
        std::vector<cv::Point> cur;
        for (auto& p : st.current) cur.emplace_back(cvRound(p.x * st.scale), cvRound(p.y * st.scale));
        if (cur.size() > 1) cv::polylines(view, cur, false, {0, 200, 255}, 2);
        for (auto& p : cur) cv::circle(view, p, 4, {0, 200, 255}, -1);
        cv::putText(view, "kind: " + kind + "  next: " + prefix + std::to_string(nextId) + "  points: " + std::to_string(st.current.size()), {10, 20},
                    cv::FONT_HERSHEY_SIMPLEX, 0.55, {255, 255, 255}, 2);
        if (!st.message.empty()) cv::putText(view, st.message, {10, 44}, cv::FONT_HERSHEY_SIMPLEX, 0.55, {0, 0, 255}, 2);
        cv::imshow("draw_roi", view);
        int key = cv::waitKey(20) & 0xff;

        if (key == 'n') {
            std::vector<cv::Point2d> poly = st.current;
            if (poly.size() > 3 && dist(poly.front(), poly.back()) < 8.0) poly.pop_back();   // 닫기용으로 시작점 근처를 한 번 더 클릭한 경우
            if (poly.size() < 3) st.message = "3개 이상의 점이 필요합니다";
            else if (!isSimplePolygon(poly)) st.message = "도형이 꼬였습니다(변이 서로 교차). u로 점을 취소하고 순서대로 다시 찍으세요";
            else {
                RoiZoneRaw z; z.id = prefix + std::to_string(nextId++); z.type = type;
                for (auto& p : poly) z.poly.emplace_back(std::round(p.x), std::round(p.y));
                target.push_back(z);
                st.done.push_back(poly);
                st.current.clear();
                st.message.clear();
                std::cout << "확정: " << z.id << " (" << z.poly.size() << "점)\n";
            }
        } else if (key == 'u') { if (!st.current.empty()) st.current.pop_back(); }
        else if (key == 'd') {
            if (!st.done.empty()) { std::cout << "삭제: " << target.back().id << "\n"; target.pop_back(); st.done.pop_back(); --nextId; }
        } else if (key == 's') save();
        else if (key == 'q' || key == 27) break;
    }
    save();
    return 0;
}
