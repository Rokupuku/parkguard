#include "alert_client.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  using sock_t = SOCKET;
  static void closeSock(sock_t s) { closesocket(s); }
  static const sock_t kBadSock = INVALID_SOCKET;
#else
  #include <netdb.h>
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <unistd.h>
  using sock_t = int;
  static void closeSock(sock_t s) { ::close(s); }
  static const sock_t kBadSock = -1;
#endif

namespace fs = std::filesystem;

namespace pg {

// ── HTTP POST ───────────────────────────────────────────────────────────────
bool httpPostJson(const std::string& url, const std::string& json, int timeoutMs, int& statusCode, std::string& body) {
    statusCode = 0; body.clear();
    // http://host:port/path 분해 (https는 지원하지 않는다: 로컬 서버용)
    if (url.rfind("http://", 0) != 0) return false;
    std::string rest = url.substr(7), hostport = rest, path = "/";
    size_t slash = rest.find('/');
    if (slash != std::string::npos) { hostport = rest.substr(0, slash); path = rest.substr(slash); }
    std::string host = hostport, port = "80";
    size_t colon = hostport.find(':');
    if (colon != std::string::npos) { host = hostport.substr(0, colon); port = hostport.substr(colon + 1); }

#ifdef _WIN32
    static bool wsaInit = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }();
    if (!wsaInit) return false;
#endif
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) return false;
    sock_t s = kBadSock;
    for (addrinfo* p = res; p; p = p->ai_next) {
        s = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (s == kBadSock) continue;
#ifdef _WIN32
        DWORD tv = timeoutMs;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof tv);
#else
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
        if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) break;
        closeSock(s); s = kBadSock;
    }
    freeaddrinfo(res);
    if (s == kBadSock) return false;

    std::string req = "POST " + path + " HTTP/1.1\r\nHost: " + hostport + "\r\nContent-Type: application/json\r\n"
                      "Content-Length: " + std::to_string(json.size()) + "\r\nConnection: close\r\n\r\n" + json;
    size_t sent = 0;
    while (sent < req.size()) {
        int n = (int)send(s, req.data() + sent, (int)(req.size() - sent), 0);
        if (n <= 0) { closeSock(s); return false; }
        sent += n;
    }
    std::string resp;
    char buf[4096];
    for (;;) {
        int n = (int)recv(s, buf, sizeof buf, 0);
        if (n <= 0) break;
        resp.append(buf, n);
    }
    closeSock(s);
    if (resp.compare(0, 5, "HTTP/") != 0) return false;
    size_t sp = resp.find(' ');
    if (sp == std::string::npos) return false;
    statusCode = std::atoi(resp.c_str() + sp + 1);
    size_t hdrEnd = resp.find("\r\n\r\n");
    if (hdrEnd != std::string::npos) body = resp.substr(hdrEnd + 4);
    return true;
}

// 응답 JSON에서 "status" 값만 뽑는다 (예: {"status":"ok"})
static std::string jsonStatus(const std::string& body) {
    size_t k = body.find("\"status\"");
    if (k == std::string::npos) return "";
    size_t q1 = body.find('"', body.find(':', k) + 1);
    if (q1 == std::string::npos) return "";
    size_t q2 = body.find('"', q1 + 1);
    return q2 == std::string::npos ? "" : body.substr(q1 + 1, q2 - q1 - 1);
}

// ── AlertClient ─────────────────────────────────────────────────────────────
AlertClient::AlertClient(const std::string& outputDir, const std::string& serverUrl, bool enabled)
    : root_(fs::u8path(outputDir)), serverUrl_(serverUrl), enabled_(enabled) {
    outbox_ = root_ / "outbox";
    fs::create_directories(outbox_);
}

