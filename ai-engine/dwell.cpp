#include "dwell.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>

namespace pg {

DwellManager::DwellManager(const std::vector<RoiZone>& zones, cv::Size frame, AlertCallback onAlert,
                           std::string locationId, std::string statePath)
    : policy_(zones, frame), frame_(frame), onAlert_(std::move(onAlert)), locationId_(std::move(locationId)),
      statePath_(std::move(statePath)) {
    if (!statePath_.empty() && std::filesystem::exists(std::filesystem::u8path(statePath_))) restore();
}

void DwellManager::beginFrame(const std::vector<int>& ids, double now) {
    visible_ = ids;
    cleanupStaleTracks(now);
}

RecordPtr DwellManager::newRecord(int trackId, const std::string& cls, const Box& bbox, double now) {
    auto r = std::make_shared<TrackRecord>();
    r->trackId = trackId; r->className = cls; r->incidentId = uuid4();
    r->bbox = bbox; r->anchor = bbox.center(); r->lastSeenTime = now;
    incidents_[r->incidentId] = r;
    return r;
}

RecordPtr DwellManager::update(int trackId, const std::string& cls, const Box& bbox, double now, double confidence,
                               const cv::Mat* camT, bool cameraReliable) {
    const Config& c = cfg();
    RecordPtr r;
    auto it = tracks_.find(trackId);
    if (it != tracks_.end()) r = it->second;

    // 오래 안 보였거나, 갑자기 전혀 다른 곳에 나타난 같은 ID는 다른 차량으로 본다 (ID 재사용 대비)
    if (r && (now - r->lastSeenTime > c.incidentAbsenceSeconds ||
              (iou(bbox, r->bbox) < 0.05 && dist(bbox.center(), r->bbox.center()) > r->bbox.diagonal()))) {
        tracks_.erase(trackId);
        r = nullptr;
    }

    if (!r) {
        // 새 추적 ID: 같은 자리에 방금까지 있던 사건이 있으면 이어받는다 (ID가 바뀌어도 알림이 중복되지 않도록)
        std::vector<RecordPtr> candidates;
        for (auto& [id, old] : incidents_) {
            const double gap = now - old->lastSeenTime;
            bool active = false;   // 지금 같은 프레임에 보이는 별도 차량이면 합치지 않는다
            for (auto& [tid, rec] : tracks_)
                if (rec == old && std::find(visible_.begin(), visible_.end(), tid) != visible_.end()) { active = true; break; }
            const double maxGap = old->alertFired ? c.incidentAbsenceSeconds : c.reidMaxGapSeconds;
            if (!active && old->className == cls && 0 <= gap && gap <= maxGap && iou(bbox, old->bbox) >= c.reidIouThreshold &&
                dist(bbox.center(), old->bbox.center()) <= 0.25 * old->bbox.diagonal())
                candidates.push_back(old);
        }
        if (!candidates.empty()) {
            r = *std::max_element(candidates.begin(), candidates.end(),
                                  [&](const RecordPtr& a, const RecordPtr& b) { return iou(bbox, a->bbox) < iou(bbox, b->bbox); });
        } else {
            r = newRecord(trackId, cls, bbox, now);
        }
        for (auto i2 = tracks_.begin(); i2 != tracks_.end();) i2 = (i2->second == r) ? tracks_.erase(i2) : std::next(i2);
        r->trackId = trackId;
    }

    const double dt = std::max(0.0, now - r->lastSeenTime);
    const bool consecutive = dt <= c.maxObservationGapSeconds;   // 관측이 끊긴 시간은 정차 증거에 포함하지 않는다

    const bool stabilized = camT != nullptr;
    if (stabilized && !cameraReliable) confidence = 0.0;   // 카메라 추정을 믿을 수 없는 프레임은 판정에서 제외

    Classification cl;
    const bool vehicle = (cls == "car" || cls == "truck" || cls == "bus");
    if (vehicle) cl = policy_.classify(bbox, confidence);
    else cl = {"non_vehicle", ""};
    const std::string& reason = cl.reason;
    const std::string& zone = cl.zoneId;

    cv::Point2d cpt = bbox.center();
    if (stabilized) {
        // 가장자리에 잘린 차는 박스 중심이 흔들리므로, 화면 안에 온전히 보이는 모서리의 바닥점을 쓴다
        const double w = frame_.width, m = c.edgeMarginPx * w / 1920.0;
        cv::Point2d pt;
        if (bbox.x1 <= m && bbox.x2 < w - m) pt = {bbox.x2, bbox.y2};
        else if (bbox.x2 >= w - m && bbox.x1 > m) pt = {bbox.x1, bbox.y2};
        else pt = {(bbox.x1 + bbox.x2) / 2, bbox.y2};
        cpt = alignedCenter(Box{pt.x, pt.y, pt.x, pt.y}, *camT);
        r->motionHistory.push_back(cpt);
        if (r->motionHistory.size() > 7) r->motionHistory.erase(r->motionHistory.begin(), r->motionHistory.end() - 7);
        std::vector<double> xs, ys;
        for (auto& p : r->motionHistory) { xs.push_back(p.x); ys.push_back(p.y); }
        cpt = {median(xs), median(ys)};   // 최근 7프레임의 중앙값으로 박스 떨림을 줄인다
    }
    const double tol = std::max(2.0, c.movementDiagonalRatio * bbox.diagonal());

    if (r->alertFired) {
        // 이미 알림을 낸 사건: 경계 흔들림이나 탐지 저하만으로는 해제하지 않고, 확실히 떠났을 때만 종료한다
        const bool departed =
            (reason == "parked" || reason == "outside_scope" || reason == "ignored") ||
            (reason == "candidate" &&
             dist(cpt, r->hasAlertAnchor ? r->alertAnchor : r->anchor) > std::max(2 * tol, 0.35 * bbox.diagonal()));
        if (departed) {
            if (!r->hasReleaseSince || !consecutive) { r->hasReleaseSince = true; r->releaseSince = now; }
            if (now - r->releaseSince >= c.departureConfirmSeconds) {
                incidents_.erase(r->incidentId);
                persist(now, true);
                r = newRecord(trackId, cls, bbox, now);
            }
        } else {
            r->hasReleaseSince = false;
        }
    }

    if (!r->alertFired) {
        if (reason != "candidate") {   // 단속 후보가 아니면 정차 시간을 처음부터 다시 센다
            r->observedSeconds = 0; r->hasDwellStart = false; r->zoneId.clear(); r->zoneType.clear();
            r->anchor = cpt; r->motionOutlierFrames = 0; r->motionHistory.clear();
        } else {
            bool moved = dist(cpt, r->anchor) > tol;
            if (stabilized) {   // 카메라 보정 모드: 연속 3프레임 이상 움직여야 이동으로 인정 (박스 떨림 방지)
                r->motionOutlierFrames = moved ? r->motionOutlierFrames + 1 : 0;
                moved = r->motionOutlierFrames >= c.motionConfirmFrames;
            }
            if (!r->hasDwellStart || moved || !consecutive || r->zoneId != zone) {
                r->anchor = cpt; r->observedSeconds = 0; r->hasDwellStart = true; r->dwellStartTime = now;
                r->motionOutlierFrames = 0;
            } else {
                r->observedSeconds += dt;
            }
            r->zoneId = zone; r->zoneType = "outside_line";
            if (r->observedSeconds + 1e-6 >= c.outsideDwellSeconds) {
                AlertEvent ev;
                ev.eventId = r->incidentId; ev.locationId = locationId_; ev.zoneId = zone; ev.zoneType = "outside_line";
                ev.trackId = trackId; ev.className = cls;
                ev.dwellSeconds = std::round(r->observedSeconds * 1000.0) / 1000.0; ev.videoTime = now; ev.bbox = bbox;
                onAlert_(ev);   // 콜백이 증거를 디스크에 저장하는 데 성공한 뒤에만 '알림 발행됨'으로 표시한다
                r->alertFired = true; r->hasAlertAnchor = true; r->alertAnchor = cpt;
                persist(now, true);
            }
        }
    }

    r->reason = reason; r->bbox = bbox; r->lastSeenTime = now;
    tracks_[trackId] = r;
    persist(now, false);
    return r;
}

void DwellManager::cleanupStaleTracks(double now) {
    const Config& c = cfg();
    bool expiredAlert = false;
    for (auto it = incidents_.begin(); it != incidents_.end();) {
        if (now - it->second->lastSeenTime > c.incidentAbsenceSeconds) { expiredAlert |= it->second->alertFired; it = incidents_.erase(it); }
        else ++it;
    }
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        auto& rec = it->second;
        if (!incidents_.count(rec->incidentId) || now - rec->lastSeenTime > c.trackTimeoutSeconds) it = tracks_.erase(it);
        else ++it;
    }
    if (expiredAlert) persist(now, true);
}

