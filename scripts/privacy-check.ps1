# 公開リポジトリに個人・PC の情報が入っていないことを確かめる（再発防止。2026-12-03 の事案: docs\spec-audit\privacy-incident-2026-12-03.md）。
#   powershell -File scripts\privacy-check.ps1            追跡中の全テキストファイル（external\ のサブモジュールは除く）を走査
#   powershell -File scripts\privacy-check.ps1 -Staged    git add 済みの差分（追加した行とファイル名）だけを走査（pre-commit 用）
# 検出するもの:
#   runtime-*    実行時に取った値（ユーザー名・コンピューター名・ホームの名前）。実値はこのスクリプトにも試験にも書かない
#   users-path   C:\Users\<名前>\ ・ /Users/<名前>/ （TEMP の道もここに入る）。<user> のような置き換えの名前は許す
#   email        個人のメールアドレスの形
# 許可は scripts\privacy-allow.txt（種類・道・一致の正規表現・理由）。runtime-* は許可できない。
# 出力は「種類 道:行」だけ（一致した値は出さない。ログにも残さないため）。終了コード 0=合格・1=検出あり・2=設定の誤り
param([string]$Root = "", [switch]$Staged)
$ErrorActionPreference = "Stop"
if (-not $Root) { $Root = Split-Path $PSScriptRoot -Parent }
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}

function Get-GitLines([string[]]$a) {
    $old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    try { $o = & git -C $Root -c core.quotepath=off @a 2>$null } finally { $ErrorActionPreference = $old }
    if ($LASTEXITCODE -ne 0) { Write-Host "privacy-check: git $($a -join ' ') が失敗した"; exit 2 }
    return @($o)
}

# --- 実行時の値 ---------------------------------------------------------------------------
$generic = @("user", "users", "admin", "administrator", "default", "public", "test", "guest", "runner", "runneradmin",
             "root", "system", "localhost", "workgroup", "vagrant", "ubuntu", "build", "agent", "github", "work", "home")
$runtime = New-Object System.Collections.ArrayList   # @{ kind; rx }
function Add-Runtime([string]$kind, [string]$v) {
    if (-not $v) { return }
    $v = $v.Trim()
    if ($v.Length -lt 3) { return }
    if ($generic -contains $v.ToLowerInvariant()) { return }
    $e = [regex]::Escape($v)
    $rxs = @("(?<![A-Za-z0-9])$e(?![A-Za-z0-9])")
    if ($v.Length -gt 8 -or $v -match '\s') {   # 8.3 の短い名前（先頭 6 字 + ~数字）
        $short = ($v -replace '\s', '').Substring(0, [Math]::Min(6, ($v -replace '\s', '').Length))
        $rxs += "(?<![A-Za-z0-9])" + [regex]::Escape($short) + "~[0-9]"
    }
    foreach ($r in $rxs) { [void]$runtime.Add(@{ kind = $kind; rx = New-Object System.Text.RegularExpressions.Regex($r, "IgnoreCase") }) }
}
Add-Runtime "runtime-username" $env:USERNAME
try { Add-Runtime "runtime-username" ([Environment]::UserName) } catch {}
Add-Runtime "runtime-computername" $env:COMPUTERNAME
try { Add-Runtime "runtime-computername" ([Environment]::MachineName) } catch {}
if ($env:USERDOMAIN -and $env:USERDOMAIN -ne $env:COMPUTERNAME) { Add-Runtime "runtime-userdomain" $env:USERDOMAIN }
foreach ($h in @($env:USERPROFILE, $HOME)) { if ($h) { Add-Runtime "runtime-profile" (Split-Path $h -Leaf) } }

# --- 形の検出 -----------------------------------------------------------------------------
$segCls = '[^\\/\s"''`<>|?*:;,()\[\]{}%$&=\u3000-\u303F\uFF00-\uFFEF]+'
$rxWin = New-Object System.Text.RegularExpressions.Regex(('(?i)[A-Za-z]:(?:\\{1,2}|/)Users(?:\\{1,2}|/)(' + $segCls + ')'))
$rxUnix = New-Object System.Text.RegularExpressions.Regex(('(?i)(?<![A-Za-z0-9_.~\-])/(?:[A-Za-z]/)?Users/(' + $segCls + ')'))
$rxMail = New-Object System.Text.RegularExpressions.Regex('(?<![A-Za-z0-9._%+\-])[A-Za-z0-9._%+\-]+@[A-Za-z0-9\-]+(?:\.[A-Za-z0-9\-]+)*\.[A-Za-z]{2,}(?![A-Za-z0-9\-])')
$shapes = @(@{ kind = "users-path"; rx = $rxWin }, @{ kind = "users-path"; rx = $rxUnix }, @{ kind = "email"; rx = $rxMail })

