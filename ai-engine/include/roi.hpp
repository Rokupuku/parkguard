// 주차칸·단속구역 설정(ROI)과 판정 규칙.  (파이썬 roi_utils.py에 해당)
// 파이썬은 shapely로 도형 겹침을 계산하지만, 여기서는 구역을 마스크로 그리고 적분영상으로 겹친 면적을 O(1)에 구한다.
#pragma once
#include "common.hpp"

namespace pg {

struct RoiZoneRaw {                     // 파일에 적힌 원본 좌표
    std::string id, type;               // type: inside_line | outside_line | enforcement | ignore
    std::vector<cv::Point2d> poly;
};

struct RoiFile {                        // ROI JSON 파일 한 개
    cv::Size imageSize{0, 0};           // 좌표를 찍은 원본 해상도
    bool reviewed = false;              // 현장 검토를 마쳤는지
    std::vector<RoiZoneRaw> parking, restricted, enforcement, ignored;

    static RoiFile load(const std::string& path);
    std::string toJson() const;
    void save(const std::string& path) const;
};

struct RoiZone {                        // 프레임 해상도에 맞춰 환산된 구역
    std::string id, type;
    std::vector<cv::Point2f> poly;      // 화면에 그릴 때 사용
    cv::Mat mask;                       // 0/1 마스크
    cv::Mat integral;                   // 마스크의 적분영상 (box 안의 면적 합을 O(1)에 계산)
};

bool isSimplePolygon(const std::vector<cv::Point2d>& p);                 // 스스로 교차하지 않는 도형인가
std::vector<RoiZone> buildZones(const RoiFile& f, cv::Size frame);       // 검증 + 환산 + 마스크 생성 (오류 시 예외)

struct Classification {
    std::string reason;                 // parked | candidate | frame_edge | outside_scope | ...
    std::string zoneId;                 // candidate일 때 단속구역 id
};

class RoiPolicy {
public:
    explicit RoiPolicy(const std::vector<RoiZone>& zones, cv::Size frame);
    // bbox가 정상 주차인지, 단속 후보인지 등을 판정한다 (파이썬 RoiPolicy.classify와 같은 순서·기준)
    Classification classify(const Box& bbox, double confidence) const;
    const std::vector<RoiZone>& zones() const { return zones_; }
    bool hasEnforcement() const { return !enforcement_.empty(); }

private:
    std::vector<RoiZone> zones_;
    cv::Size frame_;
    RoiZone parking_;                   // 모든 주차칸의 합집합
    std::vector<const RoiZone*> enforcement_, ignored_;
};

double boxZoneIoa(const RoiZone& z, const Box& b);   // (박스와 구역의 겹친 면적) / (박스 면적)

}  // namespace pg
