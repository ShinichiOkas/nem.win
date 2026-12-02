# M-x doctor の確かめ（scripts/doctor-test.ps1）: 偽の提供元が受けた要求の形を調べる。
#   python -I check_requests.py <要求の記録（tests/generate/fake/fake_provider.py の jsonl）>
# 台本（30-doctor.json）は画面の本文と状態を調べ、ここは送った会話（履歴・上限・失敗後の再送・新しい会話）を調べる。
import json
import sys

reqs = [json.loads(l) for l in open(sys.argv[1], encoding="utf-8") if l.strip()]
chat = [r for r in reqs if r["path"] == "/localhost/api/chat" and r["method"] == "POST"]
failed = 0


def check(name, ok, detail=""):
    global failed
    if ok:
        print("PASS " + name)
    else:
        failed += 1
        print("FAIL " + name + " " + str(detail)[:800])


SYSTEM = "あなたはテキストエディタ nem の中で会話する聞き役のアシスタントです。日本語で、短く簡潔に、親しみやすく答えてください。"
A1 = "はい、こんにちは。\n何かお話ししますか？"
S = {"role": "system", "content": SYSTEM}


def u(t): return {"role": "user", "content": t}
def a(t): return {"role": "assistant", "content": t}


check("doctor: 要求は 10 本（成功 7・失敗 1・取り消し 1・閉じた 1）", len(chat) == 10, len(chat))
if len(chat) == 10:
    m = [r["body"]["messages"] for r in chat]
    check("doctor: 1 回目は system と利用者の発言だけ", m[0] == [S, u("こんにちは")], m[0])
    check("doctor: 2 回目は履歴（AI の返事を含む）と複数行の発言", m[1] == [S, u("こんにちは"), a(A1), u("二つ目\nです")], m[1])
    check("doctor: 失敗した発言は履歴に入らず、再送は同じ形", m[2] == m[3] and m[2][-1] == u("三つ目") and len(m[2]) == 6, (m[2], m[3]))
    check("doctor: 取り消した発言は次の要求の履歴に入らない（新しい会話では履歴が空）", m[5] == [S, u("新しい会話")], m[5])
    check("doctor: 取り消し前の要求は直前までの履歴を持つ", m[4][-1] == u("四つ目") and len(m[4]) == 8, m[4])
    check("doctor: 上限 4 のとき 履歴は続く（新しい会話の 2 発言を落として a から）", m[7] == [S, u("a"), a("返事 a"), u("b")], m[7])
    check("doctor: 上限を超えたら古い発言を落とす（先頭が AI の発言にならない）", m[8][1:] == [u("b"), a("返事 b"), u("c")], m[8])
    check("doctor: 閉じる前の最後の要求も同じ（上限 4。入力欄に残っていた文に続けて打った分も送る）", m[9][1:] == [u("c"), a("返事 c"), u("入力中閉じる")], m[9])
    check("doctor: 要求の鍵は model・stream・messages だけ（tag・ツールを送らない）",
          all(sorted(r["body"].keys()) == ["messages", "model", "stream"] for r in chat), [sorted(r["body"].keys()) for r in chat])
    check("doctor: 送信は利用者の会話だけ（system は設定項目の既定）", all(x[0] == S for x in m), [x[0] for x in m])
sys.exit(1 if failed else 0)
