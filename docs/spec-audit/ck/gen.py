# 仕様の監査（概念・コマンド・キー）の台本を作る: *.nemt（1 行 1 段）→ conformance の形の JSON。
#   python -I docs\spec-audit\ck\gen.py <出力のディレクトリ> [<*.nemt> …]
#   powershell -File scripts\conformance.ps1 -SkipRegistry -ScriptDir <出力のディレクトリ>
# 段:
#   file <相対パス> <中身(JSON の文字列)>      始まる前に置くファイル
#   type <文字列>                              打つ（1 字ずつではなく確定文字列 1 つ）
#   typec <文字列>                             1 字ずつ打つ
#   keys <キー列>                              打鍵
#   call <名前> [<args の JSON>] [=> <期待の JSON>]
#   fail <名前> [<args の JSON>] => <誤りの文言>   呼んで誤りになり、文言が一致する
#   js <式> => <期待の文字列>                   eval-expression の戻り値
#   msg <文言>                                  current-message が一致する（msg だけなら空）
#   point <n> / text <JSON の文字列> / buf <名前>
#   remote <要求の JSON> => <応答の JSON>      外の口の要求（実行器の remote 段）
#   sleep <ミリ秒>
import json
import os
import sys


def split_json(s):
    """先頭の JSON の値と残り。"""
    d = json.JSONDecoder()
    v, i = d.raw_decode(s)
    return v, s[i:].strip()


def gen(path):
    steps, files = [], {}
    for no, line in enumerate(open(path, encoding="utf-8").read().split("\n"), 1):
        line = line.rstrip("\r")
        if not line.strip() or line.startswith("#"):
            continue
        op, _, rest = line.partition(" ")
        try:
            if op == "file":
                p, _, body = rest.partition(" ")
                files[p] = json.loads(body) if body else ""
                continue
            if op == "type":
                st = {"type": rest}
            elif op == "typec":
                for ch in rest:
                    steps.append({"type": ch, "_line": no})
                continue
            elif op == "keys":
                st = {"keys": rest}
            elif op in ("call", "fail"):
                expect = None
                has = False
                if " => " in rest or rest.endswith(" =>"):
                    rest, _, e = rest.partition(" =>")
                    e = e.strip()
                    has = True
                name, _, a = rest.strip().partition(" ")
                args = json.loads(a) if a.strip() else {}
                if op == "call":
                    st = {"call": name, "args": args}
                    if has:
                        st["expect"] = json.loads(e)
                else:
                    code = ("(function(){try{nem.call(%s,%s);return 'no error'}catch(x){return String(x.message===undefined?x:x.message)}})()"
                            % (json.dumps(name), json.dumps(args, ensure_ascii=False)))
                    st = {"call": "eval-expression", "args": {"code": code}, "expect": e}
            elif op == "js":
                code, _, e = rest.rpartition(" => ")
                st = {"call": "eval-expression", "args": {"code": code}, "expect": e}
            elif op == "msg":
                st = {"call": "current-message", "args": {}, "expect": rest}
            elif op == "point":
                st = {"call": "point", "args": {}, "expect": int(rest)}
            elif op == "text":
                st = {"call": "buffer-string", "args": {}, "expect": json.loads(rest)}
            elif op == "buf":
                st = {"call": "buffer-name", "args": {}, "expect": rest}
            elif op == "clip":  # 偽のクリップボードに入れる（中身は JSON の文字列。null は差し込むだけ）
                st = {"clipboard": json.loads(rest)}
            elif op == "clipis":
                st = {"clipboardIs": json.loads(rest)}
            elif op == "remote":  # 外の口の要求 1 行（JSON）と期待の応答（JSON）。実行器の remote 段（書く操作は先に set-option remote-allow-write を true にする）
                req, tail = split_json(rest)
                if not tail.startswith("=>"):
                    raise ValueError("remote needs => <応答の JSON>")
                st = {"remote": req, "expect": json.loads(tail[2:].strip())}
            elif op == "sleep":
                st = {"sleep": int(rest)}
            else:
                raise ValueError("unknown op " + op)
        except Exception as x:
            raise SystemExit(f"{path}:{no}: {x}")
        st["_line"] = no
        steps.append(st)
    name = os.path.splitext(os.path.basename(path))[0]
    return {"name": name, "setup": {"files": files}, "steps": steps}


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    srcs = sys.argv[2:]
    if not srcs:
        here = os.path.dirname(os.path.abspath(__file__))
        srcs = sorted(os.path.join(here, f) for f in os.listdir(here) if f.endswith(".nemt"))
    for s in srcs:
        j = gen(s)
        # 失敗の番号から元の行を引けるように、段の番号と行の対応を別に書く
        with open(os.path.join(out, j["name"] + ".map"), "w", encoding="utf-8") as f:
            for i, st in enumerate(j["steps"], 1):
                f.write(f"{i}\t{st.pop('_line')}\n")
        with open(os.path.join(out, j["name"] + ".json"), "w", encoding="utf-8") as f:
            json.dump(j, f, ensure_ascii=False, indent=1)
        print(j["name"], len(j["steps"]), "steps")


main()
