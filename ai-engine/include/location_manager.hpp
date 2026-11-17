// 촬영 장소별 영상·ROI 파일 등록부.  (파이썬 location_manager.py에 해당)
// configs/locations.json 한 파일에 장소 id(A, B, C ...) -> {이름, ROI 파일, 영상 파일}을 관리한다.
#pragma once
#include "common.hpp"
#include <map>

namespace pg {

struct LocationInfo {
    std::string name, roiConfig, videoSource;
    bool hasVideo = false;           // video_source가 등록되어 있는가
    bool inputAnnotated = false;     // 입력 영상에 박스/글자가 이미 그려져 있는가
};

std::map<std::string, LocationInfo> loadLocations(const std::string& path);
LocationInfo getLocation(const std::string& id, const std::string& path);                  // 없으면 예외
void saveLocations(const std::map<std::string, LocationInfo>& locs, const std::string& path);
void registerLocation(const std::string& id, const LocationInfo& info, const std::string& path);

}  // namespace pg
