# 監査の一覧（rows.txt: 章は @名前、行は「節|必須の中身|合・直・残・未・外|根拠」）から concepts-commands-keys.md を作る
import sys
from collections import OrderedDict
rows = []
chapter = None
for line in open(sys.argv[1], encoding='utf-8').read().split('\n'):
    if not line.strip():
        continue
    if line.startswith('@'):
        chapter = line[1:]
        continue
    sec, item, st, ev = line.split('|', 3)
    assert st in '合直残未外', line
    rows.append((chapter, sec, item, st, ev))
name = {'合': '合格', '直': '直した', '残': '残り', '未': '未確認', '外': '対象外'}
order = ['合', '直', '残', '未', '外']
out = []
out.append('# 仕様の監査: concepts.md・commands.md・keys.md（役 X）')
out.append('')
out.append('仕様の版は external/nem.mac の 0bd73ac。各節の「必須」を、実装を動かして突き合わせた結果。')
out.append('')
out.append('- **合格**: 窓なしの打鍵・呼び出し（または純粋な関数の直接の呼び出し）で確かめて仕様どおりだった')
out.append('- **直した**: 違いがあり、直して同じ道で確かめた')
out.append('- **残り**: 違いが残る')
out.append('- **未確認**: 動かして確かめていない（コードを読んだだけの物を含む。合格に数えない）')
out.append('- **対象外**: Windows に無い物（固有）')
out.append('')
out.append('数える単位は下の一覧の 1 行（仕様の「必須」の箇条。見出しだけが必須の節は中の規則ごと。いくつかの箇条をまとめた行がある）。')
out.append('')
out.append('## 確かめ方（もう一度走らせる口。すべて窓なし・隔離した一時フォルダ・子プロセスの偽物）')
out.append('')
out.append('| 台本 | 走らせ方 | 中身 |')
out.append('|---|---|---|')
out.append('| `ck/*.nemt`（c・m・k の名前） | `powershell -File docs\\spec-audit\\ck\\run.ps1` | 中核の呼び出しと打鍵（共通の台本の実行器） |')
out.append('| `drive:名前` | `powershell -File docs\\spec-audit\\ck\\drive.ps1` | 画面の文字・ビープ・フレーム。外のコマンドと端末は偽物 |')
out.append('| `keys-os` | `powershell -File docs\\spec-audit\\ck\\keys-os.ps1` | OS の打鍵 → キー名・IME へ回すかの判断・端末のバイト列（打鍵は合成しない） |')
out.append('| `persist` | `powershell -File docs\\spec-audit\\ck\\persist.ps1` | 起動し直し（macros.json・history.json） |')
out.append('| `mcp-tools` | `powershell -File docs\\spec-audit\\ck\\mcp-tools.ps1` | nem-mcp のツールの一覧 |')
out.append('| `ai-fake` | `powershell -File docs\\spec-audit\\ck\\ai-fake.ps1` | 手元の偽の Ollama（127.0.0.1）で llm・M-x ai の道 |')
out.append('| 台本 NN・spec-diff | `powershell -File scripts\\conformance.ps1` | 共通仕様の 22 本と登録簿の突き合わせ |')
out.append('')
out.append('この一覧は `ck/rows.txt` が元。直すのは rows.txt で、`python -I -X utf8 docs/spec-audit/ck/mkdoc.py docs/spec-audit/ck/rows.txt docs/spec-audit/concepts-commands-keys.md` で作り直す。')
out.append('')
out.append('この監査で足した確かめの道具: `--conformance` の偽のクリップボードの段、`--drive` の焦点・閉じるボタン・窓を指すマウス・ビープの回数・英字の問いの表示・偽の端末。')
out.append('')
chapters = OrderedDict()
for c, s, i, st, ev in rows:
    chapters.setdefault(c, OrderedDict()).setdefault(s, []).append((i, st, ev))
out.append('## 節ごとの件数')
out.append('')
total = {k: 0 for k in order}
for c, secs in chapters.items():
    out.append('### %s.md' % c)
    out.append('')
    out.append('| 節 | 合格 | 直した | 残り | 未確認 | 対象外 |')
    out.append('|---|---|---|---|---|---|')
    sub = {k: 0 for k in order}
    for s, items in secs.items():
        n = {k: sum(1 for x in items if x[1] == k) for k in order}
        for k in order:
            sub[k] += n[k]
            total[k] += n[k]
        out.append('| %s | %s |' % (s, ' | '.join(str(n[k]) for k in order)))
    out.append('| **計** | %s |' % ' | '.join('**%d**' % sub[k] for k in order))
    out.append('')
out.append('**3 章の計: ' + '・'.join('%s %d' % (name[k], total[k]) for k in order) + '（%d 行）**' % len(rows))
out.append('')
out.append('## 残りと未確認の一覧')
out.append('')
for c, s, i, st, ev in rows:
    if st in '残未':
        out.append('- %s §%s [%s] %s — %s' % (c, s, name[st], i, ev))
out.append('')
out.append('## 一覧')
for c, secs in chapters.items():
    out.append('')
    out.append('### %s.md' % c)
    out.append('')
    out.append('| 節 | 必須の中身 | 結果 | 根拠（直した行は、あった違い） |')
    out.append('|---|---|---|---|')
    for s, items in secs.items():
        for i, st, ev in items:
            out.append('| %s | %s | %s | %s |' % (s, i.replace('|', '\\|'), name[st], ev.replace('|', '\\|')))
out.append('')
open(sys.argv[2], 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
print({name[k]: total[k] for k in order}, len(rows))
