# 共通仕様の写し docs\spec\ を nem.mac の docs/spec/ と常に一致させる（バイト単位の完全コピー）。
#   powershell -File scripts\sync-spec.ps1            同期して差を表示する（既定）
#   powershell -File scripts\sync-spec.ps1 -Check    差があれば一覧を出して exit 1（何も書き換えない）
#   powershell -File scripts\sync-spec.ps1 -Check -Staged   git の index 同士で比べる（pre-commit 用。scripts\hooks\pre-commit）
# 元は、サブモジュール external\nem.mac の pin（nem.win の index に載っているコミット）の git オブジェクト。
# サブモジュールの作業ツリーは読まない（別の役が nem.mac を編集中でも、改行の設定が違っても、写しは変わらない）。
# 写しの docs\spec は手で編集しない。コピー先にだけある物は削除する（ミラー）。例外は SYNCED-FROM-NEM-MAC.txt だけ。
# 終了コード: 0 一致または同期済み / 1 -Check で差あり / 2 環境の不備（サブモジュールが空・pin のコミットが無い など）
param(
    [switch]$Check,
    [switch]$Staged,
    [string]$Root = ""
)
$ErrorActionPreference = "Stop"
if (-not $Root) { $Root = Split-Path $PSScriptRoot -Parent }
$Root = (Resolve-Path -LiteralPath $Root).Path
$sub = Join-Path $Root "external\nem.mac"
$spec = Join-Path $Root "docs\spec"
$markerName = "SYNCED-FROM-NEM-MAC.txt"
$markerText = "このフォルダ docs/spec/ は nem.mac の docs/spec/ のバイト単位の完全な写し（external/nem.mac の pin から作る）。手で編集しない。直すのは nem.mac 側で、scripts\sync-spec.ps1 で同期する。`n(Byte-exact mirror of nem.mac docs/spec. Do not edit by hand; run scripts\sync-spec.ps1.)`n"

function Fail-Env([string]$msg) { Write-Host "FAIL sync-spec: $msg"; exit 2 }

if ($Staged -and -not $Check) { Fail-Env "-Staged は -Check と一緒にだけ使う" }

# git を起こす。pre-commit の中では GIT_INDEX_FILE などが入っているので消す（サブモジュールへの呼び出しが親を見ないように）
function Invoke-Git([string]$Dir, [string[]]$GitArgs, [switch]$Binary) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = "git"
    $psi.WorkingDirectory = $Dir
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    foreach ($k in @("GIT_INDEX_FILE", "GIT_DIR", "GIT_WORK_TREE", "GIT_PREFIX", "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES")) {
        if ($psi.EnvironmentVariables.ContainsKey($k)) { $psi.EnvironmentVariables.Remove($k) }
    }
    $q = foreach ($a in $GitArgs) {
        if ($a -eq "" -or $a -match '[\s"]') { '"' + ($a -replace '(\\*)"', '$1$1\"' -replace '(\\+)$', '$1$1') + '"' } else { $a }
    }
    $psi.Arguments = ($q -join " ")
    $p = [System.Diagnostics.Process]::Start($psi)
    $errTask = $p.StandardError.ReadToEndAsync()
    if ($Binary) {
        $ms = New-Object System.IO.MemoryStream
        $p.StandardOutput.BaseStream.CopyTo($ms)
        $bytes = $ms.ToArray()
        $text = ""
    } else {
        $text = $p.StandardOutput.ReadToEnd()
        $bytes = $null
    }
    $p.WaitForExit()
    [pscustomobject]@{ Code = $p.ExitCode; Text = $text; Bytes = $bytes; Err = $errTask.Result }
}

function Get-BlobSha([byte[]]$Bytes) {
    $head = [System.Text.Encoding]::ASCII.GetBytes("blob " + $Bytes.Length + [char]0)
    $all = New-Object byte[] ($head.Length + $Bytes.Length)
    [System.Array]::Copy($head, 0, $all, 0, $head.Length)
    [System.Array]::Copy($Bytes, 0, $all, $head.Length, $Bytes.Length)
    $sha1 = [System.Security.Cryptography.SHA1]::Create()
    try { -join ($sha1.ComputeHash($all) | ForEach-Object { $_.ToString("x2") }) } finally { $sha1.Dispose() }
}

