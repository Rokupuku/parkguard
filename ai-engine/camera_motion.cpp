#include "camera_motion.hpp"

namespace pg {

CameraMotionEstimator::CameraMotionEstimator(int width, int minInliers, double minFraction)
    : targetWidth_(width), minInliers_(minInliers), minFraction_(minFraction), currentToRef_(cv::Mat::eye(3, 3, CV_64F)) {}

CameraEstimate CameraMotionEstimator::update(const cv::Mat& frame, const std::vector<Box>& excludeBoxes) {
    if (frame.empty()) throw std::invalid_argument("No camera frame");
    auto make = [&](bool valid, const char* reason, int n = 0, double frac = 0, double err = 0) {
        CameraEstimate e; e.transform = currentToRef_.clone(); e.valid = valid; e.reason = reason;
        e.nInliers = n; e.inlierFraction = frac; e.medianErrorPx = err; return e;
    };
    const double s = std::min(1.0, targetWidth_ / (double)frame.cols);
    cv::Mat small, gray;
    if (s != 1.0) cv::resize(frame, small, cv::Size(cvRound(frame.cols * s), cvRound(frame.rows * s)));
    else small = frame;
    cv::cvtColor(small, gray, cv::COLOR_BGR2GRAY);

    if (prev_.empty()) { prev_ = gray; prevScale_ = s; return make(true, "initial"); }
    if (prev_.size() != gray.size() || std::abs(prevScale_ - s) > 1e-6) { prev_ = gray; prevScale_ = s; return make(false, "frame_size_changed"); }

    // 움직이는 차량이 카메라 정렬에 영향을 주지 않도록 차량 영역을 특징점 검출에서 뺀다
    cv::Mat mask(prev_.size(), CV_8U, cv::Scalar(255));
    const int pad = 6;
    for (const Box& b : excludeBoxes) {
        cv::rectangle(mask, cv::Point(std::max(0, (int)(b.x1 * s - pad)), std::max(0, (int)(b.y1 * s - pad))),
                      cv::Point(std::min(mask.cols - 1, (int)(b.x2 * s + pad)), std::min(mask.rows - 1, (int)(b.y2 * s + pad))), cv::Scalar(0), cv::FILLED);
    }
    std::vector<cv::Point2f> pts;
    cv::goodFeaturesToTrack(prev_, pts, 400, 0.012, 11, mask, 7);
    if ((int)pts.size() < minInliers_) { prev_ = gray; return make(false, "few_background_features"); }

    std::vector<cv::Point2f> nxt;
    std::vector<uchar> status;
    std::vector<float> err;
    cv::calcOpticalFlowPyrLK(prev_, gray, pts, nxt, status, err, cv::Size(19, 19), 3,
                             cv::TermCriteria(cv::TermCriteria::EPS | cv::TermCriteria::COUNT, 20, 0.02));
    prev_ = gray;
    std::vector<cv::Point2f> oldP, newP;
    for (size_t i = 0; i < pts.size(); ++i) if (status[i]) { oldP.push_back(pts[i]); newP.push_back(nxt[i]); }
    if ((int)oldP.size() < minInliers_) return make(false, "few_tracked_features");

    // 이동 + 회전 + 균일 확대만 허용하는 변환을 RANSAC으로 추정 (이상치에 강함)
    std::vector<uchar> inliers;
    cv::Mat affine = cv::estimateAffinePartial2D(oldP, newP, inliers, cv::RANSAC, 2.5, 2000, 0.995, 12);
    if (affine.empty() || inliers.empty()) return make(false, "ransac_failed");
    int n = 0;
    for (uchar v : inliers) n += v > 0;
    const double frac = (double)n / oldP.size();
    std::vector<double> errs;
    for (size_t i = 0; i < oldP.size(); ++i) {
        if (!inliers[i]) continue;
        double ex = affine.at<double>(0, 0) * oldP[i].x + affine.at<double>(0, 1) * oldP[i].y + affine.at<double>(0, 2) - newP[i].x;
        double ey = affine.at<double>(1, 0) * oldP[i].x + affine.at<double>(1, 1) * oldP[i].y + affine.at<double>(1, 2) - newP[i].y;
        errs.push_back(std::hypot(ex, ey));
    }
    const double error = n ? median(errs) : 1e18;
    const double scale = std::hypot(affine.at<double>(0, 0), affine.at<double>(0, 1));
    const double angle = std::abs(std::atan2(affine.at<double>(0, 1), affine.at<double>(0, 0)) * 180.0 / CV_PI);
    const double disp = std::hypot(affine.at<double>(0, 2), affine.at<double>(1, 2)) / s;
    if (n < minInliers_ || frac < minFraction_ || error > 1.8) return make(false, "unreliable_background", n, frac, error / s);
    if (!(0.975 <= scale && scale <= 1.025) || angle > 2.0 || disp > 30.0) return make(false, "camera_jump_or_zoom", n, frac, error / s);

    // affine은 '이전 -> 현재'(축소 좌표). 원본 픽셀 좌표로 환산해 누적한다.
    cv::Mat af = cv::Mat::eye(3, 3, CV_64F);
    affine(cv::Rect(0, 0, 2, 2)).copyTo(af(cv::Rect(0, 0, 2, 2)));
    af.at<double>(0, 2) = affine.at<double>(0, 2) / s;
    af.at<double>(1, 2) = affine.at<double>(1, 2) / s;
    currentToRef_ = currentToRef_ * af.inv();
    return make(true, "estimated", n, frac, error / s);
}

cv::Point2d alignedCenter(const Box& b, const cv::Mat& T) {
    const double x = (b.x1 + b.x2) / 2, y = (b.y1 + b.y2) / 2;
    const double px = T.at<double>(0, 0) * x + T.at<double>(0, 1) * y + T.at<double>(0, 2);
    const double py = T.at<double>(1, 0) * x + T.at<double>(1, 1) * y + T.at<double>(1, 2);
    const double pw = T.at<double>(2, 0) * x + T.at<double>(2, 1) * y + T.at<double>(2, 2);
    return {px / pw, py / pw};
}

}  // namespace pg
