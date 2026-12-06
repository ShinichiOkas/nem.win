# 抽出器: cli（起動の引数・環境変数・インストーラの引数）。仕様の側 = docs\spec（files-state.md §1.1・§1.3・§5.1、remote-mcp.md、terminal.md の文・表・コードブロック）、
# 実機 = ソースの静的抽出（main.cpp の引数の比べ・ソース全体の NEM_* 環境変数・install.ps1 の param）＋ 隔離した nem を起こして観測（-q・NEM_HOME・NEM_SNAPSHOT）。
#   ID の形: flag/<引数>・env/<名前>・install.param/<引数>・install.dir.order ほか
#   `+行`・nemac:// ・nem [ファイル] は external-open の種類（files-state §4）。ここは「起動の引数と環境の面」。
# 仕様の行を拾えなかったら _unextracted:cli（エラー）。実機の結果は build\iface-diff\live-cli.json に残す（-Static は新しければそれを使う）。
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$FAM = "cli"
$out = New-Object System.Collections.ArrayList
function Add-Rec([string]$Id, [hashtable]$Attrs = @{}) { [void]$out.Add((New-IfaceRec -Family $FAM -Id $Id -Attrs $Attrs)) }
function Add-Unx([string]$What) { [void]$out.Add((New-IfaceRec -Family "_unextracted:$FAM" -Id $What -Attrs @{})) }
function Normalize-Item([string]$s) { ($s -replace '^\s*\d+\s*の\s*', '' -replace '`', '').Trim() -replace '\s+', '-' }

