// (선택 기능) 손으로 든 카메라의 흔들림을 배경 특징점으로 추정해서, 차량 이동량에서 카메라 움직임을 뺀다.
// 파이썬 camera_motion.py에 해당. 차량을 찾는 기능이 아니라 '카메라가 얼마나 움직였나'만 계산한다.
#pragma once
#include "common.hpp"

namespace pg {

struct CameraEstimate {
    cv::Mat transform;            // 현재 프레임 -> 첫 프레임 좌표 변환 (3x3, CV_64F)
    bool valid = false;
    std::string reason;
    int nInliers = 0;
    double inlierFraction = 0, medianErrorPx = 0;
};

class CameraMotionEstimator {
public:
    explicit CameraMotionEstimator(int width = 960, int minInliers = 12, double minFraction = 0.55);
    // excludeBoxes: 이전 프레임에서 탐지된 차량 박스. 움직이는 차량이 카메라 정렬을 흔들지 않도록 특징점에서 뺀다.
    CameraEstimate update(const cv::Mat& frame, const std::vector<Box>& excludeBoxes = {});

private:
    int targetWidth_, minInliers_;
    double minFraction_;
    cv::Mat prev_;
    double prevScale_ = 1.0;
    cv::Mat currentToRef_;
};

// 박스 중심(여기서는 한 점짜리 박스)을 기준 좌표로 옮긴다
cv::Point2d alignedCenter(const Box& b, const cv::Mat& transform);

}  // namespace pg
