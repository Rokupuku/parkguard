#include "detector.hpp"
#include <stdexcept>

namespace pg {

Detector::Detector(const std::string& onnxPath, int inH, int inW, int numClasses, float nmsIou)
    : inH_(inH), inW_(inW), nc_(numClasses), nmsIou_(nmsIou) {
    net_ = cv::dnn::readNetFromONNX(onnxPath);
    if (net_.empty()) throw std::runtime_error("ONNX 모델을 읽을 수 없습니다: " + onnxPath);
    net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
}

void Detector::setBackend(const std::string& name) {
    if (name == "openvino") {
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_INFERENCE_ENGINE);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    } else if (name == "cuda") {
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_CUDA);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CUDA);
    } else {
        net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }
}

void Detector::warmup(int times) {
    cv::Mat blank(inH_, inW_, CV_8UC3, cv::Scalar(114, 114, 114));
    for (int i = 0; i < times; ++i) detect(blank, 0.99f);
}

std::vector<Detection> Detector::detect(const cv::Mat& frame, float confThreshold) {
    // 1) 레터박스: 비율을 유지하며 입력 크기에 맞추고 남는 부분을 회색(114)으로 채운다 (ultralytics와 동일)
    const int h = frame.rows, w = frame.cols;
    const double r = std::min((double)inH_ / h, (double)inW_ / w);
    const int newW = (int)std::lround(w * r), newH = (int)std::lround(h * r);
    const double dw = (inW_ - newW) / 2.0, dh = (inH_ - newH) / 2.0;
    const int left = (int)std::lround(dw - 0.1), top = (int)std::lround(dh - 0.1);
    cv::Mat resized;
    if (newW != w || newH != h) cv::resize(frame, resized, cv::Size(newW, newH), 0, 0, cv::INTER_LINEAR);
    else resized = frame;
    cv::Mat canvas(inH_, inW_, CV_8UC3, cv::Scalar(114, 114, 114));
    resized.copyTo(canvas(cv::Rect(left, top, newW, newH)));

    // 2) 전처리: 0~1로 정규화, BGR -> RGB, NCHW 블롭
    cv::Mat blob = cv::dnn::blobFromImage(canvas, 1.0 / 255.0, cv::Size(inW_, inH_), cv::Scalar(), true, false);
    net_.setInput(blob);
    std::vector<cv::Mat> outs;
    net_.forward(outs, net_.getUnconnectedOutLayersNames());

    // 3) 디코딩: 특징맵 3개(stride 8/16/32)에서 박스·점수를 계산
    const float logitThr = std::log(confThreshold / (1.0f - confThreshold));   // 점수 비교를 로짓에서 해 exp 호출을 줄인다
    std::vector<cv::Rect2d> boxes[8];
    std::vector<float> scores[8];
    std::vector<int> classIdx;
    const int C = 4 * kRegMax + nc_;
    for (const cv::Mat& o : outs) {
        if (o.dims != 4 || o.size[1] != C) continue;
        const int gh = o.size[2], gw = o.size[3];
        const float stride = (float)inW_ / gw;
        const float* p = (const float*)o.data;
        const int plane = gh * gw;
        for (int y = 0; y < gh; ++y) {
            for (int x = 0; x < gw; ++x) {
                const int pos = y * gw + x;
                int best = 0;
                float bestLogit = p[(4 * kRegMax + 0) * plane + pos];
                for (int k = 1; k < nc_; ++k) {
                    float v = p[(4 * kRegMax + k) * plane + pos];
                    if (v > bestLogit) { bestLogit = v; best = k; }
                }
                if (bestLogit < logitThr) continue;
                // DFL: 각 변(l,t,r,b)마다 16칸 분포를 softmax 한 뒤 기댓값을 거리로 쓴다
                float d[4];
                for (int side = 0; side < 4; ++side) {
                    float mx = -1e30f;
                    for (int j = 0; j < kRegMax; ++j) mx = std::max(mx, p[(side * kRegMax + j) * plane + pos]);
                    float sum = 0, acc = 0;
                    for (int j = 0; j < kRegMax; ++j) {
                        float e = std::exp(p[(side * kRegMax + j) * plane + pos] - mx);
                        sum += e; acc += e * j;
                    }
                    d[side] = acc / sum;
                }
                const float ax = x + 0.5f, ay = y + 0.5f;   // 격자 중심(앵커)
                double x1 = (ax - d[0]) * stride, y1 = (ay - d[1]) * stride;
                double x2 = (ax + d[2]) * stride, y2 = (ay + d[3]) * stride;
                // 레터박스 좌표 -> 원본 프레임 좌표
                x1 = (x1 - left) / r; x2 = (x2 - left) / r; y1 = (y1 - top) / r; y2 = (y2 - top) / r;
                x1 = std::clamp(x1, 0.0, (double)w); x2 = std::clamp(x2, 0.0, (double)w);
                y1 = std::clamp(y1, 0.0, (double)h); y2 = std::clamp(y2, 0.0, (double)h);
                if (x2 <= x1 || y2 <= y1) continue;
                float score = 1.0f / (1.0f + std::exp(-bestLogit));
                if (best >= 8) continue;
                boxes[best].emplace_back(x1, y1, x2 - x1, y2 - y1);
                scores[best].push_back(score);
            }
        }
    }

    // 4) 클래스별 NMS (겹친 박스 정리)
    std::vector<Detection> result;
    for (int k = 0; k < std::min(nc_, 8); ++k) {
        if (boxes[k].empty()) continue;
        std::vector<int> keep;
        cv::dnn::NMSBoxes(boxes[k], scores[k], confThreshold, nmsIou_, keep);
        for (int i : keep) {
            const cv::Rect2d& b = boxes[k][i];
            result.push_back({Box{b.x, b.y, b.x + b.width, b.y + b.height}, scores[k][i], k});
        }
    }
    std::sort(result.begin(), result.end(), [](const Detection& a, const Detection& b) { return a.score > b.score; });
    if (result.size() > 300) result.resize(300);
    return result;
}

}  // namespace pg