# ======================================================================= 仕様の側
if ($Party -eq "spec") {
    $fs = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\files-state.md")) -split "\r?\n"
    $fsText = $fs -join "`n"
    function Find-Line([string[]]$ls, [string]$pat) { for ($i = 0; $i -lt $ls.Count; $i++) { if ($ls[$i] -match $pat) { return $i } }; -1 }

    # --- §1.3 -q・--no-init-file
    $i = Find-Line $fs '^- \*\*`-q`'
    if ($i -lt 0) { Add-Unx "files-state §1.3 -q・--no-init-file の箇条書き" } else {
        $l = $fs[$i]
        $flags = @([regex]::Matches(($l -replace '^- \*\*([^*]+)\*\*.*$', '$1'), '`([^`]+)`') | ForEach-Object { $_.Groups[1].Value })
        $skips = $null
        if ($l -match '：?\s*(\d+ の .+?) を読まない') { $skips = @(($Matches[1] -split '・') | ForEach-Object { Normalize-Item $_ }) | Sort-Object }
        elseif ($l -match '(\d+ の `?[^。]+?)\s*を読まない') { $skips = @(($Matches[1] -split '・') | ForEach-Object { Normalize-Item $_ }) | Sort-Object }
        if ($flags.Count -eq 0 -or -not $skips) { Add-Unx "files-state §1.3 の -q の引数名・読まないもの" }
        else { foreach ($f in $flags) { Add-Rec "flag/$f" @{ skips = ($skips -join ","); handoff = "false" } } }
        if ($l -match '誤り `(-q で起動しているので custom\.json に保存しません)`') { Add-Rec "flag/-q.save-error" @{ text = $Matches[1] } } else { Add-Unx "files-state §1.3 -q のとき保存を拒む誤りの文" }
        if ($l -notmatch '起動中の nem に渡さず新しい nem を起こして') { Add-Unx "files-state §1.3 -q は起動中の nem に渡さない" }
    }
    # --- §1.1 環境変数（NEM_HOME・NEM_SNAPSHOT）
    if ($fsText -match '環境変数 \*\*`NEM_HOME`\*\* を与えると') {
        $inside = ($fsText -match '外の口（`nem\.sock`）も `NEM_HOME` の中')
        Add-Rec "env/NEM_HOME" @{ role = "state-root"; socketInside = $(if ($inside) { "true" } else { "false" }) }
        if (-not $inside) { Add-Unx "files-state §1.1 NEM_HOME の中に外の口（nem.sock）がある" }
    } else { Add-Unx "files-state §1.1 環境変数 NEM_HOME" }
    if ($fsText -match '環境変数 `NEM_SNAPSHOT` を与えた撮影の起動）では状態の置き場を\*\*読みも書きもしない\*\*') { Add-Rec "env/NEM_SNAPSHOT" @{ role = "verification"; stateIO = "none" } } else { Add-Unx "files-state §1.1 NEM_SNAPSHOT は状態の置き場を読み書きしない" }
    $term = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\terminal.md")
    if ($term -match '消すもの: `NEM_SNAPSHOT`・`NEM_SCRIPT`（nem 自身の検査用の変数を子に漏らさない）') { Add-Rec "env/NEM_SCRIPT" @{ role = "verification" } } else { Add-Unx "terminal.md §2.5 NEM_SCRIPT（検査用の変数）" }
    $rm = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\remote-mcp.md")
    if ($rm -match '\| 場所の上書き \| 環境変数 `NEM_SOCKET`（nem 本体・nem-mcp の両方が読む）') { Add-Rec "env/NEM_SOCKET" @{ role = "socket-path" } } else { Add-Unx "remote-mcp §2.1 環境変数 NEM_SOCKET" }
    # --- §5.1 インストーラ
    $i = Find-Line $fs '^install \[-InstallDir'
    if ($i -lt 0) { Add-Unx "files-state §5.1 install の引数の書式" } else {
        foreach ($m in [regex]::Matches($fs[$i], '\[(-[A-Za-z]+)')) { Add-Rec ("install.param/" + $m.Groups[1].Value) @{ present = "true" } }
    }
    $j = Find-Line $fs '^\| `nem`（起動用のコマンド'
    if ($j -lt 0) { Add-Unx "files-state §5.1 置き先の決め方の表" } else {
        $cell = ($fs[$j] -split "\|")[2]
        if ($cell -match '`-InstallDir` ＞ 環境変数 `AGENT_INSTALL_DIR` ＞ 既定') { Add-Rec "install.dir.order" @{ order = "-InstallDir>AGENT_INSTALL_DIR>default" }; Add-Rec "env/AGENT_INSTALL_DIR" @{ role = "install-dir" } }
        else { Add-Unx "files-state §5.1 置き先の決め方（-InstallDir ＞ AGENT_INSTALL_DIR ＞ 既定）" }
    }
    # --- cli.md（起動の引数の章）: §2 オプションの表・§4 --help・§5 --version・§6.2 誤りの文・§8 付属の実行ファイルの --help
    $cm = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\cli.md")) -split "\r?\n"
    function Get-Section([string[]]$ls, [string]$headPat) {
        $s = -1; for ($k = 0; $k -lt $ls.Count; $k++) { if ($ls[$k] -match $headPat) { $s = $k; break } }
        if ($s -lt 0) { return $null }
        $e = $ls.Count; for ($k = $s + 1; $k -lt $ls.Count; $k++) { if ($ls[$k] -match '^## ') { $e = $k; break } }
        return @($ls[$s..($e - 1)])
    }
    function Get-Fenced([string[]]$sec) {
        $bl = New-Object System.Collections.ArrayList; $cur = $null
        foreach ($l in $sec) {
            if ($l -match '^```') { if ($null -eq $cur) { $cur = New-Object System.Collections.ArrayList } else { [void]$bl.Add(($cur -join "`n") + "`n"); $cur = $null } }
            elseif ($null -ne $cur) { [void]$cur.Add($l) }
        }
        return $bl.ToArray()
    }
    function Get-Sha8([string]$s) { $sha = [System.Security.Cryptography.SHA1]::Create(); -join ($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($s))[0..3] | ForEach-Object { $_.ToString("x2") }) }
    # §2 の表
    $s2 = Get-Section $cm '^## 2\. '
    $nOpt = 0
    if ($s2) {
        foreach ($l in $s2) {
            if ($l -notmatch '^\|') { continue }
            $cells = @(($l.Trim().Trim('|') -split '\|') | ForEach-Object { $_.Trim() })
            if ($cells.Count -lt 5 -or $cells[0] -eq '短形' -or $cells[0] -match '^-+$') { continue }
            $val = if ($cells[2] -eq 'なし') { "none" } else { "value" }
            $cmd = if ($cells[3] -match '`(load-file|eval-expression)') { $Matches[1] } elseif ($cells[3] -match '^そのコマンド') { "call" } else { "none" }
            foreach ($c in @($cells[0], $cells[1])) {
                foreach ($m in [regex]::Matches($c, '`([^`]+)`')) {
                    $sp = ($m.Groups[1].Value -split ' ')[0]
                    if ($sp -match '^--?[A-Za-z][A-Za-z-]*$') { Add-Rec "opt/$sp" @{ value = $val; command = $cmd }; $nOpt++ }
                }
            }
        }
    }
    if ($nOpt -lt 14) { Add-Unx "cli.md §2 オプションの表（綴り 14 個: 取れた数 $nOpt）" }
    # §4 --help（最初のコードブロック）
    $s4 = Get-Section $cm '^## 4\. '
    $b4 = @(if ($s4) { Get-Fenced $s4 })
    if ($b4.Count -ge 1) { Add-Rec "output/nem--help" @{ exit = "0"; stderr = ""; stdout = (Get-Sha8 $b4[0]) } } else { Add-Unx "cli.md §4 --help の文のコードブロック" }
    # §5 --version（形）
    $s5 = Get-Section $cm '^## 5\. '
    $vform = $null
    if ($s5) { foreach ($l in $s5) { if ($l -match '（features\.md §22 の `(nem <大版>[^`]+)` と LF）') { $vform = $Matches[1] } } }
    if ($vform) { Add-Rec "output/nem--version" @{ exit = "0"; stderr = ""; form = $vform } } else { Add-Unx "cli.md §5 --version の版の表記の形" }
    # §6.2 誤りの文
    $s6 = Get-Section $cm '^## 6\. '
    $errKey = @{ "知らないオプション" = "unknown-option"; "値の要るオプション" = "missing-value"; "値を取らない" = "extra-value" }
    $nErr = 0
    if ($s6) {
        foreach ($l in $s6) {
            if ($l -notmatch '^\|') { continue }
            $cells = @(($l.Trim().Trim('|') -split '\|') | ForEach-Object { $_.Trim() })
            if ($cells.Count -lt 2) { continue }
            foreach ($k in $errKey.Keys) { if ($cells[0].StartsWith($k) -and $cells[1] -match '^`(nem: [^`]+)`$') { Add-Rec ("output/error/" + $errKey[$k]) @{ exit = "2"; stdout = ""; stderr = ($Matches[1] + "`n") }; $nErr++ } }
        }
    }
    if ($nErr -ne 3) { Add-Unx "cli.md §6.2 構文の誤りの文（3 つ: 取れた数 $nErr）" }
    # §8 付属の実行ファイルの --help（nem-mcp・nem-agent の順）
    $s8 = Get-Section $cm '^## 8\. '
    $b8 = @(if ($s8) { Get-Fenced $s8 })
    if ($b8.Count -ge 2) {
        Add-Rec "output/nem-mcp--help" @{ exit = "0"; stderr = ""; stdout = (Get-Sha8 $b8[0]) }
        Add-Rec "output/nem-agent--help" @{ exit = "0"; stderr = ""; stdout = (Get-Sha8 $b8[1]) }
    } else { Add-Unx "cli.md §8 付属の実行ファイルの --help のコードブロック（2 つ: 取れた数 $($b8.Count)）" }
    return $out.ToArray()
}

