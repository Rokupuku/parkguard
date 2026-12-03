// 불법 주정차 감지 프로그램.  (파이썬 main.py에 해당)
// 영상 -> YOLO 탐지 -> ByteTrack 추적 -> ROI 판정 -> 정차 사건 -> 증거 저장·서버 전송 -> 화면/영상 출력
#include "alert_client.hpp"
#include "bytetrack.hpp"
#include "camera_motion.hpp"
#include "detector.hpp"
#include "dwell.hpp"
#include "location_manager.hpp"
#include "roi.hpp"
#include "zoom_view.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

namespace fs = std::filesystem;
using namespace pg;

struct Args {
    std::string location = "B", source, roi, model, output, serverUrl, motionMode = "legacy", backend = "opencv", root = ".";
    bool noServer = false, headless = false, save = false, allowDraft = false, dwellSet = false;
    int maxFrames = 0, imgH = 0, imgW = 0;
    double dwell = -1, edgeMargin = -1;
    float conf = -1;
};

static void usage() {
    std::cout <<
        "사용법: parkguard [옵션]\n"
        "  --location ID        장소 id (configs/locations.json에 등록된 이름, 기본 B)\n"
        "  --source 경로|번호|URL  영상 파일, 웹캠 번호(0), 또는 http/rtsp 주소 (생략 시 장소에 등록된 영상)\n"
        "  --roi 경로           ROI JSON (생략 시 장소에 등록된 파일)\n"
        "  --model 경로         ONNX 모델 (export_onnx.py로 만든 파일)\n"
        "  --imgsz 세로 가로      모델 입력 크기 (ONNX를 만들 때 정한 값과 같아야 함, 예: --imgsz 736 1280)\n"
        "  --conf 값            탐지 신뢰도 기준 (기본 0.4)\n"
        "  --dwell 초           정차 판정 시간 (기본 10)\n"
        "  --edge-margin 픽셀    화면 가장자리 판정 여백 (1920 폭 기준, 기본 2)\n"
        "  --backend 이름        opencv(기본) | openvino | cuda\n"
        "  --output 폴더         결과 폴더 (outputs/ 바로 아래만 허용, 생략 시 자동 생성)\n"
        "  --save               화면을 review.mp4로 저장\n"
        "  --headless           창을 띄우지 않음\n"
        "  --no-server          서버로 전송하지 않고 outbox에만 저장\n"
        "  --max-frames N       앞의 N프레임만 처리\n"
        "  --allow-draft-roi    검토 전(reviewed=false) ROI 사용 허용 (검증 전용)\n"
        "  --motion-mode 모드    legacy(기본) | camera (카메라 흔들림 보정, 실험용: --no-server 필수)\n"
        "  --server-url URL     알림 서버 주소 (기본 http://127.0.0.1:8000/alert)\n"
        "  --root 폴더          프로젝트 폴더 (기본: 현재 폴더)\n";
}

static Args parse(int argc, char** argv) {
    Args a;
    auto need = [&](int& i, const char* name) -> std::string {
        if (i + 1 >= argc) throw std::runtime_error(std::string(name) + " 값이 필요합니다");
        return argv[++i];
    };
    for (int i = 1; i < argc; ++i) {
        std::string k = argv[i];
        if (k == "--location") a.location = need(i, "--location");
        else if (k == "--source") a.source = need(i, "--source");
        else if (k == "--roi") a.roi = need(i, "--roi");
        else if (k == "--model") a.model = need(i, "--model");
        else if (k == "--imgsz") { a.imgH = std::stoi(need(i, "--imgsz")); a.imgW = std::stoi(need(i, "--imgsz")); }
        else if (k == "--conf") a.conf = std::stof(need(i, "--conf"));
        else if (k == "--dwell") { a.dwell = std::stod(need(i, "--dwell")); a.dwellSet = true; }
        else if (k == "--edge-margin") a.edgeMargin = std::stod(need(i, "--edge-margin"));
        else if (k == "--backend") a.backend = need(i, "--backend");
        else if (k == "--output") a.output = need(i, "--output");
        else if (k == "--server-url") a.serverUrl = need(i, "--server-url");
        else if (k == "--motion-mode") a.motionMode = need(i, "--motion-mode");
        else if (k == "--root") a.root = need(i, "--root");
        else if (k == "--max-frames") a.maxFrames = std::stoi(need(i, "--max-frames"));
        else if (k == "--save") a.save = true;
        else if (k == "--headless") a.headless = true;
        else if (k == "--no-server") a.noServer = true;
        else if (k == "--allow-draft-roi") a.allowDraft = true;
        else if (k == "--help" || k == "-h") { usage(); std::exit(0); }
        else throw std::runtime_error("알 수 없는 옵션: " + k + " (--help로 확인)");
    }
    return a;
}

