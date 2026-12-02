# 偽の提供元（試験専用・127.0.0.1 だけ）: nem.generate の確かめ（tests/generate）が使う。外へは何も送らない。
#   python -I fake_provider.py <返事の JSON> <要求の記録（1 行 1 JSON）> <ポートを書くファイル>
# 返事の JSON: {"<パス>": [返事, …]}。パスは NEM_TEST_AI_ENDPOINT が付ける形（/<元のホスト><元のパス>。例: /localhost/api/chat、
#   /api.anthropic.com/v1/messages、/api.openai.com/v1/chat/completions、/api.x.ai/v1/chat/completions）。
#   返事 = {"body": {…提供元の形の JSON…}, "status": 200, "delay": 秒, "hold": true}。hold は返さずに待つ（取り消し・上限の確かめ用。最大 25 秒）。
#   パスごとに順に 1 つずつ使い、尽きたら 500 を返す。/api/tags（モデルの一覧）は返事に無ければ fake-model 1 つを返す。
# 記録: {"path","method","headers":[小文字のヘッダ名],"body":要求の JSON}。鍵の値は書かない（ヘッダ名だけ）。
import json
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

replies = json.load(open(sys.argv[1], encoding="utf-8"))
log = sys.argv[2]
lock = threading.Lock()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def send(self, status, body):
        data = json.dumps(body, ensure_ascii=False).encode("utf-8")
        try:
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        except OSError:
            pass  # 取り消された（クライアントが切った）

    def record(self, body):
        with lock:
            with open(log, "a", encoding="utf-8") as f:
                f.write(json.dumps({"path": self.path.split("?")[0], "method": self.command,
                                    "headers": sorted(k.lower() for k in self.headers.keys()), "body": body}, ensure_ascii=False) + "\n")

    def next_reply(self):
        with lock:
            queue = replies.get(self.path.split("?")[0])
            return queue.pop(0) if queue else None

    def do_GET(self):
        self.record(None)
        r = self.next_reply()
        if r is None:
            self.send(200, {"models": [{"name": "fake-model"}]})
        else:
            self.send(r.get("status", 200), r.get("body", {}))

    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(n).decode("utf-8")) if n else None
        self.record(body)
        r = self.next_reply()
        if r is None:
            self.send(500, {"error": {"message": "台本の返事がありません"}})
            return
        if r.get("hold"):
            time.sleep(25)
            self.send(200, r.get("body", {}))
            return
        if r.get("delay"):
            time.sleep(r["delay"])
        self.send(r.get("status", 200), r.get("body", {}))


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
server.daemon_threads = True
with open(sys.argv[3], "w") as f:
    f.write(str(server.server_address[1]))
server.timeout = 1
end = time.time() + 240  # 放っておいても 4 分で終わる
while time.time() < end:
    server.handle_request()