# ======================================================================= nem.win の実機
. (Join-Path $PSScriptRoot "_live.ps1")
$cached = Get-IfaceLiveCache $Ctx "cli" $PSCommandPath
if ($cached) {
    foreach ($r in $cached.recs) { $a = @{}; foreach ($k in $r.attrs.Keys) { $a[$k] = $r.attrs[$k] }; [void]$out.Add((New-IfaceRec -Family $r.family -Id $r.id -Attrs $a)) }
    return $out.ToArray()
}
if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "nem.exe が無い（$($Ctx.Exe)）" }
$src = Join-Path $Ctx.Root "src"
# 走査の範囲: 実装の本体の置き場（src・include・js・resources）を全部（拡張子は C++・JS・リソース）。環境変数の名前も、起動の引数も、ここから拾う
$scanFiles = @()
foreach ($d in "src", "include", "js", "resources") {
    $dp = Join-Path $Ctx.Root $d
    if (Test-Path -LiteralPath $dp) { $scanFiles += @(Get-ChildItem -LiteralPath $dp -Recurse -File | Where-Object { $_.Extension -in ".cpp", ".h", ".hpp", ".js", ".mjs", ".rc" }) }
}
$allSrc = @{}; foreach ($f in $scanFiles) { $allSrc[$f.FullName] = Read-Utf8 $f.FullName }
$main = Read-Utf8 (Join-Path $src "app\main.cpp")
# 起動の入口（main・wmain を持つファイル）の引数: 比較の形でなく、文字列リテラルが引数の形（--名前 か -名前）なら全部拾う
$entryText = @(); foreach ($f in $allSrc.Keys) { if ($allSrc[$f] -match '(?m)^\s*(int|auto)\s+(?:WINAPI\s+|APIENTRY\s+)?(w?main|wWinMain|WinMain)\s*\(') { $entryText += $allSrc[$f] } }
if ($entryText.Count -eq 0) { throw "起動の入口（main・wmain）を持つファイルが src に無い" }