# --- 許可の一覧 ---------------------------------------------------------------------------
$allow = New-Object System.Collections.ArrayList   # @{ kind; path; rx }
$allowFile = Join-Path $PSScriptRoot "privacy-allow.txt"
if (Test-Path -LiteralPath $allowFile) {
    $n = 0
    foreach ($l in [System.IO.File]::ReadAllLines($allowFile, (New-Object System.Text.UTF8Encoding($false)))) {
        $n++
        if ($l.Trim() -eq "" -or $l.TrimStart().StartsWith("#")) { continue }
        $f = $l.Split("`t")
        if ($f.Count -lt 4 -or $f[3].Trim() -eq "") { Write-Host "privacy-allow.txt:$n 形が違う（種類<TAB>道<TAB>正規表現<TAB>理由。理由は必須）"; exit 2 }
        if ($f[0] -notin @("users-path", "email")) { Write-Host "privacy-allow.txt:$n 種類は users-path か email だけ（runtime-* は許可できない）"; exit 2 }
        try { $r = New-Object System.Text.RegularExpressions.Regex($f[2], "IgnoreCase") } catch { Write-Host "privacy-allow.txt:$n 正規表現が不正"; exit 2 }
        [void]$allow.Add(@{ kind = $f[0]; path = $f[1]; rx = $r })
    }
}
function Allowed([string]$kind, [string]$path, [string]$matched) {
    foreach ($a in $allow) {
        if ($a.kind -eq $kind -and $path -like $a.path -and $a.rx.IsMatch($matched)) { return $true }
    }
    return $false
}

$script:hits = New-Object System.Collections.ArrayList
function Check-Line([string]$path, [int]$no, [string]$line) {
    foreach ($r in $runtime) { if ($r.rx.IsMatch($line)) { [void]$script:hits.Add("$($r.kind) ${path}:$no") } }
    foreach ($s in $shapes) {
        foreach ($m in $s.rx.Matches($line)) {
            if (-not (Allowed $s.kind $path $m.Value)) { [void]$script:hits.Add("$($s.kind) ${path}:$no") }
        }
    }
}
function Might-Match([string]$text) {
    foreach ($r in $runtime) { if ($r.rx.IsMatch($text)) { return $true } }
    foreach ($s in $shapes) { if ($s.rx.IsMatch($text)) { return $true } }
    return $false
}

$binExt = @(".png", ".ico", ".jpg", ".jpeg", ".gif", ".bmp", ".webp", ".exe", ".dll", ".lib", ".pdb", ".obj", ".zip", ".7z", ".gz", ".woff", ".woff2", ".ttf", ".otf", ".pdf", ".icns", ".cur")

if ($Staged) {
    foreach ($p in (Get-GitLines @("diff", "--cached", "--name-only", "--diff-filter=ACMR"))) {
        if ($p -and -not $p.StartsWith("external/")) { Check-Line $p 0 $p }
    }
    $cur = ""; $no = 0
    foreach ($l in (Get-GitLines @("diff", "--cached", "-U0", "--no-color", "--no-ext-diff"))) {
        if ($l.StartsWith("+++ ")) { $cur = $l.Substring(4); if ($cur.StartsWith("b/")) { $cur = $cur.Substring(2) }; continue }
        if ($l.StartsWith("@@")) { if ($l -match '\+(\d+)') { $no = [int]$Matches[1] - 1 }; continue }
        if ($l.StartsWith("+") -and $cur -ne "/dev/null" -and -not $cur.StartsWith("external/")) {
            $no++
            Check-Line $cur $no $l.Substring(1)
        }
    }
} else {
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    foreach ($p in (Get-GitLines @("ls-files"))) {
        if (-not $p -or $p.StartsWith("external/")) { continue }
        Check-Line $p 0 $p
        if ($binExt -contains [System.IO.Path]::GetExtension($p).ToLowerInvariant()) { continue }
        $full = Join-Path $Root $p
        if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
        $b = [System.IO.File]::ReadAllBytes($full)
        $head = [Math]::Min($b.Length, 8000)
        $bin = $false
        for ($i = 0; $i -lt $head; $i++) { if ($b[$i] -eq 0) { $bin = $true; break } }
        if ($bin) { continue }
        $text = $utf8.GetString($b)
        if (-not (Might-Match $text)) { continue }
        $no = 0
        foreach ($l in ($text -split "`n")) { $no++; Check-Line $p $no $l }
    }
}

$u = @($script:hits | Select-Object -Unique)
if ($u.Count -gt 0) {
    Write-Host "FAIL privacy-check: 個人・PC の情報の疑い $($u.Count) 件（値は出さない。該当の行を <user>・<TEMP>・<repo> のような汎用の名前に直す。意図した物は scripts\privacy-allow.txt に理由つきで足す）"
    $u | Select-Object -First 200 | ForEach-Object { Write-Host "  $_" }
    exit 1
}
Write-Host "PASS privacy-check ($(if ($Staged) { 'staged' } else { 'tracked files' }))"
exit 0