// ── 화면 그리기 ─────────────────────────────────────────────────────────────
struct Shown { Box bbox; int tid; RecordPtr rec; };

static void drawOverlay(cv::Mat& frame, const std::vector<RoiZone>& zones, const std::vector<Shown>& boxes) {
    for (auto& z : zones) {
        cv::Scalar col = z.type == "inside_line" ? cv::Scalar(0, 200, 0) : z.type == "ignore" ? cv::Scalar(220, 80, 220) : cv::Scalar(255, 180, 0);
        std::vector<cv::Point> pts;
        for (auto& p : z.poly) pts.emplace_back(cvRound(p.x), cvRound(p.y));
        cv::polylines(frame, pts, true, col, 1);
    }
    for (auto& s : boxes) {
        const TrackRecord& r = *s.rec;
        const char* status = r.alertFired ? "alert" : r.hasDwellStart ? "watching" : "normal";
        cv::Scalar col = r.alertFired ? cv::Scalar(0, 0, 255) : r.hasDwellStart ? cv::Scalar(0, 140, 255) : cv::Scalar(0, 200, 255);
        cv::rectangle(frame, {(int)s.bbox.x1, (int)s.bbox.y1}, {(int)s.bbox.x2, (int)s.bbox.y2}, col, 2);
        char label[160];
        std::snprintf(label, sizeof label, "%d %s %.1fs %s", s.tid, status, r.observedSeconds, r.reason.c_str());
        cv::putText(frame, label, {(int)s.bbox.x1, std::max(12, (int)s.bbox.y1 - 5)}, cv::FONT_HERSHEY_SIMPLEX, 0.35, col, 1);
    }
}

static double wallClock() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

static bool allDigits(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }); }