# --- pin（nem.win の index にある external/nem.mac のコミット）
$r = Invoke-Git $Root @("ls-files", "-s", "-z", "--", "external/nem.mac")
if ($r.Code -ne 0) { Fail-Env "git ls-files が失敗した: $($r.Err.Trim())" }
$pin = $null
foreach ($e in $r.Text.Split([char]0)) {
    if ($e -match '^160000 ([0-9a-f]{40}) 0\t') { $pin = $Matches[1] }
}
if (-not $pin) { Fail-Env "index に external/nem.mac のサブモジュール（pin）が無い" }
$pin7 = $pin.Substring(0, 7)

# 空のフォルダに git -C すると親（nem.win）を見てしまう。先に .git の有無で止める
if (-not (Test-Path -LiteralPath (Join-Path $sub ".git"))) {
    Fail-Env "サブモジュール external\nem.mac が空（未取得）。git submodule update --init --recursive を流す（install.bat でも可）"
}
$r = Invoke-Git $sub @("cat-file", "-e", "$pin^{commit}")
if ($r.Code -ne 0) {
    Fail-Env "サブモジュールに pin のコミット $pin7 が無い。git submodule update --init --recursive を流す（install.bat でも可）"
}
$r = Invoke-Git $sub @("rev-parse", "HEAD")
$subHead = $r.Text.Trim()
if ($subHead -and $subHead -ne $pin) {
    Write-Host "注意 sync-spec: external\nem.mac の HEAD ($($subHead.Substring(0, 7))) は nem.win の pin ($pin7) と違う。写しは pin の内容で作る/比べる。"
}

# --- 期待（pin の docs/spec の blob）
$r = Invoke-Git $sub @("ls-tree", "-r", "-z", "--full-tree", $pin, "--", "docs/spec")
if ($r.Code -ne 0) { Fail-Env "pin $pin7 の docs/spec を読めない: $($r.Err.Trim())" }
$expected = New-Object "System.Collections.Generic.Dictionary[string,string]"
foreach ($e in $r.Text.Split([char]0)) {
    if (-not $e) { continue }
    $tab = $e.IndexOf("`t")
    $meta = $e.Substring(0, $tab).Split(" ")
    $path = $e.Substring($tab + 1)
    if ($meta[1] -ne "blob" -or $meta[0] -notin @("100644", "100755")) { Fail-Env "pin の docs/spec に通常のファイルでない物がある: $path ($($meta[0]) $($meta[1]))" }
    if (-not $path.StartsWith("docs/spec/")) { continue }
    $expected[$path.Substring(10)] = $meta[2]
}
if ($expected.Count -eq 0) { Fail-Env "pin $pin7 に docs/spec が無い" }
$markerBytes = (New-Object System.Text.UTF8Encoding($false)).GetBytes($markerText)
$markerSha = Get-BlobSha $markerBytes

