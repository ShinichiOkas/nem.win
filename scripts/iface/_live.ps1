# iface-diff の抽出器が使う、隔離した実機（nem.exe・nem-mcp.exe）の起動と問い合わせの道具（dot-source して使う）。
# 担当: mcp・external-open・cli。利用者の nem・%USERPROFILE%\.nem・クラウドの LLM・SendInput は使わない。
#   隔離: NEM_HOME・USERPROFILE・LOCALAPPDATA を build\iface-diff\ の下へ、NEM_NO_SHELL_REGISTER=1・NEM_NO_CLIPBOARD=1・NEM_SHELL_OFFSCREEN=1
# 実機の結果は build\iface-diff\live-<名前>.json に残す。-Static のときは、nem.exe より新しい残しがあればそれを使い、無ければ実機を取る
# （regress の速い版が毎回起動版を起こさずに済むように。残しは実機の取り直し〈フルの回〉で作り直す）。
$ErrorActionPreference = "Stop"
if ($PSVersionTable.PSVersion.Major -lt 7) { throw "iface 抽出器（実機つき）は PowerShell 7 以上（pwsh）で走らせる（AF_UNIX の口を .NET で開くため）" }
$script:LiveUtf8 = New-Object System.Text.UTF8Encoding($false)
$script:IfaceLiveDir = $PSScriptRoot   # 読み込んだ時点の置き場
. (Join-Path $PSScriptRoot "..\lock.ps1")   # Enter-NemLock・Exit-NemLock（この PC の順番待ち）

# 残しの読み出し。使えるときだけ値（ConvertFrom-Json -AsHashtable）を返し、無ければ $null
function Get-IfaceLiveCache([hashtable]$Ctx, [string]$Name, [string]$ExtractorFile) {
    $p = Join-Path $Ctx.OutDir ("live-" + $Name + ".json")
    # -Fresh（regress の全種類の回。#118）は写しを一切使わない。-Static でも、exe・抽出器の部品（scripts\iface\*.ps1 の全部と lock.ps1。_lib・_drive などの共通の部品も含む）の
    # どれかが写しより新しければ使わない（前は exe・その抽出器・_live.ps1 だけ見て、ほかの部品を直しても古い写しを読んだ）
    if ($Ctx.Fresh -or -not $Ctx.Static -or -not (Test-Path -LiteralPath $p)) { return $null }
    $t = (Get-Item -LiteralPath $p).LastWriteTimeUtc
    foreach ($dep in (@($Ctx.Exe, $ExtractorFile, (Join-Path $script:IfaceLiveDir "..\lock.ps1")) + @(Get-ChildItem -LiteralPath $script:IfaceLiveDir -Filter *.ps1 -File | ForEach-Object { $_.FullName }))) {
        if ((Test-Path -LiteralPath $dep) -and (Get-Item -LiteralPath $dep).LastWriteTimeUtc -gt $t) { return $null }
    }
    return (Read-Utf8 $p | ConvertFrom-Json -AsHashtable)
}
function Save-IfaceLiveCache([hashtable]$Ctx, [string]$Name, $Data) {
    New-Item -ItemType Directory -Force -Path $Ctx.OutDir | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $Ctx.OutDir ("live-" + $Name + ".json")), ($Data | ConvertTo-Json -Depth 12), $script:LiveUtf8)
}

