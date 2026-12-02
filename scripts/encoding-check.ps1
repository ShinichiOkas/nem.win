# ファイルの文字コードの約束を確かめる（再発防止。AD-1 段 3・4 の直しで regress.ps1 の BOM が黙って落ちた）。
#   powershell -File scripts\encoding-check.ps1 [-Root <リポジトリ>]
# 約束（CLAUDE.md「作業の約束」）: .ps1 は UTF-8 BOM 付き（Windows PowerShell 5.1 が BOM 無しの日本語コメントを誤って読み構文エラーになる）。
#   .bat は ASCII・CRLF。そのほかのテキストは UTF-8（BOM 無し）。docs\spec\（nem.mac の写し）は UTF-8 の正しさだけ見る。
# 追跡中のファイル（git ls-files。external\ のサブモジュールは含まない）を走査する。速い（数秒）。
# 出力は「種類 道」だけ。終了コード 0=合格・1=違反あり・2=設定の誤り
param([string]$Root = "")
$ErrorActionPreference = "Stop"
if (-not $Root) { $Root = Split-Path $PSScriptRoot -Parent }
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$old = $ErrorActionPreference; $ErrorActionPreference = "Continue"
try { $files = @(& git -C $Root -c core.quotepath=off ls-files 2>$null) } finally { $ErrorActionPreference = $old }
if ($LASTEXITCODE -ne 0 -or $files.Count -eq 0) { Write-Host "encoding-check: git ls-files が失敗した"; exit 2 }

$binaryExt = @(".png", ".ico", ".jpg", ".jpeg", ".gif", ".exe", ".dll", ".lib", ".bin", ".zip", ".woff", ".woff2", ".ttf", ".otf", ".pdf")
$strict = New-Object System.Text.UTF8Encoding($false, $true)
$bad = New-Object System.Collections.ArrayList
foreach ($rel in $files) {
    $ext = [System.IO.Path]::GetExtension($rel).ToLowerInvariant()
    if ($binaryExt -contains $ext) { continue }
    $path = Join-Path $Root $rel
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { continue }   # サブモジュールの入口・消えた物
    $b = [System.IO.File]::ReadAllBytes($path)
    if ($b.Length -eq 0) { continue }
    if ([Array]::IndexOf($b, [byte]0) -ge 0) { continue }                  # NUL を含む＝テキストでない
    $bom = ($b.Length -ge 3 -and $b[0] -eq 0xEF -and $b[1] -eq 0xBB -and $b[2] -eq 0xBF)
    $spec = $rel.StartsWith("docs/spec/")
    if ($ext -eq ".ps1") {
        if (-not $bom) { [void]$bad.Add("ps1-no-bom $rel"); continue }
    } elseif ($ext -eq ".bat" -or $ext -eq ".cmd") {
        if ([Array]::Exists($b, [Predicate[byte]]{ param($x) $x -gt 127 })) { [void]$bad.Add("bat-not-ascii $rel"); continue }
        $s = [System.Text.Encoding]::ASCII.GetString($b)
        if ($s -match "(?<!\r)\n") { [void]$bad.Add("bat-not-crlf $rel"); continue }
    } elseif ($bom -and -not $spec) {
        [void]$bad.Add("bom $rel"); continue
    }
    try { [void]$strict.GetString($b) } catch { [void]$bad.Add("not-utf8 $rel") }
}
if ($bad.Count) {
    foreach ($l in $bad) { Write-Host "encoding-check: $l" }
    Write-Host "encoding-check: FAIL $($bad.Count) 件（.ps1 は UTF-8 BOM 付き・.bat は ASCII+CRLF・ほかは UTF-8。BOM を足す／外すだけで直る）"
    exit 1
}
Write-Host "encoding-check: OK（追跡 $($files.Count) 件）"
exit 0
