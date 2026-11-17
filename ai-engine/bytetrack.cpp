#include "bytetrack.hpp"
#include <map>
#include <set>

namespace pg {

// ── 칼만 필터 (상태: 중심 x, y, 가로세로비 a, 높이 h와 각각의 속도) ───────────────
using Vec4 = cv::Matx41d;
using Vec8 = cv::Matx<double, 8, 1>;
using Mat4 = cv::Matx44d;
using Mat8 = cv::Matx<double, 8, 8>;
using Mat48 = cv::Matx<double, 4, 8>;

struct KalmanFilterXYAH {
    Mat8 F = Mat8::eye();
    Mat48 H = Mat48::zeros();
    const double wp = 1.0 / 20, wv = 1.0 / 160;   // 위치·속도 불확실성 비율
    KalmanFilterXYAH() { for (int i = 0; i < 4; ++i) { F(i, i + 4) = 1.0; H(i, i) = 1.0; } }

    static Mat8 diagSq(const double s[8]) { Mat8 m = Mat8::zeros(); for (int i = 0; i < 8; ++i) m(i, i) = s[i] * s[i]; return m; }

    void initiate(const Vec4& z, Vec8& mean, Mat8& cov) const {
        mean = Vec8(z(0), z(1), z(2), z(3), 0, 0, 0, 0);
        const double h = z(3);
        const double s[8] = {2 * wp * h, 2 * wp * h, 1e-2, 2 * wp * h, 10 * wv * h, 10 * wv * h, 1e-5, 10 * wv * h};
        cov = diagSq(s);
    }
    void predict(Vec8& mean, Mat8& cov) const {
        const double h = mean(3);
        const double s[8] = {wp * h, wp * h, 1e-2, wp * h, wv * h, wv * h, 1e-5, wv * h};
        mean = F * mean;
        cov = F * cov * F.t() + diagSq(s);
    }
    void update(Vec8& mean, Mat8& cov, const Vec4& z) const {
        const double h = mean(3);
        const double s[4] = {wp * h, wp * h, 1e-1, wp * h};
        Mat4 R = Mat4::zeros();
        for (int i = 0; i < 4; ++i) R(i, i) = s[i] * s[i];
        Vec4 projMean = H * mean;
        Mat4 projCov = H * cov * H.t() + R;
        cv::Matx<double, 8, 4> K = cov * H.t() * projCov.inv(cv::DECOMP_CHOLESKY);
        mean = mean + K * (z - projMean);
        cov = cov - K * projCov * K.t();
    }
};

// ── 트랙 하나 ───────────────────────────────────────────────────────────────
enum class TrackState { New, Tracked, Lost, Removed };

struct STrack {
    double tlwh0[4];                 // 탐지 직후의 박스 (좌상단 x, y, 폭, 높이)
    Vec8 mean = Vec8::zeros();
    Mat8 cov = Mat8::zeros();
    bool hasMean = false;
    TrackState state = TrackState::New;
    bool isActivated = false;
    int trackId = 0, frameId = 0, startFrame = 0;
    float score = 0;
    int cls = 0;

    STrack(const Box& b, float s, int c) : score(s), cls(c) {
        tlwh0[0] = b.x1; tlwh0[1] = b.y1; tlwh0[2] = b.w(); tlwh0[3] = b.h();
    }
    void tlwh(double out[4]) const {
        if (!hasMean) { for (int i = 0; i < 4; ++i) out[i] = tlwh0[i]; return; }
        const double h = mean(3), w = mean(2) * h;
        out[0] = mean(0) - w / 2; out[1] = mean(1) - h / 2; out[2] = w; out[3] = h;
    }
    Box xyxy() const { double t[4]; tlwh(t); return Box{t[0], t[1], t[0] + t[2], t[1] + t[3]}; }
    static Vec4 toXYAH(const double t[4]) { return Vec4(t[0] + t[2] / 2, t[1] + t[3] / 2, t[2] / t[3], t[3]); }

