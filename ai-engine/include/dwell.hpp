// 정차 사건 관리.  (파이썬 dwell_state.py에 해당)
// 같은 차량이 같은 자리에서 몇 초째 서 있는지 세고, 기준을 넘으면 알림을 낸다.
// 추적 ID가 바뀌어도(가림 등) 같은 자리의 같은 차량이면 같은 '사건'으로 이어붙여 알림이 중복되지 않게 한다.
#pragma once
#include "common.hpp"
#include "roi.hpp"
#include "camera_motion.hpp"
#include <functional>
#include <map>
#include <memory>

namespace pg {

struct TrackRecord {
    int trackId = 0;
    std::string className, incidentId;     // incidentId: 사건마다 고유한 번호 (추적 ID와 달리 겹치지 않는다)
    Box bbox;
    cv::Point2d anchor;                    // 정차 판단의 기준점 (이 점에서 크게 벗어나면 이동으로 본다)
    double lastSeenTime = 0;
    std::string zoneId, zoneType;          // 비어 있으면 없음
    bool hasDwellStart = false;
    double dwellStartTime = 0, observedSeconds = 0;   // observedSeconds: 실제로 관측된 정차 시간
    bool alertFired = false;
    bool hasAlertAnchor = false;
    cv::Point2d alertAnchor;
    bool hasReleaseSince = false;
    double releaseSince = 0;               // 알림 후 차가 떠나기 시작한 시각
    std::string reason = "new";            // 마지막 판정 이유
    std::vector<cv::Point2d> motionHistory;
    int motionOutlierFrames = 0;
};
using RecordPtr = std::shared_ptr<TrackRecord>;

struct AlertEvent {
    std::string eventId, locationId, zoneId, zoneType;
    int trackId = 0;
    std::string className;
    double dwellSeconds = 0, videoTime = 0;
    Box bbox;
};
using AlertCallback = std::function<void(const AlertEvent&)>;

class DwellManager {
public:
    // statePath: 실시간 카메라에서 프로그램을 재시작해도 이미 낸 알림을 다시 내지 않기 위한 파일 (빈 문자열이면 사용 안 함)
    DwellManager(const std::vector<RoiZone>& zones, cv::Size frame, AlertCallback onAlert,
                 std::string locationId = "B", std::string statePath = "");

    void beginFrame(const std::vector<int>& visibleTrackIds, double now);
    // cameraTransform이 있으면 카메라 흔들림을 보정한 좌표로 이동을 판단한다 (--motion-mode camera)
    RecordPtr update(int trackId, const std::string& className, const Box& bbox, double now, double confidence,
                     const cv::Mat* cameraTransform = nullptr, bool cameraReliable = true);
    void cleanupStaleTracks(double now);
    const RoiPolicy& policy() const { return policy_; }

private:
    RecordPtr newRecord(int trackId, const std::string& cls, const Box& bbox, double now);
    void persist(double now, bool force);
    void restore();

    RoiPolicy policy_;
    cv::Size frame_;
    AlertCallback onAlert_;
    std::string locationId_, statePath_;
    std::map<int, RecordPtr> tracks_;                 // 추적 ID -> 기록
    std::map<std::string, RecordPtr> incidents_;      // 사건 ID -> 기록
    std::vector<int> visible_;
    double lastPersist_ = -1e18;
};

}  // namespace pg
