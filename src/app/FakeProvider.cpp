// 台本の実行器の偽の提供元（FakeProvider.h）。返事の形は docs\spec\conformance.md §2 の setup.llm。
#include "FakeProvider.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace nem::app {

namespace {

struct Reply {
  std::string body = "{}";
  int status = 200;
  double delay = 0;  // 秒
  bool hold = false;
};

constexpr const char* kNonIntMark = "\"\\u0001nonint:";  // RemoteServer::neutralizeNonIntegerNumbers が小数に付ける印

// Value は小数を持たないので、読むときに小数は印付きの文字列になっている。書き出した JSON の中で元の数に戻す
std::string restoreNumbers(std::string json) {
  const std::string mark = kNonIntMark;
  for (std::size_t p = json.find(mark); p != std::string::npos; p = json.find(mark, p)) {
    const std::size_t end = json.find('"', p + mark.size());
    if (end == std::string::npos) break;
    const std::string number = json.substr(p + mark.size(), end - p - mark.size());
    json.replace(p, end - p + 1, number);
  }
  return json;
}

double numberOf(const Value& v) {
  if (v.isInt()) return static_cast<double>(v.i);
  if (v.isString()) {
    const std::wstring prefix = L"\x01nonint:";
    if (v.s.rfind(prefix, 0) == 0) return std::wcstod(v.s.c_str() + prefix.size(), nullptr);
  }
  return 0;
}

}  // namespace

struct FakeProvider::State {
  std::mutex m;
  std::map<std::string, std::deque<Reply>> replies;
  std::atomic<bool> stopping{false};
  SOCKET listener = INVALID_SOCKET;
  unsigned short port = 0;
  std::thread acceptor;
};

namespace {

bool closedByPeer(SOCKET s) {
  fd_set r;
  FD_ZERO(&r);
  FD_SET(s, &r);
  timeval tv{0, 100 * 1000};
  if (select(0, &r, nullptr, nullptr, &tv) <= 0) return false;
  char c;
  const int n = recv(s, &c, 1, MSG_PEEK);
  return n == 0 || n == SOCKET_ERROR;
}

// 秒だけ待つ。止められたか、相手が切った（取り消された）ら偽。
bool waitSeconds(SOCKET s, double seconds, const std::atomic<bool>& stopping) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<long long>(seconds * 1000));
  while (std::chrono::steady_clock::now() < end) {
    if (stopping.load()) return false;
    if (closedByPeer(s)) return false;
  }
  return true;
}

void sendAll(SOCKET s, const std::string& data) {
  std::size_t off = 0;
  while (off < data.size()) {
    const int n = send(s, data.data() + static_cast<int>(off), static_cast<int>(data.size() - off), 0);
    if (n <= 0) return;
    off += static_cast<std::size_t>(n);
  }
}