    void predict(const KalmanFilterXYAH& kf) {
        Vec8 m = mean;
        if (state != TrackState::Tracked) m(7) = 0;   // 놓친 트랙은 높이 속도를 0으로 둔다
        mean = m;
        kf.predict(mean, cov);
    }
    void activate(const KalmanFilterXYAH& kf, int frame, int newId) {
        trackId = newId;
        kf.initiate(toXYAH(tlwh0), mean, cov);
        hasMean = true;
        state = TrackState::Tracked;
        if (frame == 1) isActivated = true;   // 첫 프레임의 트랙은 바로 확정, 이후 새 트랙은 한 번 더 매칭돼야 확정
        frameId = frame; startFrame = frame;
    }
    void reActivate(const KalmanFilterXYAH& kf, const STrack& n, int frame) {
        double t[4]; n.tlwh(t);
        kf.update(mean, cov, toXYAH(t));
        state = TrackState::Tracked; isActivated = true; frameId = frame;
        score = n.score; cls = n.cls;
    }
    void update(const KalmanFilterXYAH& kf, const STrack& n, int frame) {
        frameId = frame;
        double t[4]; n.tlwh(t);
        kf.update(mean, cov, toXYAH(t));
        state = TrackState::Tracked; isActivated = true;
        score = n.score; cls = n.cls;
    }
};
using TrackPtr = std::shared_ptr<STrack>;

// ── 최적 배정 (헝가리안 알고리즘) ─────────────────────────────────────────────
static std::vector<int> hungarian(const std::vector<std::vector<double>>& a) {   // 정사각 비용 행렬 -> 행별 열 번호
    const int n = (int)a.size();
    const double INF = 1e18;
    std::vector<double> u(n + 1), v(n + 1);
    std::vector<int> p(n + 1), way(n + 1);
    for (int i = 1; i <= n; ++i) {
        p[0] = i;
        int j0 = 0;
        std::vector<double> minv(n + 1, INF);
        std::vector<char> used(n + 1, false);
        do {
            used[j0] = true;
            int i0 = p[j0], j1 = 0;
            double delta = INF;
            for (int j = 1; j <= n; ++j) {
                if (used[j]) continue;
                double cur = a[i0 - 1][j - 1] - u[i0] - v[j];
                if (cur < minv[j]) { minv[j] = cur; way[j] = j0; }
                if (minv[j] < delta) { delta = minv[j]; j1 = j; }
            }
            for (int j = 0; j <= n; ++j) {
                if (used[j]) { u[p[j]] += delta; v[j] -= delta; }
                else minv[j] -= delta;
            }
            j0 = j1;
        } while (p[j0] != 0);
        do { int j1 = way[j0]; p[j0] = p[j1]; j0 = j1; } while (j0);
    }
    std::vector<int> ans(n);
    for (int j = 1; j <= n; ++j) ans[p[j] - 1] = j - 1;
    return ans;
}

void linearAssignment(const std::vector<std::vector<double>>& cost, int nRows, int nCols, double thresh,
                      std::vector<std::pair<int, int>>& matches, std::vector<int>& unmatchedRows, std::vector<int>& unmatchedCols) {
    matches.clear(); unmatchedRows.clear(); unmatchedCols.clear();
    const int n = nRows, m = nCols;   // 행이 0개여도 열 개수를 알아야 모든 탐지를 '짝 없음'으로 돌려줄 수 있다
    if (n == 0 || m == 0) {
        for (int i = 0; i < n; ++i) unmatchedRows.push_back(i);
        for (int j = 0; j < m; ++j) unmatchedCols.push_back(j);
        return;
    }
    // lap.lapjv(extend_cost=True, cost_limit=thresh)와 같은 구성: 짝을 못 찾는 쪽에 thresh/2 비용의 가상 상대를 둔다
    const int N = n + m;
    std::vector<std::vector<double>> A(N, std::vector<double>(N, thresh / 2));
    for (int i = n; i < N; ++i) for (int j = m; j < N; ++j) A[i][j] = 0;
    for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) A[i][j] = cost[i][j];
    std::vector<int> ans = hungarian(A);
    std::vector<char> colUsed(m, false);
    for (int i = 0; i < n; ++i) {
        int j = ans[i];
        if (j < m && cost[i][j] <= thresh) { matches.emplace_back(i, j); colUsed[j] = true; }
        else unmatchedRows.push_back(i);
    }
    for (int j = 0; j < m; ++j) if (!colUsed[j]) unmatchedCols.push_back(j);
}