std::string AlertClient::eventJson(const AlertEvent& e, const std::string& evidence, const std::string& createdAt, bool pretty) const {
    const char* nl = pretty ? "\n  " : " ";
    std::ostringstream o;
    o << "{" << nl << "\"event_id\": \"" << e.eventId << "\"," << nl << "\"location_id\": \"" << jsonEscape(e.locationId) << "\"," << nl
      << "\"zone_id\": \"" << jsonEscape(e.zoneId) << "\"," << nl << "\"zone_type\": \"" << e.zoneType << "\"," << nl
      << "\"track_id\": " << e.trackId << "," << nl << "\"class_name\": \"" << e.className << "\"," << nl
      << "\"dwell_seconds\": " << num(e.dwellSeconds) << "," << nl << "\"video_time\": " << num(e.videoTime, 6) << "," << nl
      << "\"bbox\": [" << num(e.bbox.x1) << ", " << num(e.bbox.y1) << ", " << num(e.bbox.x2) << ", " << num(e.bbox.y2) << "]," << nl
      << "\"label\": \"주차구역 밖 장기 정차 의심\"," << nl << "\"run_id\": \"" << jsonEscape(root_.filename().u8string()) << "\"," << nl
      << "\"created_at\": \"" << createdAt << "\"," << nl
      << "\"evidence_file\": " << (evidence.empty() ? "null" : "\"" + jsonEscape(evidence) + "\"") << (pretty ? "\n" : " ") << "}";
    return o.str();
}

void AlertClient::operator()(const AlertEvent& ev) {
    std::string evidence;
    if (frame_ && !frame_->empty()) {   // 알림이 난 순간의 화면을 증거 사진으로 저장
        fs::create_directories(root_ / "evidence");
        const std::string name = ev.eventId + ".jpg";
        if (!cv::imwrite((root_ / "evidence" / fs::u8path(name)).u8string(), *frame_)) throw std::runtime_error("증거 이미지 저장 실패");
        evidence = "evidence/" + name;
    }
    const std::string created = isoUtcNow();
    // 이벤트를 임시 파일에 쓰고 이름을 바꿔 저장: 쓰는 도중 꺼져도 깨진 파일이 남지 않는다
    fs::path target = outbox_ / (ev.eventId + ".json"), tmp = target; tmp += ".tmp";
    { std::ofstream f(tmp, std::ios::binary); f << eventJson(ev, evidence, created, true); }
    fs::rename(tmp, target);
    { std::ofstream f(root_ / "events.jsonl", std::ios::binary | std::ios::app); f << eventJson(ev, evidence, created, false) << "\n"; }
    ++count_;
    std::cout << "[ALERT] " << ev.locationId << " " << ev.eventId << " " << ev.trackId << " " << num(ev.dwellSeconds) << std::endl;
}

size_t AlertClient::pending() const {
    size_t n = 0;
    for (auto& e : fs::directory_iterator(outbox_)) n += e.path().extension() == ".json";
    return n;
}

void AlertClient::flush(double now, bool force) {
    if (!enabled_) return;
    if (!force && now - lastFlush_ < 2.0) return;
    lastFlush_ = now;
    std::vector<fs::path> files;
    for (auto& e : fs::directory_iterator(outbox_)) if (e.path().extension() == ".json") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    if (files.size() > 3) files.resize(3);   // 한 번에 최대 3건
    for (auto& p : files) {
        std::ifstream f(p, std::ios::binary);
        std::string json((std::istreambuf_iterator<char>(f)), {});
        f.close();
        int code = 0; std::string body;
        bool ok = httpPostJson(serverUrl_, json, 1000, code, body);
        std::string st = ok ? jsonStatus(body) : "";
        if (!ok || code < 200 || code >= 300 || (st != "ok" && st != "duplicate")) {
            std::cout << "[WARN] 전송 보류; outbox에 보존: " << (ok ? "서버 응답 확인 실패(" + std::to_string(code) + ")" : "서버 연결 실패") << std::endl;
            break;
        }
        fs::remove(p);   // 서버가 받았을 때만 지운다 ('duplicate'도 이미 받았다는 뜻)
    }
}

}  // namespace pg