void serve(SOCKET s, std::shared_ptr<FakeProvider::State> st) {
  DWORD timeoutMs = 5000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof timeoutMs);
  std::string buf;
  std::size_t headerEnd = std::string::npos;
  char chunk[4096];
  while (headerEnd == std::string::npos && buf.size() < (1u << 20)) {
    const int n = recv(s, chunk, sizeof chunk, 0);
    if (n <= 0) {
      closesocket(s);
      return;
    }
    buf.append(chunk, static_cast<std::size_t>(n));
    headerEnd = buf.find("\r\n\r\n");
  }
  if (headerEnd == std::string::npos) {
    closesocket(s);
    return;
  }
  const std::string head = buf.substr(0, headerEnd);
  std::size_t contentLength = 0;
  {
    std::string lower = head;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::size_t p = lower.find("\r\ncontent-length:");
    if (p != std::string::npos) contentLength = static_cast<std::size_t>(std::strtoull(lower.c_str() + p + 17, nullptr, 10));
  }
  while (buf.size() < headerEnd + 4 + contentLength) {  // 本体は読み捨てる（要求の形は比べない）
    const int n = recv(s, chunk, sizeof chunk, 0);
    if (n <= 0) break;
    buf.append(chunk, static_cast<std::size_t>(n));
  }
  const std::size_t sp1 = head.find(' ');
  const std::size_t sp2 = sp1 == std::string::npos ? std::string::npos : head.find(' ', sp1 + 1);
  const std::string method = sp1 == std::string::npos ? "" : head.substr(0, sp1);
  std::string path = sp2 == std::string::npos ? "" : head.substr(sp1 + 1, sp2 - sp1 - 1);
  path = path.substr(0, path.find('?'));

  Reply reply;
  bool have = false;
  {
    std::lock_guard<std::mutex> g(st->m);
    auto it = st->replies.find(path);
    if (it != st->replies.end() && !it->second.empty()) {
      reply = std::move(it->second.front());
      it->second.pop_front();
      have = true;
    }
  }
  if (!have) {
    if (method == "GET") reply.body = R"({"models":[{"name":"fake-model"}]})";  // /api/tags は返事が無ければ fake-model 1 つ
    else {
      reply.status = 500;
      reply.body = R"({"error":{"message":"台本の返事がありません"}})";
    }
  }
  bool alive = true;
  if (reply.hold) alive = waitSeconds(s, 25, st->stopping);  // 返さずに待つ（取り消し・上限の確かめ用。最大 25 秒）
  else if (reply.delay > 0) alive = waitSeconds(s, reply.delay, st->stopping);
  if (alive) {
    sendAll(s, "HTTP/1.1 " + std::to_string(reply.status) + (reply.status >= 200 && reply.status < 300 ? " OK" : " Error") +
                   "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(reply.body.size()) +
                   "\r\nConnection: close\r\n\r\n" + reply.body);
    shutdown(s, SD_SEND);
  }
  closesocket(s);
}

}  // namespace

FakeProvider::FakeProvider() : state_(std::make_shared<State>()) {}

FakeProvider::~FakeProvider() { stop(); }

bool FakeProvider::start() {
  WSADATA d;
  if (WSAStartup(MAKEWORD(2, 2), &d) != 0) return false;
  SOCKET l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (l == INVALID_SOCKET) return false;
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = 0;
  inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  int len = sizeof a;
  if (bind(l, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(l, 64) != 0 ||
      getsockname(l, reinterpret_cast<sockaddr*>(&a), &len) != 0) {
    closesocket(l);
    return false;
  }
  state_->listener = l;
  state_->port = ntohs(a.sin_port);
  auto st = state_;
  st->acceptor = std::thread([st] {
    while (!st->stopping.load()) {
      fd_set r;
      FD_ZERO(&r);
      FD_SET(st->listener, &r);
      timeval tv{0, 100 * 1000};
      if (select(0, &r, nullptr, nullptr, &tv) <= 0) continue;
      SOCKET c = accept(st->listener, nullptr, nullptr);
      if (c == INVALID_SOCKET) continue;
      std::thread([c, st] { serve(c, st); }).detach();
    }
  });
  return true;
}

std::wstring FakeProvider::endpoint() const { return L"http://127.0.0.1:" + std::to_wstring(state_->port); }

void FakeProvider::setReplies(const Value& llm) {
  std::map<std::string, std::deque<Reply>> next;
  if (llm.isObject()) {
    for (const auto& kv : llm.object) {
      if (!kv.second.isList()) continue;
      for (const Value& r : kv.second.list) {
        Reply reply;
        if (const Value* b = r.get(L"body")) reply.body = restoreNumbers(wideToUtf8(b->jsonString()));
        if (const Value* s = r.get(L"status"); s && s->isInt()) reply.status = static_cast<int>(s->i);
        if (const Value* dl = r.get(L"delay")) reply.delay = numberOf(*dl);
        if (const Value* h = r.get(L"hold"); h && h->isBool()) reply.hold = h->b;
        next[wideToUtf8(kv.first)].push_back(std::move(reply));
      }
    }
  }
  std::lock_guard<std::mutex> g(state_->m);
  state_->replies = std::move(next);
}

void FakeProvider::stop() {
  if (!state_ || state_->listener == INVALID_SOCKET) return;
  state_->stopping = true;
  if (state_->acceptor.joinable()) state_->acceptor.join();
  closesocket(state_->listener);
  state_->listener = INVALID_SOCKET;
}

}  // namespace nem::app