// ── 추적기 본체 ─────────────────────────────────────────────────────────────
struct ByteTracker::Impl {
    ByteTrackParams p;
    KalmanFilterXYAH kf;
    int frameId = 0, nextId = 1, maxTimeLost = 30;
    std::vector<TrackPtr> tracked, lost, removed;

    explicit Impl(ByteTrackParams params) : p(params) { maxTimeLost = (int)(p.frameRate / 30.0 * p.trackBuffer); }

    static std::vector<std::vector<double>> iouDistance(const std::vector<TrackPtr>& a, const std::vector<TrackPtr>& b) {
        std::vector<std::vector<double>> d(a.size(), std::vector<double>(b.size(), 1.0));
        for (size_t i = 0; i < a.size(); ++i) {
            Box ba = a[i]->xyxy();
            for (size_t j = 0; j < b.size(); ++j) d[i][j] = 1.0 - iou(ba, b[j]->xyxy());
        }
        return d;
    }
    std::vector<std::vector<double>> getDists(const std::vector<TrackPtr>& tr, const std::vector<TrackPtr>& det) const {
        auto d = iouDistance(tr, det);
        if (p.fuseScore)   // 1 - (IoU x 탐지점수)
            for (size_t i = 0; i < d.size(); ++i) for (size_t j = 0; j < d[i].size(); ++j) d[i][j] = 1.0 - (1.0 - d[i][j]) * det[j]->score;
        return d;
    }
    static std::vector<TrackPtr> joint(const std::vector<TrackPtr>& a, const std::vector<TrackPtr>& b) {
        std::set<int> ids;
        std::vector<TrackPtr> r = a;
        for (auto& t : a) ids.insert(t->trackId);
        for (auto& t : b) if (ids.insert(t->trackId).second) r.push_back(t);
        return r;
    }
    static std::vector<TrackPtr> sub(const std::vector<TrackPtr>& a, const std::vector<TrackPtr>& b) {
        std::set<int> ids;
        for (auto& t : b) ids.insert(t->trackId);
        std::vector<TrackPtr> r;
        for (auto& t : a) if (!ids.count(t->trackId)) r.push_back(t);
        return r;
    }
    static void removeDuplicates(std::vector<TrackPtr>& a, std::vector<TrackPtr>& b) {   // 같은 물체를 두 번 추적하는 경우 정리
        auto d = iouDistance(a, b);
        std::set<size_t> da, db;
        for (size_t i = 0; i < a.size(); ++i)
            for (size_t j = 0; j < b.size(); ++j)
                if (d[i][j] < 0.15) {
                    int ta = a[i]->frameId - a[i]->startFrame, tb = b[j]->frameId - b[j]->startFrame;
                    if (ta > tb) db.insert(j); else da.insert(i);
                }
        std::vector<TrackPtr> ra, rb;
        for (size_t i = 0; i < a.size(); ++i) if (!da.count(i)) ra.push_back(a[i]);
        for (size_t j = 0; j < b.size(); ++j) if (!db.count(j)) rb.push_back(b[j]);
        a = ra; b = rb;
    }