# --- 実際（-Staged: index / 既定: 作業ツリー）
function Get-Actual {
    $actual = New-Object "System.Collections.Generic.Dictionary[string,string]"
    if ($Staged) {
        $r = Invoke-Git $Root @("ls-files", "-s", "-z", "--", "docs/spec")
        if ($r.Code -ne 0) { Fail-Env "git ls-files が失敗した: $($r.Err.Trim())" }
        foreach ($e in $r.Text.Split([char]0)) {
            if (-not $e) { continue }
            $tab = $e.IndexOf("`t")
            $meta = $e.Substring(0, $tab).Split(" ")
            if ($meta[2] -ne "0") { Fail-Env "docs/spec に衝突の途中の物がある: $($e.Substring($tab + 1))" }
            $actual[$e.Substring($tab + 1).Substring(10)] = $meta[1]
        }
    } elseif (Test-Path -LiteralPath $spec) {
        $base = (Resolve-Path -LiteralPath $spec).Path.TrimEnd('\')
        foreach ($f in Get-ChildItem -LiteralPath $spec -Recurse -File -Force) {
            $rel = $f.FullName.Substring($base.Length + 1).Replace('\', '/')
            $actual[$rel] = Get-BlobSha ([System.IO.File]::ReadAllBytes($f.FullName))
        }
    }
    return $actual
}

function Get-Diff($actual) {
    $changed = New-Object System.Collections.Generic.List[string]
    $missing = New-Object System.Collections.Generic.List[string]
    $extra = New-Object System.Collections.Generic.List[string]
    foreach ($k in ($expected.Keys | Sort-Object)) {
        if (-not $actual.ContainsKey($k)) { $missing.Add($k) }
        elseif ($actual[$k] -cne $expected[$k]) { $changed.Add($k) }
    }
    foreach ($k in ($actual.Keys | Sort-Object)) {
        if ($k -ceq $markerName) { continue }
        if (-not $expected.ContainsKey($k)) { $extra.Add($k) }
    }
    # 大文字小文字だけ違う名前（Windows では同じファイル）は、期待の名前と綴りが違う物として扱う
    if (-not $actual.ContainsKey($markerName)) { $missing.Add($markerName) }
    elseif ($actual[$markerName] -cne $markerSha) { $changed.Add($markerName) }
    [pscustomobject]@{ Changed = $changed; Missing = $missing; Extra = $extra; Count = $changed.Count + $missing.Count + $extra.Count }
}

function Show-List([string]$label, $items) {
    if ($items.Count -eq 0) { return }
    Write-Host "  ${label}: $($items.Count)"
    $items | Select-Object -First 30 | ForEach-Object { Write-Host "    $_" }
    if ($items.Count -gt 30) { Write-Host "    ...ほか $($items.Count - 30) 件" }
}

$diff = Get-Diff (Get-Actual)

if ($Check) {
    if ($diff.Count -eq 0) { Write-Host "OK sync-spec -Check: docs\spec は nem.mac の pin $pin7 と一致（$($expected.Count) ファイル）"; exit 0 }
    $where = if ($Staged) { "（index）" } else { "" }
    Write-Host "FAIL sync-spec -Check: docs\spec$where が nem.mac の pin $pin7 と一致しない"
    Show-List "内容が違う" $diff.Changed
    Show-List "無い" $diff.Missing
    Show-List "余計（nem.mac に無い）" $diff.Extra
    Write-Host "直し方: powershell -File scripts\sync-spec.ps1 を流す（git add docs/spec も）。docs\spec は手で編集しない（直すのは nem.mac）。"
    exit 1
}

if ($diff.Count -eq 0) { Write-Host "sync-spec: 差なし（pin $pin7・$($expected.Count) ファイル）"; exit 0 }

# 同期: 先に余計を消し、そのあと書く（大文字小文字だけの改名で、書いた物を消さないため）
New-Item -ItemType Directory -Force -Path $spec | Out-Null
foreach ($k in $diff.Extra) { Remove-Item -LiteralPath (Join-Path $spec ($k.Replace('/', '\'))) -Force }
foreach ($d in @(Get-ChildItem -LiteralPath $spec -Recurse -Directory -Force | Sort-Object { $_.FullName.Length } -Descending)) {
    if (-not (Get-ChildItem -LiteralPath $d.FullName -Force)) { Remove-Item -LiteralPath $d.FullName -Force }
}
foreach ($k in (@($diff.Changed) + @($diff.Missing))) {
    $dest = Join-Path $spec ($k.Replace('/', '\'))
    New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
    if ($k -ceq $markerName) { [System.IO.File]::WriteAllBytes($dest, $markerBytes); continue }
    $b = Invoke-Git $sub @("cat-file", "blob", $expected[$k]) -Binary
    if ($b.Code -ne 0) { Fail-Env "blob $($expected[$k]) ($k) を読めない: $($b.Err.Trim())" }
    [System.IO.File]::WriteAllBytes($dest, $b.Bytes)
}
$after = Get-Diff (Get-Actual)
if ($after.Count -ne 0) {
    Write-Host "FAIL sync-spec: 同期のあとも差が残った"
    Show-List "内容が違う" $after.Changed; Show-List "無い" $after.Missing; Show-List "余計" $after.Extra
    exit 2
}
Write-Host "sync-spec: 同期した（pin $pin7）: 変更 $($diff.Changed.Count)・追加 $($diff.Missing.Count)・削除 $($diff.Extra.Count)"
Show-List "変更" $diff.Changed
Show-List "追加" $diff.Missing
Show-List "削除" $diff.Extra
Write-Host "docs\spec を commit する（git add docs/spec）。"
exit 0