# ---- 静的: 起動の引数（入口のファイルの引数の形の文字列）
$flagNames = @($entryText | ForEach-Object { [regex]::Matches($_, '(?<![A-Za-z0-9_-])[Lu8]*"(--?[A-Za-z][A-Za-z-]*)"') } | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
# 引数の解釈の表（src\features\os\CommandLine.cpp の kSpecs: {綴り, Opt::種類, 値を取るか}）。-q の綴りは Opt::Quick の行
$cmdLine = Read-Utf8 (Join-Path $src "features\os\CommandLine.cpp")
$optTable = @([regex]::Matches($cmdLine, '\{L"(--?[A-Za-z][A-Za-z-]*)",\s*Opt::(\w+),\s*(true|false)\}') | ForEach-Object { @{ name = $_.Groups[1].Value; kind = $_.Groups[2].Value; takes = ($_.Groups[3].Value -eq "true") } })
if ($optTable.Count -eq 0) { throw "CommandLine.cpp の引数の表（kSpecs）が読めない" }
$quickSet = @($optTable | Where-Object { $_.kind -eq "Quick" } | ForEach-Object { $_.name })
$handoffNo = ($main -match 'const bool handoff = !quick &&')
$saveErr = $null
foreach ($f in $allSrc.Keys) { if ($allSrc[$f] -match 'L"(-q で起動しているので custom\.json に保存しません)"') { $saveErr = $Matches[1]; break } }

# ---- 実機: -q の効き（custom.json・user package・init.js を読まない）
$reg = Get-IfaceDumpRegistry $Ctx
function Opt-Default([string]$n) { $o = @($reg.options | Where-Object { $_.name -eq $n }); if ($o.Count) { $o[0].default } else { $null } }
$defFill = Opt-Default "fill-column"; $defTab = Opt-Default "tab-width"; $defIndent = Opt-Default "indent-tabs-mode"
$pkgVal = -not [bool]$defIndent
$files = @{
    "custom.json" = ('{"fill-column":' + 33 + '}')
    "scripts\pk.js" = ('// Package: pk' + "`n" + 'nem.setOption("indent-tabs-mode", ' + $(if ($pkgVal) { "true" } else { "false" }) + ', true);')
}
$initJs = 'nem.setOption("tab-width", 7, true);'
$skips = @()
$H = Start-IfaceNem $Ctx "cliq" $initJs 120000 @("-q") $files
try {
    $g = { param($n) (Invoke-IfaceCall $H.Sb.Sock @{ id = 1; command = "get-option"; args = @{ name = $n } }).result }
    if ((& $g "fill-column") -eq $defFill) { $skips += "custom.json" }
    if ((& $g "tab-width") -eq $defTab) { $skips += "init.js" }
    if ((& $g "indent-tabs-mode") -eq $defIndent) { $skips += "user-package" }
} finally { Stop-IfaceNem $H }
foreach ($f in $quickSet) { Add-Rec "flag/$f" @{ skips = (($skips | Sort-Object) -join ","); handoff = $(if ($handoffNo) { "false" } else { "true" }) } }
Add-Rec "flag/-q.save-error" @{ text = $(if ($saveErr) { $saveErr } else { "<無>" }) }
# 仕様に無い引数（試験・OS 連携の入口）
foreach ($f in $flagNames) { if ($quickSet -notcontains $f) { Add-Rec "flag/$f" @{ skips = "<n/a>"; handoff = "<n/a>" } } }

# ---- 実機: NEM_HOME（既定の口が NEM_HOME の中に開く）・NEM_SNAPSHOT（状態の置き場を読まない）
$home_ok = "false"
$mcpExe = Join-Path (Split-Path $Ctx.Exe -Parent) "nem-mcp.exe"
$sbh = New-IfaceSandbox $Ctx "clih"
$srv = $null
try {
    # 普通の起動（窓あり）では nem を起こせないので、NEM_HOME の中の既定の道（nem.sock）に偽の口を置き、nem-mcp が NEM_SOCKET なしでそこへつなぐことで見る（nem 本体も同じ解決の関数）
    $srv = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::Unix, [System.Net.Sockets.SocketType]::Stream, [System.Net.Sockets.ProtocolType]::Unspecified)
    $srv.Bind((New-Object System.Net.Sockets.UnixDomainSocketEndPoint((Join-Path $sbh.Home "nem.sock"))))
    $srv.Listen(2)
    $info = New-Object System.Diagnostics.ProcessStartInfo($mcpExe)
    $info.UseShellExecute = $false; $info.RedirectStandardInput = $true; $info.RedirectStandardOutput = $true
    $info.StandardOutputEncoding = New-Object System.Text.UTF8Encoding($false)
    Set-IfaceEnv $info $sbh @{}
    $pr = [System.Diagnostics.Process]::Start($info)
    $pr.StandardInput.WriteLine('{"jsonrpc":"2.0","id":1,"method":"tools/list"}')
    $pr.StandardInput.Close()
    if ($srv.Poll(20000000, [System.Net.Sockets.SelectMode]::SelectRead)) {
        $c = $srv.Accept()
        $buf = New-Object byte[] 4096; $null = $c.Receive($buf)
        $c.Send([System.Text.Encoding]::UTF8.GetBytes('{"id":1,"ok":true,"result":[]}' + "`n")) | Out-Null
        $c.Dispose()
        $o = $pr.StandardOutput.ReadToEnd()
        $home_ok = $(if ($o -like '*"tools":`[`]*') { "true" } else { "false" })
    }
    if (-not $pr.HasExited) { $pr.Kill() }
} catch { $home_ok = "false" } finally { if ($srv) { $srv.Dispose() }; Remove-IfaceSandbox $sbh }
Add-Rec "env/NEM_HOME" @{ role = "state-root"; socketInside = $home_ok }
$snapIO = "unknown"
try {
    $H = Start-IfaceNem $Ctx "clis" "" 60000 $null @{ "custom.json" = '{"fill-column":33}' } @{} @{ NEM_SNAPSHOT = "1" }
    try { $v = (Invoke-IfaceCall $H.Sb.Sock @{ id = 1; command = "get-option"; args = @{ name = "fill-column" } }).result; $snapIO = $(if ($v -eq $defFill) { "none" } else { "read" }) } finally { Stop-IfaceNem $H }
} catch { $snapIO = "unknown" }
Add-Rec "env/NEM_SNAPSHOT" @{ role = "verification"; stateIO = $snapIO }

