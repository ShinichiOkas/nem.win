# 表のランダムな編集: 持ち越した測り（差分で追う）と、測り直し（モードを出て入り直す）の桁の置き方が一致するか（窓なし）
#   python next/tests/display-table/fuzz.py next/build/nem-next.exe 1 16   （種の範囲。最後の行が bad 0 なら一致。next/lock.ps1 の下で）
import os, random, subprocess, sys, tempfile, shutil, re, time

EXE = os.path.abspath(sys.argv[1])
SEEDS = range(int(sys.argv[2]), int(sys.argv[3]))
BASE = "| 名前 | 数 |\n|---|--:|\n| りんご | 3 |\n| x | 1000 |\n\ntext\n| a | b | c |\n|:-:|---|---|\n| long long | | z\n"

def script(seed):
    r = random.Random(seed)
    out = ["key M-x", "type markdown-mode", "key RET"]
    # 本文を打ち込む
    for i, ln in enumerate(BASE.split("\n")):
        if i:
            out.append("key RET")
        if ln:
            out.append("type " + ln)
    out.append("key M-<")
    out.append("dump")
    checks = 0
    moves = ["C-n", "C-p", "C-f", "C-b", "C-e", "C-a", "M-<", "M->", "C-n", "C-f", "C-f"]
    edits = ["RET", "DEL", "C-d", "C-k", "C-y", "C-/", "C-k"]
    types = ["|", "a", "あいう", "-", ":", " ", "`", "\\", "```", "| zz |", "|---|"]
    for round_ in range(6):
        for _ in range(14):
            k = r.random()
            if k < 0.40:
                out.append("key " + r.choice(moves))
            elif k < 0.70:
                out.append("key " + r.choice(edits))
            else:
                out.append("type " + r.choice(types))
        out.append("key M-<")
        out.append("dump cells inc %d" % checks)
        out += ["key M-x", "type fundamental-mode", "key RET", "dump", "key M-x", "type markdown-mode", "key RET", "dump cells full %d" % checks]
        checks += 1
    return "\n".join(out) + "\n", checks

def lines_of(block):
    return [re.sub(r"    \{.*\}$", "", l) for l in block if l.startswith("| ")]

bad = 0
used = []
for seed in SEEDS:
    text, checks = script(seed)
    d = tempfile.mkdtemp(prefix="nem-fuzz-table-")
    try:
        sp = os.path.join(d, "s.txt"); op = os.path.join(d, "o.txt")
        open(sp, "w", encoding="utf-8", newline="\n").write(text)
        env = dict(os.environ, NEM_HOME=os.path.join(d, "home"), USERPROFILE=d, LOCALAPPDATA=os.path.join(d, "local"),
                   NEM_NO_SHELL_REGISTER="1", NEM_NO_CLIPBOARD="1", NEM_NO_CREDENTIALS="1")
        subprocess.run([EXE, "--drive", sp, op], env=env, cwd=d, timeout=120, stdin=subprocess.DEVNULL)
        res = open(op, encoding="utf-8").read().split("\n")
        blocks = {}; name = None
        for l in res:
            if l.startswith("##### "):
                name = l[6:]; blocks[name] = []
            elif name:
                blocks[name].append(l)
        n = 0; tables = 0
        for i in range(checks):
            a = lines_of(blocks.get("dump cells inc %d" % i, ["| missing-a"]))
            b = lines_of(blocks.get("dump cells full %d" % i, ["| missing-b"]))
            n += 1
            if a != b:
                bad += 1
                print("seed", seed, "check", i, "DIFF")
                for x, y in zip(a, b):
                    if x != y:
                        print(" inc ", x); print(" full", y); break
                break
        padded = 0
        for k, v in blocks.items():
            if k.startswith("dump cells inc"):
                for l in lines_of(v):
                    if "fill " in l: padded += 1
        print("seed", seed, "checks", n, "separator-fill lines", padded)
    finally:
        used.append(d)
for _ in range(60):  # WebView2 の子が終わるまで（数秒）、利用者データのファイルは消せない
    for d in used:
        shutil.rmtree(d, ignore_errors=True)
    used = [d for d in used if os.path.exists(d)]
    if not used:
        break
    time.sleep(0.25)
print("bad", bad)
sys.exit(1 if bad else 0)