# 隔離した作業場所（NEM_HOME などの親）。AF_UNIX の道は 108 バイトまでなので、短い名前にする
function New-IfaceSandbox([hashtable]$Ctx, [string]$Tag) {
    # 場所は TEMP の下の短い名前（WebView2 のユーザーデータと AF_UNIX の道が長い道で壊れるため。build\ の下では JS が応答しなかった）
    $dir = Join-Path ([System.IO.Path]::GetTempPath()) ("nemi" + $PID + $Tag)
    for ($i = 0; $i -lt 20 -and (Test-Path -LiteralPath $dir); $i++) {
        Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $dir) { Start-Sleep -Milliseconds 300 }
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $dir "h"), (Join-Path $dir "w"), (Join-Path $dir "l") | Out-Null
    [pscustomobject]@{ Dir = $dir; Home = (Join-Path $dir "h"); Work = (Join-Path $dir "w"); Sock = (Join-Path $dir "s.sock") }
}
function Remove-IfaceSandbox($Sb) {
    for ($i = 0; $i -lt 20 -and (Test-Path -LiteralPath $Sb.Dir); $i++) {
        Remove-Item -LiteralPath $Sb.Dir -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $Sb.Dir) { Start-Sleep -Milliseconds 300 }
    }
}
function Set-IfaceEnv($Info, $Sb, [hashtable]$Extra = @{}) {
    $e = @{ NEM_HOME = $Sb.Home; USERPROFILE = $Sb.Dir; LOCALAPPDATA = (Join-Path $Sb.Dir "l"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1"
        NEM_SHELL_OFFSCREEN = "1"; NEM_NO_ACTIVATE = "1" }
    foreach ($k in $Extra.Keys) { $e[$k] = $Extra[$k] }
    foreach ($k in "NEM_SNAPSHOT", "NEM_SCRIPT", "NEM_SOCKET") { [void]$Info.Environment.Remove($k) }
    foreach ($k in $e.Keys) { if ($null -eq $e[$k]) { [void]$Info.Environment.Remove($k) } else { $Info.Environment[$k] = [string]$e[$k] } }
}

# 隔離した nem を `--drive`（窓なし・台本は待つだけ）で起こし、口が開くまで待つ。戻り値 = @{Proc; Sb; Lock}
#   -PlainArgs を与えると `--drive` でなく、その引数で（普通の起動のしかたで）起こす（-q・ファイル・nemac:// を確かめる用）。
#   -HomeFiles / -WorkFiles: NEM_HOME・作業ディレクトリへ置くファイル（相対パス → 内容）。-Env: 足す環境変数（値 $null で外す。NEM_SOCKET を $null にすると既定の口）
function Start-IfaceNem([hashtable]$Ctx, [string]$Tag, [string]$InitJs = "", [int]$HoldMs = 120000, [string[]]$PlainArgs = $null,
                        [hashtable]$HomeFiles = @{}, [hashtable]$WorkFiles = @{}, [hashtable]$Env = @{}, [string]$SockPath = "") {
    $lock = Enter-NemLock
    $sb = New-IfaceSandbox $Ctx $Tag
    if ($InitJs) { [System.IO.File]::WriteAllText((Join-Path $sb.Home "init.js"), $InitJs, $script:LiveUtf8) }
    foreach ($pair in @(@($HomeFiles, $sb.Home), @($WorkFiles, $sb.Work))) {
        foreach ($k in $pair[0].Keys) {
            $f = Join-Path $pair[1] $k
            New-Item -ItemType Directory -Force -Path (Split-Path $f -Parent) | Out-Null
            [System.IO.File]::WriteAllText($f, $pair[0][$k], $script:LiveUtf8)
        }
    }
    $info = New-Object System.Diagnostics.ProcessStartInfo($Ctx.Exe)
    $info.UseShellExecute = $false
    $info.WorkingDirectory = $sb.Work
    if ($null -ne $PlainArgs) { foreach ($a in $PlainArgs) { $info.ArgumentList.Add($a) } }
    else {
        $steps = Join-Path $sb.Dir "steps.txt"
        [System.IO.File]::WriteAllText($steps, "sleep $HoldMs`n", $script:LiveUtf8)
        $info.ArgumentList.Add("--drive"); $info.ArgumentList.Add($steps); $info.ArgumentList.Add((Join-Path $sb.Dir "out.txt"))
    }
    $e = @{ NEM_SOCKET = $sb.Sock }
    foreach ($k in $Env.Keys) { $e[$k] = $Env[$k] }
    if ($SockPath -eq "") { $SockPath = $(if ($e.ContainsKey("NEM_SOCKET") -and $e["NEM_SOCKET"]) { $e["NEM_SOCKET"] } else { Join-Path $sb.Home "nem.sock" }) }
    $sb.Sock = $SockPath
    Set-IfaceEnv $info $sb $e
    $p = [System.Diagnostics.Process]::Start($info)
    $null = $p.Handle
    $h = @{ Proc = $p; Sb = $sb; Lock = $lock }
    $up = $false
    for ($i = 0; $i -lt 900 -and -not $up; $i++) {
        if ($p.HasExited) { break }
        try { $c = New-IfaceConn $sb.Sock; $c.Dispose(); $up = $true } catch { Start-Sleep -Milliseconds 100 }
    }
    if (-not $up) { Stop-IfaceNem $h; throw "隔離した nem の口が開かない（$Tag）" }
    $h
}
function Stop-IfaceNem($H) {
    if ($H.Proc -and -not $H.Proc.HasExited) { try { $H.Proc.Kill($true) } catch {} ; [void]$H.Proc.WaitForExit(5000) }
    if ($H.Lock) { Exit-NemLock $H.Lock }
    Remove-IfaceSandbox $H.Sb
}

function New-IfaceConn([string]$Path, [int]$TimeoutMs = 20000) {
    $s = New-Object System.Net.Sockets.Socket([System.Net.Sockets.AddressFamily]::Unix, [System.Net.Sockets.SocketType]::Stream, [System.Net.Sockets.ProtocolType]::Unspecified)
    $s.ReceiveTimeout = $TimeoutMs
    $s.Connect((New-Object System.Net.Sockets.UnixDomainSocketEndPoint($Path)))
    $s
}
# 1 行送って 1 行受ける（nem の口。1 行 1 JSON）。戻り値は受けた行の文字列
function Invoke-IfaceSock([string]$Path, [string]$Line, [int]$TimeoutMs = 20000) {
    $s = New-IfaceConn $Path $TimeoutMs
    try {
        $b = $script:LiveUtf8.GetBytes($Line + "`n")
        $sent = 0
        while ($sent -lt $b.Length) { $sent += $s.Send($b, $sent, $b.Length - $sent, [System.Net.Sockets.SocketFlags]::None) }
        $all = New-Object System.IO.MemoryStream
        $one = New-Object byte[] 1
        while ($true) { if ($s.Receive($one) -le 0) { break }; if ($one[0] -eq 10) { break }; $all.WriteByte($one[0]) }
        $script:LiveUtf8.GetString($all.ToArray())
    } finally { $s.Dispose() }
}
# 口へ要求（ハッシュ）を送って応答を hashtable で返す
function Invoke-IfaceCall([string]$Path, [hashtable]$Req, [int]$TimeoutMs = 20000) {
    (Invoke-IfaceSock $Path ($Req | ConvertTo-Json -Compress -Depth 20) $TimeoutMs) | ConvertFrom-Json -AsHashtable
}

# 実行ファイルを隔離環境で動かし、標準入力へ行を渡して標準出力の行を返す（標準入力は閉じる）
function Invoke-IfaceExe([string]$Exe, [string[]]$ArgList, [string[]]$InputLines, $Sb, [hashtable]$Env = @{}, [int]$WaitMs = 30000, [string]$Cwd = "") {
    $info = New-Object System.Diagnostics.ProcessStartInfo($Exe)
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.StandardOutputEncoding = $script:LiveUtf8
    $info.StandardErrorEncoding = $script:LiveUtf8
    if ($Cwd) { $info.WorkingDirectory = $Cwd } else { $info.WorkingDirectory = $Sb.Work }
    foreach ($a in $ArgList) { $info.ArgumentList.Add($a) }
    Set-IfaceEnv $info $Sb $Env
    $p = [System.Diagnostics.Process]::Start($info)
    if ($InputLines.Count -gt 0) {
        $bytes = $script:LiveUtf8.GetBytes(($InputLines -join "`n") + "`n")
        $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    }
    $p.StandardInput.Close()
    $o = $p.StandardOutput.ReadToEndAsync()
    $er = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit($WaitMs)) { try { $p.Kill($true) } catch {}; throw "$([System.IO.Path]::GetFileName($Exe)) が終わらない" }
    [pscustomobject]@{ Out = @($o.Result -split "`r?`n" | Where-Object { $_ }); Err = $er.Result; Code = $p.ExitCode }
}

