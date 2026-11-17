// 장소 등록부 관리 도구.  (파이썬 tools/lot_manager.py에 해당)
//   lot_tool status                       각 장소의 영상·ROI 준비 상태 점검
//   lot_tool add ID "이름" ROI.json 영상     장소 등록/갱신
//   lot_tool set-roi ID ROI.json | set-video ID 영상
#include "location_manager.hpp"
#include "roi.hpp"
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;
using namespace pg;

static const std::string kPath = "configs/locations.json";

static int status() {
    auto locs = loadLocations(kPath);
    if (locs.empty()) { std::cout << "등록된 장소가 없습니다.\n"; return 0; }
    for (auto& [id, l] : locs) {
        std::string state = "ready";
        std::string detail;
        if (!l.hasVideo) { state = "blocked"; detail = "영상 미등록"; }
        else if (!(l.videoSource.rfind("http", 0) == 0 || l.videoSource.rfind("rtsp", 0) == 0) && !fs::exists(fs::u8path(l.videoSource))) { state = "blocked"; detail = "영상 파일 없음: " + l.videoSource; }
        if (state == "ready") {
            if (l.roiConfig.empty() || !fs::exists(fs::u8path(l.roiConfig))) { state = "blocked"; detail = "ROI 파일 없음: " + l.roiConfig; }
            else {
                try {
                    RoiFile r = RoiFile::load(l.roiConfig);
                    if (r.enforcement.empty() && r.restricted.empty()) { state = "blocked"; detail = "단속구역(enforcement_zones) 없음"; }
                    else if (!r.reviewed) { state = "draft"; detail = "검토 전 (reviewed=false)"; }
                    else detail = "주차칸 " + std::to_string(r.parking.size()) + "개";
                } catch (const std::exception& e) { state = "blocked"; detail = e.what(); }
            }
        }
        std::cout << id << ": " << state << " - " << l.name << (detail.empty() ? "" : " (" + detail + ")") << "\n";
    }
    return 0;
}

int main(int argc, char** argv) {
    try {
        std::string cmd = argc > 1 ? argv[1] : "status";
        if (cmd == "status" || cmd == "list") return status();
        if (cmd == "add" && argc >= 6) {
            LocationInfo l; l.name = argv[3]; l.roiConfig = argv[4]; l.videoSource = argv[5]; l.hasVideo = true;
            registerLocation(argv[2], l, kPath);
            std::cout << "등록: " << argv[2] << "\n"; return 0;
        }
        if ((cmd == "set-roi" || cmd == "set-video") && argc >= 4) {
            LocationInfo l = getLocation(argv[2], kPath);
            if (cmd == "set-roi") l.roiConfig = argv[3]; else { l.videoSource = argv[3]; l.hasVideo = true; }
            registerLocation(argv[2], l, kPath);
            std::cout << "갱신: " << argv[2] << "\n"; return 0;
        }
        std::cerr << "사용법: lot_tool status | add ID 이름 ROI 영상 | set-roi ID ROI | set-video ID 영상\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "[오류] " << e.what() << "\n";
        return 1;
    }
}