static int run(const Args& a) {
    Config& c = cfg();
    if (a.dwellSet) {
        if (a.dwell <= 0) throw std::runtime_error("--dwell은 0보다 커야 합니다");
        c.outsideDwellSeconds = a.dwell;
    }
    if (a.conf > 0) c.confThreshold = a.conf;
    if (a.edgeMargin >= 0) c.edgeMarginPx = a.edgeMargin;
    if (!a.serverUrl.empty()) c.alertServerUrl = a.serverUrl;
    if (a.imgH > 0) { c.inferH = a.imgH; c.inferW = a.imgW; }
    const bool camMode = a.motionMode == "camera";
    if (a.motionMode != "legacy" && !camMode) throw std::runtime_error("--motion-mode는 legacy 또는 camera");
    if (camMode && !a.noServer) throw std::runtime_error("실험 실행은 반드시 --no-server로 실행해야 합니다.");

    const fs::path root = fs::absolute(fs::u8path(a.root));
    auto resolve = [&](const std::string& p) { fs::path q = fs::u8path(p); return q.is_absolute() ? q : root / q; };

    LocationInfo loc = getLocation(a.location, (root / "configs" / "locations.json").u8string());
    std::string source = a.source.empty() ? loc.videoSource : a.source;
    if (source.empty()) throw std::runtime_error(a.location + " 영상 미등록: --source와 --roi로 등록 후 검증하세요.");
    const bool camera = allDigits(source);
    const bool live = camera || source.rfind("http://", 0) == 0 || source.rfind("https://", 0) == 0 || source.rfind("rtsp://", 0) == 0;
    if (!live) source = resolve(source).u8string();

    const fs::path roiPath = resolve(a.roi.empty() ? loc.roiConfig : a.roi);
    RoiFile roiFile = RoiFile::load(roiPath.u8string());
    if (!roiFile.reviewed && !a.allowDraft)
        throw std::runtime_error("ROI가 검토 전입니다. 검증만 하려면 --allow-draft-roi; 운영 전 원본 영상으로 영역 확인 필요.");

    cv::VideoCapture cap;
    if (camera) cap.open(std::stoi(source)); else cap.open(source);
    if (!cap.isOpened()) throw std::runtime_error("영상 열기 실패: " + source);
    cv::Mat frame;
    if (!cap.read(frame) || frame.empty()) throw std::runtime_error("첫 프레임 없음");
    const int w = frame.cols, h = frame.rows;
    double fps = cap.get(cv::CAP_PROP_FPS);
    if (!(fps > 0)) { if (live) fps = 30; else throw std::runtime_error("FPS 확인 불가"); }

    std::vector<RoiZone> zones = buildZones(roiFile, {w, h});
    bool anyEnf = false;
    for (auto& z : zones) anyEnf |= (z.type == "enforcement" || z.type == "outside_line");
    if (!anyEnf) throw std::runtime_error("단속 대상 enforcement_zones가 없습니다. draw_roi로 설정하세요.");

    // 결과 폴더: 서버가 증거를 찾을 수 있도록 outputs/ 바로 아래만 허용
    std::string hex6 = uuid4().substr(0, 6);
    fs::path out = a.output.empty() ? root / "outputs" / (a.location + "_" + timestampNow() + "_" + hex6) : resolve(a.output);
    if (fs::weakly_canonical(out.parent_path()) != fs::weakly_canonical(root / "outputs"))
        throw std::runtime_error("--output은 서버 증거 조회를 위해 프로젝트 outputs/ 바로 아래 폴더를 사용하세요.");
    fs::create_directories(out);

    AlertClient client(out.u8string(), c.alertServerUrl, !a.noServer);
    std::string statePath;
    if (live) {   // 실시간 카메라만: 재시작해도 이미 낸 알림을 다시 내지 않도록 사건을 저장
        std::ostringstream key;
        key << std::hex << std::hash<std::string>{}(a.location + source + roiFile.toJson() + a.motionMode);
        statePath = (root / "runtime" / ("incidents_" + key.str() + ".json")).u8string();
    }
    DwellManager dm(zones, {w, h}, [&](const AlertEvent& e) { client(e); }, a.location, statePath);

    const std::string modelPath = a.model.empty() ? resolve(c.modelPath).u8string() : resolve(a.model).u8string();
    Detector detector(modelPath, c.inferH, c.inferW, (int)c.classNames.size(), c.nmsIou);
    detector.setBackend(a.backend);
    detector.warmup();
    ByteTracker tracker;
    CameraMotionEstimator estimator;

    cv::VideoWriter writer;
    if (a.save) {
        writer.open((out / "review.mp4").u8string(), cv::VideoWriter::fourcc('m', 'p', '4', 'v'), fps, {w, h});
        if (!writer.isOpened()) throw std::runtime_error("영상 저장기 초기화 실패");
    }
    ZoomViewer zoom;
    if (!a.headless) {
        cv::namedWindow("parking_monitor", cv::WINDOW_NORMAL);
        zoom.attach(std::min(w, 1280) / (double)w);   // 빨간 박스를 클릭하면 확대
    }
    std::ofstream trace(out / "tracks.jsonl", std::ios::binary);

    long n = 0, detections = 0, cameraUnreliable = 0;
    double lastLivePost = -1;
    std::vector<Box> prior;
    std::ostringstream cameraSamples;
    const auto started = std::chrono::steady_clock::now();
    std::cout << "[시작] " << a.location << " " << w << "x" << h << " " << fps << "fps, 모델 " << modelPath << std::endl;

    while (!frame.empty()) {
        CameraEstimate est;
        if (camMode) {
            est = estimator.update(frame, prior);
            if (!est.valid) ++cameraUnreliable;
            if (n % 100 == 0) {
                if (cameraSamples.tellp() > 0) cameraSamples << ",";
                cameraSamples << "{\"frame\": " << n << ", \"valid\": " << (est.valid ? "true" : "false") << ", \"reason\": \"" << est.reason
                              << "\", \"inliers\": " << est.nInliers << ", \"inlier_fraction\": " << num(est.inlierFraction, 2) << "}";
            }
        }
        const double ts = live ? wallClock() : n / fps;

        struct Row { Box box; int id; std::string cls; float conf; };
        std::vector<Row> rows;
        for (auto& t : tracker.update(detector.detect(frame, c.confThreshold)))
            rows.push_back({t.box, t.id, c.classNames[t.cls], t.score});
        prior.clear();
        std::vector<int> ids;
        for (auto& r : rows) { prior.push_back(r.box); ids.push_back(r.id); }
        dm.beginFrame(ids, ts);
        client.setFrame(&frame);

        std::vector<Shown> boxes;
        for (auto& r : rows) {
            RecordPtr rec = dm.update(r.id, r.cls, r.box, ts, r.conf, camMode ? &est.transform : nullptr, camMode ? est.valid : true);
            boxes.push_back({r.box, r.id, rec});
            trace << "{\"frame\": " << n << ", \"time\": " << num(ts, 6) << ", \"id\": " << r.id << ", \"class\": \"" << r.cls << "\", \"bbox\": ["
                  << num(r.box.x1) << ", " << num(r.box.y1) << ", " << num(r.box.x2) << ", " << num(r.box.y2) << "], \"conf\": " << num(r.conf, 4)
                  << ", \"reason\": \"" << rec->reason << "\", \"alert\": " << (rec->alertFired ? "true" : "false")
                  << ", \"observed\": " << num(rec->observedSeconds) << ", \"motion_outliers\": " << rec->motionOutlierFrames
                  << ", \"camera_valid\": " << (camMode ? (est.valid ? "true" : "false") : "null")
                  << ", \"camera_reason\": " << (camMode ? "\"" + est.reason + "\"" : "null") << "}\n";
        }
        detections += (long)rows.size();
        if (!a.noServer && ts - lastLivePost >= 0.45) {
            lastLivePost = ts;
            std::ostringstream live;
            live << "{\"frameWidth\":" << w << ",\"frameHeight\":" << h << ",\"detections\":[";
            for (size_t i = 0; i < rows.size(); ++i) {
                if (i) live << ",";
                const auto& row = rows[i];
                const TrackRecord& rec = *boxes[i].rec;
                const char* status = rec.alertFired ? "alert" : rec.hasDwellStart ? "watching" : "normal";
                live << "{\"trackId\":" << row.id
                     << ",\"className\":\"" << jsonEscape(row.cls) << "\""
                     << ",\"confidence\":" << num(row.conf, 3)
                     << ",\"bbox\":[" << num(row.box.x1, 1) << "," << num(row.box.y1, 1) << "," << num(row.box.x2, 1) << "," << num(row.box.y2, 1) << "]"
                     << ",\"status\":\"" << status << "\""
                     << ",\"reason\":\"" << jsonEscape(rec.reason) << "\""
                     << ",\"observedSeconds\":" << num(rec.observedSeconds, 1) << "}";
            }
            live << "]}";
            std::string frameUrl = c.alertServerUrl;
            const std::string suffix = "/alert";
            if (frameUrl.size() >= suffix.size() && frameUrl.compare(frameUrl.size() - suffix.size(), suffix.size(), suffix) == 0)
                frameUrl.replace(frameUrl.size() - suffix.size(), suffix.size(), "/api/engine/frame");
            int code = 0;
            std::string resp;
            httpPostJson(frameUrl, live.str(), 400, code, resp);
        }
        client.flush(ts);

        if (writer.isOpened() || !a.headless) {
            cv::Mat view = frame.clone();
            drawOverlay(view, zones, boxes);
            char hud[200];
            std::snprintf(hud, sizeof hud, "%s frame=%ld t=%.2fs alerts=%d", a.location.c_str(), n, live ? 0.0 : ts, client.count());
            cv::putText(view, hud, {10, h - 12}, cv::FONT_HERSHEY_SIMPLEX, 0.65, {255, 255, 255}, 2);
            if (!a.headless) {
                std::vector<ZoomCar> cars;
                for (auto& s : boxes) cars.push_back({s.tid, s.bbox, s.rec->alertFired, s.rec->observedSeconds});
                zoom.process(view, frame, cars, ts);
            }
            if (writer.isOpened()) writer.write(view);
            if (!a.headless) {
                cv::Mat shown;
                const int dw = std::min(w, 1280);
                cv::resize(view, shown, {dw, (int)(h * (double)dw / w)});
                cv::imshow("parking_monitor", shown);
                if ((cv::waitKey(1) & 0xff) == 'q') break;
            }
        }
        ++n;
        if (n % 100 == 0) std::cout << "[PROGRESS] " << n << std::endl;
        if (a.maxFrames && n >= a.maxFrames) break;
        if (!cap.read(frame)) frame.release();
    }
    trace.close();
    if (!a.headless) cv::destroyAllWindows();
    client.flush(live ? wallClock() : n / fps, true);

    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    std::ostringstream rep;
    rep << "{\n \"location\": \"" << jsonEscape(a.location) << "\",\n \"source\": \"" << jsonEscape(source) << "\",\n \"roi\": \"" << jsonEscape(roiPath.u8string())
        << "\",\n \"frames\": " << n << ",\n \"video_seconds\": " << num(n / fps) << ",\n \"detections\": " << detections << ",\n \"local_alerts\": " << client.count()
        << ",\n \"pending\": " << client.pending() << ",\n \"elapsed_seconds\": " << num(elapsed, 2) << ",\n \"roi_reviewed\": " << (roiFile.reviewed ? "true" : "false")
        << ",\n \"input_annotated\": " << (loc.inputAnnotated ? "true" : "false") << ",\n \"shape\": [" << w << ", " << h << "],\n \"motion_mode\": \"" << a.motionMode
        << "\",\n \"camera_unreliable_frames\": " << cameraUnreliable << ",\n \"camera_quality_samples\": [" << cameraSamples.str() << "]\n}\n";
    { std::ofstream f(out / "summary.json", std::ios::binary); f << rep.str(); }
    std::cout << rep.str();
    return 0;
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);   // 한글 출력
#endif
    try {
        return run(parse(argc, argv));
    } catch (const std::exception& e) {
        std::cerr << "[오류] " << e.what() << std::endl;
        return 1;
    }
}
