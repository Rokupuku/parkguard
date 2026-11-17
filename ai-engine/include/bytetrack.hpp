// ByteTrack 추적기. 탐지된 박스에 프레임 간 같은 차량이면 같은 ID를 붙인다.
// ultralytics의 BYTETracker(bytetrack.yaml 기본값)와 같은 알고리즘을 C++로 구현했다.
#pragma once
#include "common.hpp"
#include "detector.hpp"
#include <memory>

namespace pg {

struct TrackedObject {
    Box box;        // 칼만 필터가 다듬은 박스 (ultralytics 결과와 동일하게 탐지 원본이 아님)
    int id;         // 추적 ID. 실행할 때마다 1번부터 새로 매겨지는 임시 번호
    float score;
    int cls;
};

struct ByteTrackParams {
    float trackHighThresh = 0.25f;   // 1차 매칭에 쓰는 높은 점수 기준
    float trackLowThresh = 0.1f;     // 2차 매칭(가려져 점수가 낮아진 차량)에 쓰는 낮은 점수 기준
    float newTrackThresh = 0.25f;    // 새 트랙을 만들 최소 점수
    int trackBuffer = 30;            // 놓친 트랙을 기억하는 프레임 수 (약 1초)
    float matchThresh = 0.8f;        // 1차 매칭 비용 한계
    bool fuseScore = true;           // IoU에 탐지 점수를 곱해 약한 탐지의 영향을 줄인다
    int frameRate = 30;
};

class ByteTracker {
public:
    explicit ByteTracker(ByteTrackParams p = {});
    std::vector<TrackedObject> update(const std::vector<Detection>& dets);   // 프레임마다 한 번 호출
    void reset();

    struct Impl;                     // 내부 구현(칼만 필터, 트랙 목록)
private:
    std::shared_ptr<Impl> impl_;
};

// 테스트용: 비용 행렬의 최적 배정 (비용이 thresh를 넘는 짝은 만들지 않는다)
void linearAssignment(const std::vector<std::vector<double>>& cost, int nRows, int nCols, double thresh,
                      std::vector<std::pair<int, int>>& matches, std::vector<int>& unmatchedRows, std::vector<int>& unmatchedCols);

}  // namespace pg
