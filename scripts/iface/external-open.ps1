# 抽出器: external-open（外から開く口と、外部ツールの状態の画面）。仕様の側 = docs\spec\files-state.md §4（開く要求・nem コマンド・nemac:// ・file://）と
# docs\spec\external-tools.md（行の種類・状態・画面の書式・失敗の表示）の表・コードブロック・規則の文。実機 = 隔離した nem を普通の起動のしかた（引数に +行・nemac://・file://・ディレクトリ）で起こして観測、
# 外部ツールの行・状態・文言はソースの静的抽出と、画面（customize-external-tools）の観測。
#   ID の形: open.*・nem.arg.*・url.*・et.*（et = external-tools）
# 仕様の行を拾えなかったら _unextracted:external-open（エラー）。実機の結果は build\iface-diff\live-external-open.json に残す（-Static は新しければそれを使う）。
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$FAM = "external-open"
$out = New-Object System.Collections.ArrayList
function Add-Rec([string]$Id, [hashtable]$Attrs = @{}) { [void]$out.Add((New-IfaceRec -Family $FAM -Id $Id -Attrs $Attrs)) }
function Add-Unx([string]$What) { [void]$out.Add((New-IfaceRec -Family "_unextracted:$FAM" -Id $What -Attrs @{})) }
function B($v) { if ($v) { "true" } else { "false" } }
function Spans([string]$s) { @([regex]::Matches(($s -replace '\\`', "¤"), '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value }) }
# §3 の表: 行ごとの（標準の文言・足す案内）のセル。セルの中の \| は区切りでない
function Get-FailRows([string[]]$ls) {
    $si = 0; for ($k = 0; $k -lt $ls.Count; $k++) { if ($ls[$k] -match '^## 3\. 依存が足りないときの失敗の表示') { $si = $k; break } }
    $k = $si; while ($k -lt $ls.Count -and $ls[$k] -notmatch '^\|') { $k++ }; $k += 2
    $rows = @()
    while ($k -lt $ls.Count -and $ls[$k] -match '^\|') {
        $cells = @(($ls[$k] -replace '\\\|', "¦").Trim().Trim('|') -split '\|' | ForEach-Object { $_.Trim() })
        $k++
        if ($cells.Count -ge 3 -and $cells[0] -notmatch 'この環境に無い提供元') { $rows += , $cells }
    }
    , $rows
}
# 文言の断片（N・<…>・… ・句読点・括弧で割った 4 字以上の語）が実装のソースに全部あること。案内の文言は推奨なので、語の有無で見る
function Get-Frags([string]$span) { @(($span -split 'N|¤|<[^>]+>|…|[。、（）()]' | ForEach-Object { $_.Trim() } | Where-Object { $_.Length -ge 4 })) }
$StateWords = @("[未確認]", "[確認中]", "[使える]", "[一部使えない]", "[使えない]")

# ======================================================================= 仕様の側
if ($Party -eq "spec") {
    $fs = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")) -split "\r?\n"
    $et = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\external-tools.md")) -split "\r?\n"
    function Find-Line([string[]]$ls, [string]$pat, [int]$from = 0) { for ($i = $from; $i -lt $ls.Count; $i++) { if ($ls[$i] -match $pat) { return $i } }; -1 }
    function Get-Fence([string[]]$ls, [int]$from) {
        $i = $from; while ($i -lt $ls.Count -and $ls[$i] -notmatch '^```') { $i++ }
        $i++; $buf = @(); while ($i -lt $ls.Count -and $ls[$i] -notmatch '^```') { $buf += $ls[$i]; $i++ }
        , $buf
    }
    function Get-Table([string[]]$ls, [int]$from) {
        $i = $from; while ($i -lt $ls.Count -and $ls[$i] -notmatch '^\|') { $i++ }
        $rows = @(); $n = 0
        while ($i -lt $ls.Count -and $ls[$i] -match '^\|') { $n++; if ($n -gt 2) { $rows += , @($ls[$i].Trim().Trim('|') -split '\|' | ForEach-Object { $_.Trim() }) }; $i++ }
        , $rows
    }
    # ---- files-state §4.1 開く要求の形
    $i = Find-Line $fs '^### 4\.1'
    if ($i -lt 0) { Add-Unx "files-state §4.1 の節" } else {
        $blk = (Get-Fence $fs $i) -join " "
        $fields = @([regex]::Matches($blk, '(\w+):') | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
        if ($fields.Count -ne 3) { Add-Unx "files-state §4.1 OpenRequest の鍵（path・line・column の 3 つのはずが $($fields.Count)）" }
        Add-Rec "open.request" @{ fields = ($fields -join ",") }
        $t = ($fs[$i..([Math]::Min($i + 22, $fs.Count - 1))]) -join "`n"
        if ($t -match '`path` がディレクトリなら Dired で開く') { Add-Rec "open.dir" @{ as = "dired" } } else { Add-Unx "files-state §4.1 ディレクトリは Dired" }
        if ($t -match '行は 1 始まり。`0` 以下は 1 行目、行数を超えれば最終行に丸める') { Add-Rec "open.line" @{ base = "1"; low = "first"; high = "last" } } else { Add-Unx "files-state §4.1 行（1 始まり・0 以下は 1 行目・超えたら最終行）" }
        if ($t -match '桁は `column`（1 始まり、文字の数。省略で 1）で、行末を超えれば行末') { Add-Rec "open.column" @{ base = "1"; default = "1"; high = "line-end" } } else { Add-Unx "files-state §4.1 桁（1 始まり・省略で 1・行末に丸める）" }
        if ($t -match '誤り（読めない文字コードなど）はエコー領域に出して、残りの要求を続ける') { Add-Rec "open.error" @{ reportedIn = "echo"; continues = "true" } } else { Add-Unx "files-state §4.1 誤りはエコーに出して続ける" }
    }
    # ---- §4.2 nem コマンド
    $i = Find-Line $fs '^### 4\.2'
    if ($i -lt 0) { Add-Unx "files-state §4.2 の節" } else {
        $t = ($fs[$i..([Math]::Min($i + 25, $fs.Count - 1))]) -join "`n"
        if ($t -match '`\+N`（N は 10 進の整数）・`\+N:M`（M は桁）は\*\*直後の 1 つのファイル\*\*の行・桁。次のファイルには引き継がない') { Add-Rec "nem.arg.plus-line" @{ scope = "next-file-only" } } else { Add-Unx "files-state §4.2 +N は直後の 1 つのファイルだけ" }
        if ($t -match '相対パスはコマンドを打ったディレクトリから絶対パスにする') { Add-Rec "nem.arg.relative" @{ base = "cwd" } } else { Add-Unx "files-state §4.2 相対パスはコマンドを打ったディレクトリから" }
        if ($t -match '存在しないファイルでもよい（新しいバッファになる）') { Add-Rec "nem.arg.missing-file" @{ as = "new-buffer"; created = "false" } } else { Add-Unx "files-state §4.2 存在しないファイルは新しいバッファ" }
        if ($t -match '`\*scratch\*` のカレントディレクトリはコマンドを打ったディレクトリ') { Add-Rec "nem.scratch-cwd" @{ dir = "invocation" } } else { Add-Unx "files-state §4.2 *scratch* のカレントディレクトリ" }
    }
    # ---- §4.3 URL スキーム
    $i = Find-Line $fs '^### 4\.3'
    if ($i -lt 0) { Add-Unx "files-state §4.3 の節" } else {
        $rows = Get-Table $fs $i
        $by = @{}; foreach ($r in $rows) { if ($r.Count -ge 2) { $k = (Spans $r[0] | Select-Object -First 1); if (-not $k) { $k = $r[0] }; $by[$k] = $r[1] } }
        $sc = $by["スキーム"]; $ho = $by["ホスト"]; $pa = $by["path"]; $li = $by["line"]; $co = $by["column"]
        if ($sc -match '^`nemac`（大小を区別しない）') { Add-Rec "url.scheme" @{ value = "nemac"; caseInsensitive = "true" } } else { Add-Unx "files-state §4.3 表: スキーム" }
        if ($ho -match '^`open` だけ（大小を区別しない）。\*\*ほかのホストは捨てる\*\*') { Add-Rec "url.host" @{ value = "open"; caseInsensitive = "true"; others = "dropped" } } else { Add-Unx "files-state §4.3 表: ホスト" }
        if ($pa -match '^必須。.*絶対パス.*でなければ捨てる') { Add-Rec "url.param/path" @{ required = "true"; nonAbsolute = "dropped" } } else { Add-Unx "files-state §4.3 表: path" }
        if ($li -match '^任意。10 進の整数。読めなければ無いものとして扱う') { Add-Rec "url.param/line" @{ required = "false"; unreadable = "ignored" } } else { Add-Unx "files-state §4.3 表: line" }
        if ($co -match '^任意。同上') { Add-Rec "url.param/column" @{ required = "false"; unreadable = "ignored" } } else { Add-Unx "files-state §4.3 表: column" }
        $t = ($fs[$i..([Math]::Min($i + 22, $fs.Count - 1))]) -join "`n"
        if ($t -match '\*\*URL で受けるのは「開く」だけ\*\*。ほかのコマンドは走らせない') { Add-Rec "url.only-open" @{ value = "true" } } else { Add-Unx "files-state §4.3 URL で受けるのは開くだけ" }
        if ($t -match '`file://` の URL（OS のファイル管理・ドロップなど）も同じ口で受け') { Add-Rec "url.file-scheme" @{ accepted = "true" } } else { Add-Unx "files-state §4.3 file:// も受ける" }
    }
    # ---- external-tools.md §1 行の種類（9 行の id と順）
    $i = Find-Line $et '^## 1\. 行の種類'
    if ($i -lt 0) { Add-Unx "external-tools §1 の節" } else {
        $rows = Get-Table $et $i
        $n = 0
        foreach ($r in $rows) { $id = (Spans $r[0] | Select-Object -First 1); if ($id) { $n++; Add-Rec "et.row/$id" @{ order = "$n" } } }
        $want = if ($et[($i + 1)..($i + 3)] -join "" -match '次の (\d+) 種の行') { [int]$Matches[1] } else { -1 }
        if ($n -ne $want -or $n -eq 0) { Add-Unx "external-tools §1 行の種類の数（文 $want・表 $n）" }
    }
    # ---- §2 画面（バッファ名・状態の語・書式）
    $t = $et -join "`n"
    if ($t -match 'バッファ `(\*Customize External Tools\*)`（`customize-mode`）') { Add-Rec "et.buffer" @{ name = $Matches[1]; mode = "customize-mode" } } else { Add-Unx "external-tools §2.1 バッファ名とモード" }
    $j = Find-Line $et '^- 状態は'
    if ($j -lt 0) { Add-Unx "external-tools §2.3 状態の語" } else { foreach ($w in (Spans $et[$j])) { Add-Rec "et.state/$w" @{ present = "true" } } }
    $j = Find-Line $et '^### 2\.3 書式'
    if ($j -lt 0) { Add-Unx "external-tools §2.3 書式の節" } else {
        $blk = Get-Fence $et $j
        if ($blk.Count -lt 4) { Add-Unx "external-tools §2.3 書式のコードブロック" } else {
            Add-Rec "et.format.header" @{ text = $blk[0].Trim() }
            Add-Rec "et.format.place" @{ prefix = ($blk[1] -replace '<.*$', '') }
            Add-Rec "et.format.row" @{ pattern = "■ <行の題>  [<状態>]" }
        }
    }
    $j = Find-Line $et '3 行目\*\*（見出し・保存先の次）に「([^」]+)」'
    if ($j -lt 0) { Add-Unx "external-tools §2.1 *Customize* の 3 行目の文" } else { $null = $et[$j] -match '3 行目\*\*（見出し・保存先の次）に「([^」]+)」'; Add-Rec "et.customize-line" @{ text = ($Matches[1] -replace '`', '') } }
    foreach ($k in @(@("RET", '誤り「`設定の行で使います`」'), @("r", '誤り「`設定の行で RET を押すと項目の画面が開きます（既定に戻すのはそこで r）`」'))) {
        $row = @($et | Where-Object { $_ -match ('^\| `' + $k[0] + '` \|') })
        $m = if ($row.Count) { [regex]::Match($row[0], '誤り「`([^`]+)`」') } else { $null }
        if ($m -and $m.Success) { Add-Rec ("et.key.error/" + $k[0]) @{ text = $m.Groups[1].Value } } else { Add-Unx ("external-tools §2.2 キー " + $k[0] + " の誤りの文") }
    }
    # ---- §3 失敗の表示（標準の文言と足す案内の文言。実装のソースに在ること）。行ごとに id は row<n>
    $rows = Get-FailRows $et
    if ($rows.Count -eq 0) { Add-Unx "external-tools §3 の表" }
    $n = 0
    foreach ($r in $rows) {
        $n++
        foreach ($pair in @(@("standard", $r[1]), @("note", $r[2]))) {
            $spans = @(Spans $pair[1])
            if ($spans.Count -eq 0) { if ($pair[0] -eq "standard") { Add-Rec "et.fail/row$n.standard" @{ inSource = "prose" } }; continue }
            Add-Rec "et.fail/row$n.$($pair[0])" @{ inSource = "true" }
        }
    }
    return $out.ToArray()
}

# ======================================================================= nem.win の実機
. (Join-Path $PSScriptRoot "_live.ps1")
$cached = Get-IfaceLiveCache $Ctx "external-open" $PSCommandPath
if ($cached) {
    foreach ($r in $cached.recs) { $a = @{}; foreach ($k in $r.attrs.Keys) { $a[$k] = $r.attrs[$k] }; [void]$out.Add((New-IfaceRec -Family $r.family -Id $r.id -Attrs $a)) }
    return $out.ToArray()
}
if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "nem.exe が無い（$($Ctx.Exe)）" }
$src = Join-Path $Ctx.Root "src"
$all = @{}; foreach ($f in @(Get-ChildItem -LiteralPath $src -Recurse -Include *.cpp, *.h, *.js)) { $all[$f.FullName] = Read-Utf8 $f.FullName }
function In-Source([string]$lit) { foreach ($k in $all.Keys) { if ($all[$k].Contains($lit)) { return $true } }; $false }

# ---- 起動の引数・URL（普通の起動のしかたで、隔離した nem に渡す）
$text30 = (1..30 | ForEach-Object { "line $_ abcdef" }) -join "`n"
$wf = @{}
foreach ($n in "a.txt", "b.txt", "c.txt", "u1.txt", "u2.txt", "u3.txt", "u4.txt", "bad.txt", "e.txt", "f.txt", "sub dir\d.txt") { $wf[$n] = $text30 + "`n" }
$work = $null
$init = 'nem.call("set-option", {name: "remote-allow-write", value: true});'
# 引数は作業ディレクトリ（Start-IfaceNem の Work）からの相対／絶対。URL の path は絶対パスが要るので、起動の後でなく先に Work の場所を決める
$tmpRoot = [System.IO.Path]::GetTempPath()
# Work は Start-IfaceNem が作るので、引数に入れる絶対パスはその名前の規則（tmp\nemi<PID><Tag>\w）で先に組む
$workAbs = Join-Path $tmpRoot ("nemi" + $PID + "eo\w")
function Enc([string]$p) { [uri]::EscapeDataString($p) }
$uArgs = @(
    "+3", "a.txt", "+2", "b.txt", "c.txt", "new-file.txt", "sub dir",
    ("nemac://open?path=" + (Enc (Join-Path $workAbs "u1.txt")) + "&line=4&column=3"),
    ("NEMAC://OPEN?path=" + (Enc (Join-Path $workAbs "u2.txt")) + "&line=-5&column=999"),
    ("nemac://run?command=kill-buffer&path=" + (Enc (Join-Path $workAbs "e.txt"))),
    "nemac://open?path=relative.txt",
    "nemac://open?line=3",
    ("nemac://open?path=" + (Enc (Join-Path $workAbs "bad.txt")) + "&line=x&column=y"),
    ([uri](Join-Path $workAbs "f.txt")).AbsoluteUri,
    ("nemac://open?path=" + (Enc (Join-Path $workAbs "u3.txt")) + "&line=999")
)
$H = Start-IfaceNem $Ctx "eo" $init 120000 $uArgs @{} $wf
try {
    $sock = $H.Sb.Sock
    $deadline = (Get-Date).AddSeconds(40)
    $names = @()
    do { Start-Sleep -Milliseconds 500; $bl = Invoke-IfaceCall $sock @{ id = 1; command = "buffer-list" }; $names = @($bl.result | ForEach-Object { $_.name }) } while (($names -notcontains "u3.txt") -and (Get-Date) -lt $deadline)
    Start-Sleep -Milliseconds 500
    $bl = Invoke-IfaceCall $sock @{ id = 1; command = "buffer-list" }
    $bufs = @{}; foreach ($b in $bl.result) { $bufs[[string]$b.name] = $b }
    function Where-In([string]$name) {
        $null = Invoke-IfaceCall $sock @{ id = 1; command = "switch-to-buffer"; args = @{ name = $name } }
        (Invoke-IfaceCall $sock @{ id = 1; command = "buffer-info" }).result
    }
    $or = Read-Utf8 (Join-Path $src "features\os\OpenRequest.h")
    $om = [regex]::Match($or, '(?s)struct OpenRequest \{(.*?)\};')
    $ofields = @("path", "line", "column") | Where-Object { $om.Groups[1].Value -match ("\b" + $_ + ";") }
    Add-Rec "open.request" @{ fields = (($ofields | Sort-Object) -join ",") }
    $lastLine = 31   # 30 行 ＋ 終わりの改行 → 空の最終行（nem の行は 31）
    $a = Where-In "a.txt"; $b = Where-In "b.txt"; $c = Where-In "c.txt"
    Add-Rec "nem.arg.plus-line" @{ scope = $(if ($a.line -eq 3 -and $b.line -eq 2 -and $c.line -eq 1) { "next-file-only" } else { "line:a=$($a.line),b=$($b.line),c=$($c.line)" }) }
    $fileOf = [string]$bufs["a.txt"].file
    Add-Rec "nem.arg.relative" @{ base = $(if ($fileOf -ieq (Join-Path $workAbs "a.txt")) { "cwd" } else { "other:$fileOf" }) }
    $nf = $bufs["new-file.txt"]
    Add-Rec "nem.arg.missing-file" @{ as = $(if ($nf) { "new-buffer" } else { "none" }); created = (B (Test-Path -LiteralPath (Join-Path $workAbs "new-file.txt"))) }
    $null = Invoke-IfaceCall $sock @{ id = 1; command = "switch-to-buffer"; args = @{ name = "*scratch*" } }
    $pwd_ = [string](Invoke-IfaceCall $sock @{ id = 1; command = "pwd" }).result
    Add-Rec "nem.scratch-cwd" @{ dir = $(if ($pwd_.TrimEnd("\") -ieq $workAbs) { "invocation" } else { "other:$pwd_" }) }
    $d = $bufs["sub dir/"]; $null = Invoke-IfaceCall $sock @{ id = 1; command = "switch-to-buffer"; args = @{ name = "sub dir/" } }
    $mi = (Invoke-IfaceCall $sock @{ id = 1; command = "mode-info" }).result
    Add-Rec "open.dir" @{ as = $(if ($mi.major -eq "dired-mode") { "dired" } else { [string]$mi.major }) }
    # URL: nemac://open?…&line=4&column=3 → 4 行 3 桁（桁は 1 始まり）
    $u1 = Where-In "u1.txt"
    $u2 = Where-In "u2.txt"
    $u3 = Where-In "u3.txt"
    $bad = Where-In "bad.txt"
    $len1 = ("line 1 abcdef").Length
    Add-Rec "open.line" @{ base = $(if ($u1.line -eq 4) { "1" } else { "line:$($u1.line)" }); low = $(if ($u2.line -eq 1) { "first" } else { "line:$($u2.line)" }); high = $(if ($u3.line -eq $lastLine) { "last" } else { "line:$($u3.line)" }) }
    # 桁: 3 を与えて桁 3（1 始まりなら point は 行頭から 2 文字目の後 → buffer-info の column は 0 始まりの桁なら 2）。比べやすいよう point で見る
    $pos43 = 3 * ("line 1 abcdef".Length + 1) + 3 - 1   # 4 行目の 3 桁（1 始まり）の位置（0 始まりの文字の位置）
    Add-Rec "open.column" @{ base = $(if ($u1.point -eq $pos43) { "1" } else { "point:$($u1.point)/$pos43" }); default = $(if ($bad.point -eq 0) { "1" } else { "point:$($bad.point)" }); high = $(if ($u2.column -eq $len1 -or $u2.point -eq $len1) { "line-end" } else { "point:$($u2.point)" }) }
    $ocpp = Read-Utf8 (Join-Path $src "features\os\OpenRequest.cpp")
    $okErr = [regex]::IsMatch($ocpp, '(?s)for \(const.*?try \{.*?\} catch \(const NemError& e\) \{.*?ed\.message\(e\.message\)')
    Add-Rec "open.error" @{ reportedIn = $(if ($okErr) { "echo" } else { "other" }); continues = (B $okErr) }
    $scheme = ($bufs.ContainsKey("u1.txt"))
    Add-Rec "url.scheme" @{ value = $(if ($scheme) { "nemac" } else { "<無>" }); caseInsensitive = (B $bufs.ContainsKey("u2.txt")) }
    $others = (-not $bufs.ContainsKey("e.txt")) -and (-not $bufs.ContainsKey("relative.txt"))
    Add-Rec "url.host" @{ value = $(if ($scheme -and $others) { "open" } else { "other-hosts-opened" }); caseInsensitive = (B $bufs.ContainsKey("u2.txt")); others = $(if ($bufs.ContainsKey("e.txt")) { "opened" } else { "dropped" }) }
    $noPath = ($names.Count -eq 0) -or (@($bl.result).Count -le 13)
    Add-Rec "url.param/path" @{ required = "true"; nonAbsolute = $(if ($bufs.ContainsKey("relative.txt")) { "opened" } else { "dropped" }) }
    Add-Rec "url.param/line" @{ required = $(if ($bufs.ContainsKey("u1.txt")) { "false" } else { "true" }); unreadable = $(if ($bad.line -eq 1) { "ignored" } else { "line:$($bad.line)" }) }
    Add-Rec "url.param/column" @{ required = $(if ($bufs.ContainsKey("u3.txt")) { "false" } else { "true" }); unreadable = $(if ($bad.point -eq 0) { "ignored" } else { "point:$($bad.point)" }) }
    $scratchLive = [bool]$bufs["*scratch*"]; $killed = -not $scratchLive -or -not $bufs.ContainsKey("a.txt")
    Add-Rec "url.only-open" @{ value = (B (-not $bufs.ContainsKey("e.txt") -and $scratchLive)) }
    Add-Rec "url.file-scheme" @{ accepted = (B $bufs.ContainsKey("f.txt")) }
    # path を持たない nemac://open?line=3 が何も開かない（開かれたバッファは既知の 13 個だけ）
    $expect = @("*scratch*", "a.txt", "b.txt", "c.txt", "new-file.txt", "sub dir/", "u1.txt", "u2.txt", "u3.txt", "bad.txt", "f.txt", "*Messages*")
    $stray = @($names | Where-Object { $expect -notcontains $_ })
    if ($stray.Count) { Add-Rec "url.stray-buffers" @{ names = ($stray -join ",") } }
    # 画面: customize-external-tools（書き換えの許可は init.js）。非同期の行（版・接続）が出揃うまで少し待つ
    $null = Invoke-IfaceCall $sock @{ id = 1; command = "customize-external-tools" }
    Start-Sleep -Seconds 6
    $bufName = [string]((Invoke-IfaceCall $sock @{ id = 1; command = "buffer-list" }).result | Where-Object { $_.name -like "*Customize External Tools*" } | Select-Object -First 1).name
    Add-Rec "et.buffer" @{ name = $bufName; mode = [string](Invoke-IfaceCall $sock @{ id = 1; command = "mode-info" }).result.major }
    $screen = [string](Invoke-IfaceCall $sock @{ id = 1; command = "buffer-string" }).result
    $ls = $screen -split "\r?\n"
    Add-Rec "et.format.header" @{ text = $ls[0].Trim() }
    Add-Rec "et.format.place" @{ prefix = $(if ($ls[1] -match '^(調べた場所: )') { $Matches[1] } else { "<無>" }) }
    $rowLines = @($ls | Where-Object { $_ -match '^■ ' })
    $okRows = @($rowLines | Where-Object { $_ -match '^■ .+  \[(未確認|確認中|使える|一部使えない|使えない)\]$' })
    Add-Rec "et.format.row" @{ pattern = $(if ($rowLines.Count -gt 0 -and $okRows.Count -eq $rowLines.Count) { "■ <行の題>  [<状態>]" } else { "bad-rows:" + ($rowLines.Count - $okRows.Count) }) }
} finally { Stop-IfaceNem $H }

# ---- 静的: 行の id と順・状態の語・文言
$probes = Read-Utf8 (Join-Path $src "features\externaltools\Probes.cpp")
$idx = $probes.IndexOf("std::vector<ToolEntry> toolEntries")
$ids = @([regex]::Matches($probes.Substring($idx), '(?m)^\s*\{L"([a-z0-9-]+)", L"') | ForEach-Object { $_.Groups[1].Value })
$n = 0; foreach ($id in $ids) { $n++; Add-Rec "et.row/$id" @{ order = "$n" } }
$screenSrc = Read-Utf8 (Join-Path $src "features\externaltools\Screen.cpp")
foreach ($w in $StateWords) { if ($screenSrc.Contains('L"' + $w + '"')) { Add-Rec "et.state/$w" @{ present = "true" } } }
$custom = Read-Utf8 (Join-Path $src "features\customize\Customize.cpp")
$cl = if ($custom -match 'L"(外部ツールの状態（grep・compile・端末・AI など）: この行で RET か M-x customize-external-tools)"') { $Matches[1] } else { "<無>" }
Add-Rec "et.customize-line" @{ text = $cl }
foreach ($k in @(@("RET", "設定の行で使います"), @("r", "設定の行で RET を押すと項目の画面が開きます（既定に戻すのはそこで r）"))) { Add-Rec ("et.key.error/" + $k[0]) @{ text = $(if ($screenSrc.Contains('L"' + $k[1] + '"')) { $k[1] } else { "<無>" }) } }
# §3: 標準の文言・足す案内の文言。仕様の表の行を仕様の側と同じ読み方で読み、`…` の断片（N・<…>・句読点で割った 4 字以上の語）がソースにあるか（案内は推奨なので語の有無で見る）
$rows = Get-FailRows ((Read-Utf8 (Join-Path $Ctx.Root "docs\spec\external-tools.md")) -split "\r?\n")
$n = 0
foreach ($r in $rows) {
    $n++
    foreach ($pair in @(@("standard", $r[1]), @("note", $r[2]))) {
        $spans = @(Spans $pair[1])
        if ($spans.Count -eq 0) { if ($pair[0] -eq "standard") { Add-Rec "et.fail/row$n.standard" @{ inSource = "prose" } }; continue }
        $found = $true
        foreach ($s in $spans) { foreach ($frag in (Get-Frags $s)) { if (-not (In-Source $frag)) { $found = $false } } }
        Add-Rec "et.fail/row$n.$($pair[0])" @{ inSource = (B $found) }
    }
}
Save-IfaceLiveCache $Ctx "external-open" @{ recs = @($out | ForEach-Object { @{ family = $_.family; id = $_.id; attrs = $_.attrs } }) }
$out.ToArray()
