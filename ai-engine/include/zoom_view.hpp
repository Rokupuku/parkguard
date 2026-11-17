// 클릭 확대 보기.  (파이썬 zoom_view.py에 해당)
// 감지 화면에서 알림이 발생한 차량(빨간 박스)을 클릭하면, 그 차량을 원본 해상도에서 잘라 확대한 'zoom' 창을 연다.
//  - 확대 중인 차량은 추적 ID를 따라가므로 조금 움직여도 계속 따라간다.
//  - 같은 박스를 다시 클릭하거나 빈 곳을 클릭하면 닫힌다. 정상 주차 차량은 반응하지 않는다.
#pragma once
#include "common.hpp"

namespace pg {

struct ZoomCar {
    int tid;
    Box bbox;
    bool alert;
    double seconds;
};

class ZoomViewer {
public:
    ZoomViewer(std::string window = "parking_monitor", std::string zoomWindow = "zoom", cv::Size outSize = {640, 480},
               double pad = 0.9, double holdSeconds = 2.0, double clickSlackPx = 8);
    void attach(double displayScale);        // 감지 창에 마우스 처리기를 붙인다 (displayScale = 표시 너비 / 원본 너비)
    void click(double displayX, double displayY) { pending_ = {displayX / scale_, displayY / scale_}; hasPending_ = true; }   // 테스트용
    // view: 감지 결과가 그려진 화면(강조 표시를 추가), frame: 원본, cars: 현재 프레임의 차량 목록, now: 현재 시각
    void process(cv::Mat& view, const cv::Mat& frame, const std::vector<ZoomCar>& cars, double now);
    bool isOpen() const { return windowOpen_; }
    int target() const { return target_; }

private:
    static void onMouse(int event, int x, int y, int flags, void* self);
    cv::Mat crop(const cv::Mat& frame, const Box& b, double& k) const;
    void closeWindow();

    std::string window_, zoomWindow_;
    cv::Size out_;
    double pad_, hold_, slack_, scale_ = 1.0;
    bool hasPending_ = false;
    cv::Point2d pending_;
    int target_ = -1;                        // 확대 중인 추적 ID (-1이면 없음)
    Box lastBox_;
    bool hasLast_ = false;
    double lastSeen_ = 0;
    std::string info_;
    bool windowOpen_ = false;
};

}  // namespace pg