# ---- 静的: 実装の本体の置き場（src・include・js・resources）全体の NEM_* の文字列（L"…"・"…"・'…'。組み立てる名前の前半 NEM_TEST_ なども拾う。
#      仕様が名前を挙げる物以外は、仕様に無い面）
$envNames = @{}
foreach ($f in $allSrc.Keys) { foreach ($m in [regex]::Matches($allSrc[$f], '["''](NEM_[A-Za-z0-9_]*)')) { $envNames[$m.Groups[1].Value] = $true } }
foreach ($n in ($envNames.Keys | Sort-Object)) {
    if ($n -eq "NEM_HOME" -or $n -eq "NEM_SNAPSHOT") { continue }   # 実機の観測で出した
    Add-Rec "env/$n" @{ role = $(if ($n -eq "NEM_SCRIPT") { "verification" } elseif ($n -eq "NEM_SOCKET") { "socket-path" } else { "<n/a>" }) }
}
# NEM_SCRIPT: 子へ漏らさない物としてソースにある（検査用の変数）
# ---- 静的: オプションの表（cli.md §2）。呼ぶコマンドは、要求の列を実行する側（OpenRequest.cpp）が実際に呼んでいる名前で確かめる
$allText = ($allSrc.Values -join "`n")
$cmdOf = @{
    Help = "none"; Version = "none"; Quick = "none"; Chdir = "none"
    Load = $(if ($allText -match 'L"load-file"') { "load-file" } else { "<無>" })
    Eval = $(if ($allText -match 'L"eval-expression"') { "eval-expression" } else { "<無>" })
    Funcall = $(if ($allText -match 'ed\.call\(q\.text, Value::obj\(\)\)') { "call" } else { "<無>" })
}
foreach ($o in $optTable) { Add-Rec ("opt/" + $o.name) @{ value = $(if ($o.takes) { "value" } else { "none" }); command = $cmdOf[$o.kind] } }
# ---- 実機: 窓を作らない出力（--help・--version・構文の誤り・付属の実行ファイルの --help）。引数を渡して標準出力・標準エラー・終了コードを見る
function Invoke-CliProc([string]$Exe, [string[]]$ArgList) {
    $info = New-Object System.Diagnostics.ProcessStartInfo($Exe)
    foreach ($a in $ArgList) { [void]$info.ArgumentList.Add($a) }
    $info.UseShellExecute = $false; $info.RedirectStandardOutput = $true; $info.RedirectStandardError = $true; $info.CreateNoWindow = $true
    $info.StandardOutputEncoding = New-Object System.Text.UTF8Encoding($false); $info.StandardErrorEncoding = New-Object System.Text.UTF8Encoding($false)
    $info.EnvironmentVariables["NEM_HOME"] = (Join-Path $Ctx.OutDir "cli-probe-home")
    $info.EnvironmentVariables.Remove("NEM_SOCKET")
    $pr = [System.Diagnostics.Process]::Start($info)
    $so = $pr.StandardOutput.ReadToEndAsync(); $se = $pr.StandardError.ReadToEndAsync()
    if (-not $pr.WaitForExit(30000)) { try { $pr.Kill() } catch {}; return @{ exit = -1; stdout = "<時間切れ>"; stderr = "<時間切れ>" } }
    return @{ exit = $pr.ExitCode; stdout = $so.Result; stderr = $se.Result }
}
function Get-Sha8([string]$s) { $sha = [System.Security.Cryptography.SHA1]::Create(); -join ($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($s))[0..3] | ForEach-Object { $_.ToString("x2") }) }
$binDir = Split-Path $Ctx.Exe -Parent
$r = Invoke-CliProc $Ctx.Exe @("--help")
Add-Rec "output/nem--help" @{ exit = [string]$r.exit; stderr = $r.stderr; stdout = (Get-Sha8 $r.stdout) }
$r = Invoke-CliProc $Ctx.Exe @("--version")
$vform = "<形が違う: " + ($r.stdout -replace "`n", "\n") + ">"
if ($r.stdout -match '^nem \d+\.\d+\.\d+ \(spec \d+\.\d+\.\d+, [^,()]+, \d{4}-\d{2}-\d{2} \d{2}:\d{2}\)\n$') { $vform = "nem <大版>.<小版>.<修正番号> (spec <仕様の版>, <commit>, <ビルドの日時（分まで）>)" }
Add-Rec "output/nem--version" @{ exit = [string]$r.exit; stderr = $r.stderr; form = $vform }
# 誤りの文: 打った綴りを仕様の置き換え名（<引数>・<名前>）へ戻して比べる
foreach ($e in @(@("unknown-option", @("--bogus"), "--bogus", "<引数>"), @("missing-value", @("--load"), "--load", "<名前>"), @("extra-value", @("--help=1"), "--help", "<名前>"))) {
    $r = Invoke-CliProc $Ctx.Exe $e[1]
    $argText = $e[1][0]
    $norm = $r.stderr.Replace(": " + $argText + "（", ": <引数>（")
    if ($e[0] -ne "unknown-option") { $norm = $r.stderr.Replace("オプション " + $e[2] + " ", "オプション <名前> ") }
    Add-Rec ("output/error/" + $e[0]) @{ exit = [string]$r.exit; stdout = $r.stdout; stderr = $norm }
}
foreach ($n in @("nem-mcp", "nem-agent")) {
    $x = Join-Path $binDir ($n + ".exe")
    if (-not (Test-Path -LiteralPath $x)) { Add-Rec "output/$n--help" @{ exit = "<実行ファイルが無い>"; stderr = ""; stdout = "" }; continue }
    $r = Invoke-CliProc $x @("--help")
    Add-Rec "output/$n--help" @{ exit = [string]$r.exit; stderr = $r.stderr; stdout = (Get-Sha8 $r.stdout) }
}
# ---- 静的: インストーラ（install.ps1 の param と置き先の決め方）
$inst = Read-Utf8 (Join-Path $Ctx.Root "install.ps1")
$pm = [regex]::Match($inst, '(?s)\nparam\((.*?)\n\)')
if (-not $pm.Success) { throw "install.ps1 の param が読めない" }
foreach ($m in [regex]::Matches($pm.Groups[1].Value, '\[(?:string|switch)\]\$([A-Za-z]+)')) { Add-Rec ("install.param/-" + $m.Groups[1].Value) @{ present = "true" } }
$order = "<読めない>"
if ($inst -match '(?s)if \(-not \$InstallDir\) \{\s*if \(\$env:AGENT_INSTALL_DIR\) \{ \$InstallDir = \$env:AGENT_INSTALL_DIR \}\s*else \{ \$InstallDir = Join-Path \$env:USERPROFILE "\.local\\bin" \}') { $order = "-InstallDir>AGENT_INSTALL_DIR>default" }
Add-Rec "install.dir.order" @{ order = $order }
Add-Rec "env/AGENT_INSTALL_DIR" @{ role = $(if ($inst -match '\$env:AGENT_INSTALL_DIR') { "install-dir" } else { "<無>" }) }
Save-IfaceLiveCache $Ctx "cli" @{ recs = @($out | ForEach-Object { @{ family = $_.family; id = $_.id; attrs = $_.attrs } }) }
$out.ToArray()