# ConvertFrom-Json -AsHashtable の値（IDictionary・リスト）にも使える正規形（鍵の順の JSON 文字列。_lib の ConvertTo-Canon は pscustomobject 用）
function ConvertTo-CanonH($v) {
    if ($null -eq $v) { return "null" }
    if ($v -is [string]) { $bs = [string][char]92; return ('"' + $v.Replace($bs, $bs + $bs).Replace('"', $bs + '"') + '"') }
    if ($v -is [bool]) { return $(if ($v) { "true" } else { "false" }) }
    if ($v -is [System.Collections.IDictionary]) { return "{" + ((@($v.Keys | Sort-Object) | ForEach-Object { (ConvertTo-CanonH ([string]$_)) + ":" + (ConvertTo-CanonH $v[$_]) }) -join ",") + "}" }
    if ($v -is [System.ValueType]) { return ([string]$v) }
    if ($v -is [System.Collections.IEnumerable]) { return "[" + ((@($v) | ForEach-Object { ConvertTo-CanonH $_ }) -join ",") + "]" }
    return (ConvertTo-Canon $v)
}

# 実機の登録簿（nem.exe --dump-registry を隔離して直接動かす。conformance.ps1 は python の spec-diff を走らせるので使わない）
function Get-IfaceDumpRegistry([hashtable]$Ctx) {
    $sb = New-IfaceSandbox $Ctx "reg"
    try {
        $dst = Join-Path $sb.Dir "registry.json"
        $lock = Enter-NemLock
        try { $r = Invoke-IfaceExe $Ctx.Exe @("--dump-registry", $dst) @() $sb @{} 90000 } finally { Exit-NemLock $lock }
        if (-not (Test-Path -LiteralPath $dst)) { throw "--dump-registry が登録簿を書かない（終了 $($r.Code)）" }
        ConvertFrom-Json (Read-Utf8 $dst)
    } finally { Remove-IfaceSandbox $sb }
}
