#include "location_manager.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace pg {

static std::string nodeStr(const cv::FileNode& n) {
    if (n.empty()) return "";
    if (n.isString()) return (std::string)n;
    if (n.isInt()) return std::to_string((int)n);   // 웹캠 번호(0, 1)로 등록된 경우
    return "";
}

std::map<std::string, LocationInfo> loadLocations(const std::string& path) {
    std::map<std::string, LocationInfo> out;
    if (!std::filesystem::exists(std::filesystem::u8path(path))) return out;
    cv::FileStorage fs(path, cv::FileStorage::READ | cv::FileStorage::FORMAT_JSON);
    if (!fs.isOpened()) throw std::runtime_error("장소 파일을 열 수 없습니다: " + path);
    cv::FileNode locs = fs.root()["locations"];
    for (auto it = locs.begin(); it != locs.end(); ++it) {
        cv::FileNode n = *it;
        LocationInfo li;
        li.name = nodeStr(n["name"]);
        li.roiConfig = nodeStr(n["roi_config"]);
        li.videoSource = nodeStr(n["video_source"]);
        li.hasVideo = !li.videoSource.empty();
        li.inputAnnotated = !n["input_annotated"].empty() && (int)n["input_annotated"] != 0;
        out[n.name()] = li;
    }
    return out;
}

LocationInfo getLocation(const std::string& id, const std::string& path) {
    auto locs = loadLocations(path);
    auto it = locs.find(id);
    if (it == locs.end()) {
        std::string avail;
        for (auto& [k, v] : locs) avail += (avail.empty() ? "" : ", ") + k;
        throw std::runtime_error("'" + id + "' 장소가 " + path + "에 등록되어 있지 않습니다. 등록된 장소: " + (avail.empty() ? "(없음)" : avail));
    }
    return it->second;
}

void saveLocations(const std::map<std::string, LocationInfo>& locs, const std::string& path) {
    std::ostringstream o;
    o << "{\n \"locations\": {\n";
    size_t i = 0;
    for (auto& [id, l] : locs) {
        o << "  \"" << jsonEscape(id) << "\": {\"name\": \"" << jsonEscape(l.name) << "\", \"roi_config\": \"" << jsonEscape(l.roiConfig)
          << "\", \"video_source\": " << (l.hasVideo ? "\"" + jsonEscape(l.videoSource) + "\"" : "null")
          << ", \"input_annotated\": " << (l.inputAnnotated ? "true" : "false") << "}" << (++i < locs.size() ? "," : "") << "\n";
    }
    o << " }\n}\n";
    auto p = std::filesystem::u8path(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    f << o.str();
}

void registerLocation(const std::string& id, const LocationInfo& info, const std::string& path) {
    auto locs = loadLocations(path);
    locs[id] = info;
    saveLocations(locs, path);
}

}  // namespace pg
