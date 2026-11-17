// 알림 전송.  (파이썬 alert_client.py에 해당)
// 증거 사진과 이벤트를 먼저 디스크(outbox)에 저장한 뒤 서버로 보낸다. 서버가 꺼져 있어도 사건이 사라지지 않고,
// 같은 event_id로 다시 보내므로 서버가 중복을 걸러낸다.
#pragma once
#include "common.hpp"
#include "dwell.hpp"
#include <filesystem>

namespace pg {

// 가벼운 HTTP POST (외부 라이브러리 없이 소켓으로 구현). 성공 시 true, 응답 본문은 body에 담긴다.
bool httpPostJson(const std::string& url, const std::string& json, int timeoutMs, int& statusCode, std::string& body);

class AlertClient {
public:
    AlertClient(const std::string& outputDir, const std::string& serverUrl, bool enabled);
    void operator()(const AlertEvent& ev);                  // 알림 발생 시 DwellManager가 호출
    void flush(double now, bool force = false);             // outbox에 쌓인 사건을 서버로 전송 (2초마다)
    size_t pending() const;
    void setFrame(const cv::Mat* f) { frame_ = f; }         // 증거 사진으로 저장할 현재 프레임
    int count() const { return count_; }
    const std::filesystem::path& root() const { return root_; }

private:
    std::string eventJson(const AlertEvent& ev, const std::string& evidence, const std::string& createdAt, bool pretty) const;

    std::filesystem::path root_, outbox_;
    std::string serverUrl_;
    bool enabled_;
    const cv::Mat* frame_ = nullptr;
    int count_ = 0;
    double lastFlush_ = -1e18;
};

}  // namespace pg