    std::vector<TrackedObject> update(const std::vector<Detection>& dets) {
        ++frameId;
        std::vector<TrackPtr> activated, refind, lostNow, removedNow;

        std::vector<TrackPtr> high, low;   // 점수에 따라 두 무리로 나눈다
        for (auto& d : dets) {
            auto t = std::make_shared<STrack>(d.box, d.score, d.cls);
            if (d.score >= p.trackHighThresh) high.push_back(t);
            else if (d.score > p.trackLowThresh) low.push_back(t);
        }

        std::vector<TrackPtr> unconfirmed, trackedConfirmed;
        for (auto& t : tracked) (t->isActivated ? trackedConfirmed : unconfirmed).push_back(t);

        // 1차 매칭: 높은 점수 탐지와 (추적 중 + 놓친) 트랙
        std::vector<TrackPtr> pool = joint(trackedConfirmed, lost);
        for (auto& t : pool) t->predict(kf);
        std::vector<std::pair<int, int>> matches; std::vector<int> uTrack, uDet;
        linearAssignment(getDists(pool, high), (int)pool.size(), (int)high.size(), p.matchThresh, matches, uTrack, uDet);
        for (auto& [it, id] : matches) {
            auto& tr = pool[it];
            if (tr->state == TrackState::Tracked) { tr->update(kf, *high[id], frameId); activated.push_back(tr); }
            else { tr->reActivate(kf, *high[id], frameId); refind.push_back(tr); }
        }

        // 2차 매칭: 남은 '추적 중' 트랙과 낮은 점수 탐지 (가려져 점수가 떨어진 차량을 살린다)
        std::vector<TrackPtr> rTracked;
        for (int i : uTrack) if (pool[i]->state == TrackState::Tracked) rTracked.push_back(pool[i]);
        std::vector<int> uTrack2, uDet2;
        linearAssignment(iouDistance(rTracked, low), (int)rTracked.size(), (int)low.size(), 0.5, matches, uTrack2, uDet2);
        for (auto& [it, id] : matches) {
            auto& tr = rTracked[it];
            if (tr->state == TrackState::Tracked) { tr->update(kf, *low[id], frameId); activated.push_back(tr); }
            else { tr->reActivate(kf, *low[id], frameId); refind.push_back(tr); }
        }
        for (int it : uTrack2) {
            auto& tr = rTracked[it];
            if (tr->state != TrackState::Lost) { tr->state = TrackState::Lost; lostNow.push_back(tr); }
        }

        // 미확정 트랙(처음 한 프레임만 본 트랙) 처리
        std::vector<TrackPtr> remainDet;
        for (int i : uDet) remainDet.push_back(high[i]);
        std::vector<int> uUnc, uDet3;
        linearAssignment(getDists(unconfirmed, remainDet), (int)unconfirmed.size(), (int)remainDet.size(), 0.7, matches, uUnc, uDet3);
        for (auto& [it, id] : matches) { unconfirmed[it]->update(kf, *remainDet[id], frameId); activated.push_back(unconfirmed[it]); }
        for (int it : uUnc) { unconfirmed[it]->state = TrackState::Removed; removedNow.push_back(unconfirmed[it]); }

        // 새 트랙 만들기
        for (int i : uDet3) {
            auto& t = remainDet[i];
            if (t->score < p.newTrackThresh) continue;
            t->activate(kf, frameId, nextId++);
            activated.push_back(t);
        }

        // 상태 정리: 너무 오래 놓친 트랙은 제거
        for (auto& t : lost)
            if (frameId - t->frameId > maxTimeLost) { t->state = TrackState::Removed; removedNow.push_back(t); }
        std::vector<TrackPtr> keep;
        for (auto& t : tracked) if (t->state == TrackState::Tracked) keep.push_back(t);
        tracked = joint(joint(keep, activated), refind);
        lost = sub(lost, tracked);
        lost.insert(lost.end(), lostNow.begin(), lostNow.end());
        lost = sub(lost, removed);
        removeDuplicates(tracked, lost);
        removed.insert(removed.end(), removedNow.begin(), removedNow.end());
        if (removed.size() > 1000) removed.erase(removed.begin(), removed.end() - 999);

        std::vector<TrackedObject> out;
        for (auto& t : tracked)
            if (t->isActivated) out.push_back({t->xyxy(), t->trackId, t->score, t->cls});
        return out;
    }
};

ByteTracker::ByteTracker(ByteTrackParams p) : impl_(std::make_shared<Impl>(p)) {}
std::vector<TrackedObject> ByteTracker::update(const std::vector<Detection>& dets) { return impl_->update(dets); }
void ByteTracker::reset() { impl_ = std::make_shared<Impl>(impl_->p); }

}  // namespace pg
