#include "zoom_view.hpp"

namespace pg {

ZoomViewer::ZoomViewer(std::string window, std::string zoomWindow, cv::Size outSize, double pad, double hold, double slack)
    : window_(std::move(window)), zoomWindow_(std::move(zoomWindow)), out_(outSize), pad_(pad), hold_(hold), slack_(slack) {}

void ZoomViewer::attach(double displayScale) {
    scale_ = displayScale;
    cv::setMouseCallback(window_, &ZoomViewer::onMouse, this);
}

void ZoomViewer::onMouse(int event, int x, int y, int, void* self) {
    if (event != cv::EVENT_LBUTTONDOWN) return;
    auto* z = static_cast<ZoomViewer*>(self);
    z->pending_ = {x / z->scale_, y / z->scale_};   // 표시 좌표 -> 원본 좌표
    z->hasPending_ = true;
}

void ZoomViewer::closeWindow() {
    if (!windowOpen_) return;
    try { cv::destroyWindow(zoomWindow_); } catch (const cv::Exception&) {}
    windowOpen_ = false;
}

void ZoomViewer::process(cv::Mat& view, const cv::Mat& frame, const std::vector<ZoomCar>& cars, double now) {
    if (hasPending_) {
        hasPending_ = false;
        const ZoomCar* hit = nullptr;
        for (auto& c : cars) {
            if (!c.alert) continue;
            if (pending_.x < c.bbox.x1 - slack_ || pending_.x > c.bbox.x2 + slack_ || pending_.y < c.bbox.y1 - slack_ || pending_.y > c.bbox.y2 + slack_) continue;
            if (!hit || c.bbox.area() < hit->bbox.area()) hit = &c;   // 겹쳐 있으면 작은 박스를 고른다
        }
        if (hit) target_ = (hit->tid == target_) ? -1 : hit->tid;      // 다시 클릭하면 닫힘
        else target_ = -1;                                              // 빈 곳을 클릭하면 닫힘
    }

    if (target_ < 0) {
        closeWindow();
        bool anyAlert = false;
        for (auto& c : cars) anyAlert |= c.alert;
        if (anyAlert) cv::putText(view, "click a red box to zoom", {12, 62}, cv::FONT_HERSHEY_SIMPLEX, 0.7, {0, 220, 255}, 2);
        return;
    }

    const ZoomCar* car = nullptr;
    for (auto& c : cars) if (c.tid == target_) { car = &c; break; }
    bool lost = false;
    if (car) {
        lastBox_ = car->bbox; hasLast_ = true; lastSeen_ = now;
        info_ = "ID " + std::to_string(car->tid) + "  stopped " + num(car->seconds, 1) + "s";
    } else {
        lost = true;
        if (!hasLast_ || now - lastSeen_ > hold_) { target_ = -1; closeWindow(); return; }   // 한동안 안 보이면 자동으로 닫는다
    }

    const int pad = 6;   // 감지 화면에서 확대 중인 차량을 흰 테두리로 강조
    cv::rectangle(view, {(int)lastBox_.x1 - pad, (int)lastBox_.y1 - pad}, {(int)lastBox_.x2 + pad, (int)lastBox_.y2 + pad}, {255, 255, 255}, 3);
    cv::putText(view, "ZOOM", {(int)lastBox_.x1 - pad, (int)lastBox_.y2 + pad + 18}, cv::FONT_HERSHEY_SIMPLEX, 0.6, {255, 255, 255}, 2);

    double k = 1.0;
    cv::Mat zoom = crop(frame, lastBox_, k);
    std::string label = (lost ? "tracking lost  " : "") + info_ + "   x" + num(k, 1);
    cv::rectangle(zoom, {0, 0}, {out_.width, 34}, {30, 30, 30}, cv::FILLED);
    cv::putText(zoom, label, {10, 24}, cv::FONT_HERSHEY_SIMPLEX, 0.7, {255, 255, 255}, 2);
    cv::putText(zoom, "click again / empty area to close", {10, out_.height - 10}, cv::FONT_HERSHEY_SIMPLEX, 0.5, {210, 210, 210}, 1);
    if (!windowOpen_) { cv::namedWindow(zoomWindow_, cv::WINDOW_NORMAL); windowOpen_ = true; }
    cv::imshow(zoomWindow_, zoom);
}

// 차량 둘레에 여백을 두고 원본에서 잘라 out_ 크기로 키운다. 화면에 보이는 축소 영상이 아니라 원본에서 자르므로 선명하다.
cv::Mat ZoomViewer::crop(const cv::Mat& frame, const Box& b, double& k) const {
    const double W = frame.cols, H = frame.rows;
    const double bw = b.w(), bh = b.h(), aspect = (double)out_.width / out_.height;
    double ch = std::max(bh * (1 + 2 * pad_), 140.0), cw = ch * aspect;
    if (cw < bw * (1 + 2 * pad_)) { cw = bw * (1 + 2 * pad_); ch = cw / aspect; }   // 가로로 긴 차량이면 가로 기준
    if (cw > W) { cw = W; ch = W / aspect; }
    if (ch > H) { ch = H; cw = H * aspect; }
    const cv::Point2d c = b.center();
    const double x0 = std::min(std::max(c.x - cw / 2, 0.0), W - cw), y0 = std::min(std::max(c.y - ch / 2, 0.0), H - ch);   // 화면 밖으로 안 나가게
    cv::Rect roi((int)x0, (int)y0, std::max(1, (int)cw), std::max(1, (int)ch));
    roi &= cv::Rect(0, 0, frame.cols, frame.rows);
    cv::Mat zoom;
    cv::resize(frame(roi), zoom, out_, 0, 0, cv::INTER_CUBIC);
    k = out_.width / cw;
    cv::rectangle(zoom, {(int)((b.x1 - x0) * k), (int)((b.y1 - y0) * k)}, {(int)((b.x2 - x0) * k), (int)((b.y2 - y0) * k)}, {0, 0, 255}, 2);
    return zoom;
}

}  // namespace pg