// ── 재시작 복구 파일 ────────────────────────────────────────────────────────
void DwellManager::persist(double now, bool force) {
    if (statePath_.empty()) return;
    if (!force && now - lastPersist_ < 5.0) return;   // 매 프레임 쓰지 않고 5초마다 쓴다
    lastPersist_ = now;
    std::ostringstream o;
    o << "[";
    bool first = true;
    for (auto& [id, r] : incidents_) {
        if (!r->alertFired) continue;
        o << (first ? "\n" : ",\n") << " {\"track_id\": " << r->trackId << ", \"class_name\": \"" << jsonEscape(r->className)
          << "\", \"incident_id\": \"" << r->incidentId << "\", \"bbox\": [" << num(r->bbox.x1) << ", " << num(r->bbox.y1) << ", "
          << num(r->bbox.x2) << ", " << num(r->bbox.y2) << "], \"anchor\": [" << num(r->anchor.x) << ", " << num(r->anchor.y)
          << "], \"last_seen_time\": " << num(r->lastSeenTime) << ", \"zone_id\": \"" << jsonEscape(r->zoneId)
          << "\", \"observed_seconds\": " << num(r->observedSeconds) << ", \"alert_anchor\": [" << num(r->alertAnchor.x)
          << ", " << num(r->alertAnchor.y) << "]}";
        first = false;
    }
    o << "\n]\n";
    auto path = std::filesystem::u8path(statePath_);
    std::filesystem::create_directories(path.parent_path());
    auto tmp = path; tmp += ".tmp";
    { std::ofstream f(tmp, std::ios::binary); f << o.str(); }
    std::filesystem::rename(tmp, path);
}

