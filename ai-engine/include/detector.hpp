// YOLOv8 탐지기 (cv::dnn). 모델 밖에서 박스 디코딩(DFL + 앵커 + 시그모이드)을 직접 수행한다.
#pragma once
#include "common.hpp"
#include <opencv2/dnn.hpp>

namespace pg {

struct Detection {
    Box box;      // 원본 프레임 좌표
    float score;
    int cls;
};

class Detector {
public:
    // onnxPath: export_onnx.py로 만든 파일, (inH, inW): 그때 정한 입력 크기
    Detector(const std::string& onnxPath, int inH, int inW, int numClasses, float nmsIou);
    std::vector<Detection> detect(const cv::Mat& frame, float confThreshold);
    void warmup(int times = 3);   // 첫 추론은 느리므로 시작 전에 미리 돌려둔다
    // "opencv"(기본), "openvino"(OpenCV를 OpenVINO 지원으로 빌드했을 때), "cuda"(CUDA 빌드일 때)
    void setBackend(const std::string& name);

private:
    cv::dnn::Net net_;
    int inH_, inW_, nc_;
    float nmsIou_;
    static constexpr int kRegMax = 16;   // 박스 한 변을 16칸 분포로 예측(DFL)
};

}  // namespace pg
