# 配布物（バイナリ・JS）に個人・PC の情報が入っていないことを、バイト列の文字列検索で確かめる（公開リポジトリのため。make-package.ps1 が走らせる）。
#   powershell -File scripts\package-privacy-scan.ps1 -Dir dist\nem-win-x64 [-Root <ソースの根>]
# 検出（ASCII/UTF-8 と UTF-16LE の両方で探す）:
#   runtime-*   実行時に取った値（ユーザー名・コンピューター名・git の user.email（user.name は公開の GitHub 名と同じで、リポジトリの URL に入るので対象外）・ホームフォルダーの名前）。実値は出力しない
#   root-path   ソースの根の絶対パス（__FILE__・source_location・PDB の道に焼かれる）。CMakeLists.txt の /pathmap で消す
#   users-path  <ドライブ>:\Users\<名前>\ の形（<user> など汎用の名前は許す）
#   pdb-path    .pdb への道（ドライブ文字つき）
# 出力は「種類 ファイル」だけ（一致した値は出さない）。終了コード 0=合格・1=検出あり・2=設定の誤り
param([Parameter(Mandatory = $true)][string]$Dir, [string]$Root = "")
$ErrorActionPreference = "Stop"
if (-not $Root) { $Root = Split-Path $PSScriptRoot -Parent }
if (-not (Test-Path -LiteralPath $Dir -PathType Container)) { Write-Host "package-privacy-scan: not a folder: $Dir"; exit 2 }
$Dir = (Resolve-Path -LiteralPath $Dir).Path

$generic = @("user", "users", "admin", "administrator", "default", "public", "test", "guest", "runner", "runneradmin",
             "root", "system", "localhost", "workgroup", "vagrant", "ubuntu", "build", "agent", "github", "work", "home")
$needles = New-Object System.Collections.ArrayList   # @{ kind; text; word }
function Add-Needle([string]$kind, [string]$text, [bool]$word) {
    if (-not $text) { return }
    $text = $text.Trim()
    if ($text.Length -lt 3) { return }
    if ($word -and ($generic -contains $text.ToLowerInvariant())) { return }
    [void]$needles.Add(@{ kind = $kind; text = $text; word = $word })
}
Add-Needle "runtime-username" $env:USERNAME $true
try { Add-Needle "runtime-username" ([Environment]::UserName) $true } catch {}
Add-Needle "runtime-computername" $env:COMPUTERNAME $true
try { Add-Needle "runtime-computername" ([Environment]::MachineName) $true } catch {}
if ($env:USERPROFILE) { Add-Needle "runtime-homedir" (Split-Path $env:USERPROFILE -Leaf) $true }
$old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
try {
    $ge = (& git -C $Root config user.email 2>$null)
} finally { $ErrorActionPreference = $old }
if ($ge) { Add-Needle "runtime-gitemail" ([string]$ge) $false }
# ソースの根（両方の区切り・8.3 でない形）。親の「S:\work」のような上位も、根そのものが入っていれば検出できる
$rootFull = (Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')
Add-Needle "root-path" $rootFull $false
Add-Needle "root-path" ($rootFull -replace '\\', '/') $false
if ($env:USERPROFILE) { Add-Needle "runtime-homepath" $env:USERPROFILE $false; Add-Needle "runtime-homepath" ($env:USERPROFILE -replace '\\', '/') $false }
$patterns = @(
    @{ kind = "users-path"; rx = New-Object System.Text.RegularExpressions.Regex('[A-Za-z]:[\\/]Users[\\/](?!<|%|\{|\$|Public|Default|All Users|user[\\/]|User[\\/])[^\\/\s"''<>|*?]{2,}[\\/]', "IgnoreCase") },
    @{ kind = "pdb-path"; rx = New-Object System.Text.RegularExpressions.Regex('[A-Za-z]:[\\/][^\r\n"<>|*?]{1,200}\.pdb', "IgnoreCase") }
)

$latin = [System.Text.Encoding]::GetEncoding(28591)   # 1 バイト = 1 文字（ASCII・UTF-8 のバイトを素通し）
$hits = 0
function Test-Word([string]$s, [int]$i, [int]$len) {
    $before = if ($i -gt 0) { $s[$i - 1] } else { ' ' }
    $after = if ($i + $len -lt $s.Length) { $s[$i + $len] } else { ' ' }
    return -not ([char]::IsLetterOrDigit($before) -or [char]::IsLetterOrDigit($after))
}
foreach ($f in Get-ChildItem -LiteralPath $Dir -File -Recurse) {
    $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
    $views = @(
        $latin.GetString($bytes),
        [System.Text.Encoding]::Unicode.GetString($bytes),                                        # UTF-16LE（偶数始まり）
        [System.Text.Encoding]::Unicode.GetString($bytes, 1, $bytes.Length - 1 - (($bytes.Length - 1) % 2))   # UTF-16LE（奇数始まり）
    )
    $rel = $f.FullName.Substring($Dir.Length).TrimStart('\')
    $kinds = @{}
    foreach ($v in $views) {
        foreach ($n in $needles) {
            $from = 0
            while ($true) {
                $i = $v.IndexOf($n.text, $from, [StringComparison]::OrdinalIgnoreCase)
                if ($i -lt 0) { break }
                if (-not $n.word -or (Test-Word $v $i $n.text.Length)) { $kinds[$n.kind] = $true; break }
                $from = $i + 1
            }
        }
        foreach ($p in $patterns) { if ($p.rx.IsMatch($v)) { $kinds[$p.kind] = $true } }
    }
    foreach ($k in ($kinds.Keys | Sort-Object)) { Write-Host "$k $rel"; $hits++ }
}
if ($hits) { Write-Host "package-privacy-scan: FAIL ($hits finding(s)); values are not printed"; exit 1 }
Write-Host "package-privacy-scan: OK ($Dir)"
exit 0