void DwellManager::restore() {
    cv::FileStorage fs(statePath_, cv::FileStorage::READ | cv::FileStorage::FORMAT_JSON);
    if (!fs.isOpened()) return;
    // 재시작하면 추적 ID가 다시 1번부터 매겨지므로, 복원한 사건은 ID가 아니라 '자리'로만 다시 연결한다
    for (auto it = fs.root().begin(); it != fs.root().end(); ++it) {
        cv::FileNode n = *it;
        auto r = std::make_shared<TrackRecord>();
        r->trackId = (int)n["track_id"]; r->className = (std::string)n["class_name"]; r->incidentId = (std::string)n["incident_id"];
        r->bbox = Box{(double)n["bbox"][0], (double)n["bbox"][1], (double)n["bbox"][2], (double)n["bbox"][3]};
        r->anchor = {(double)n["anchor"][0], (double)n["anchor"][1]};
        r->lastSeenTime = (double)n["last_seen_time"]; r->zoneId = (std::string)n["zone_id"];
        r->zoneType = "outside_line"; r->observedSeconds = (double)n["observed_seconds"];
        r->alertFired = true; r->hasAlertAnchor = true; r->alertAnchor = {(double)n["alert_anchor"][0], (double)n["alert_anchor"][1]};
        incidents_[r->incidentId] = r;
    }
}

}  // namespace pg
