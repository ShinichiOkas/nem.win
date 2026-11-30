# 偽の Ollama（127.0.0.1 だけ）: 台本の返事を順に返し、受けた要求を書き残す。外へは何も送らない。
#   python -I fake_ollama.py <返事の JSON（配列）> <要求の記録（1 行 1 JSON）> <ポートを書くファイル>
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer

replies = json.load(open(sys.argv[1], encoding="utf-8"))
log = sys.argv[2]


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, body, kind="application/json"):
        data = body.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.send(json.dumps({"models": [{"name": "fake-model"}]}))

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        req = json.loads(self.rfile.read(n).decode("utf-8"))
        with open(log, "a", encoding="utf-8") as f:
            f.write(json.dumps({"path": self.path, "body": req}, ensure_ascii=False) + "\n")
        msg = replies.pop(0) if replies else {"role": "assistant", "content": "(台本の返事がありません)"}
        if "delay" in msg:  # 返事を待たせる（C-g で止める確かめ）
            time.sleep(msg.pop("delay"))
        full = {"model": "fake-model", "message": msg, "done": True, "done_reason": "stop"}
        if req.get("stream"):
            first = {"model": "fake-model", "message": msg, "done": False}
            last = {"model": "fake-model", "message": {"role": "assistant", "content": ""}, "done": True, "done_reason": "stop"}
            self.send(json.dumps(first, ensure_ascii=False) + "\n" + json.dumps(last) + "\n", "application/x-ndjson")
        else:
            self.send(json.dumps(full, ensure_ascii=False))


server = HTTPServer(("127.0.0.1", 0), Handler)
with open(sys.argv[3], "w") as f:
    f.write(str(server.server_address[1]))
server.timeout = 1

end = time.time() + 120  # 放っておいても 2 分で終わる
while time.time() < end:
    server.handle_request()
