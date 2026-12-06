# nem.win の配布パッケージを作る（ビルド環境の無い PC へ入れる物。zip を展開して install.bat を流すだけ）。
#   powershell -File scripts\make-package.ps1 [-BuildDir out\pkg] [-NoBuild] [-NoZip] [-Test] [-Release]
# -Release: 配る版。今の作業ツリーでなく HEAD の clean なコピー（git worktree: out\pkg-src）から組む。exe の版に HEAD の commit が入り -dirty が付かない（付けば失敗）
# 作る物:
#   dist\nem-win-x64\          ← git に入れる（nem.exe・nem-mcp.exe・nem-agent.exe・nem-resources\scripts\*.js・nem-package.txt と、
#                                 手で書いた install.bat・install.ps1・uninstall.bat・README.txt）。この中身がそのまま展開した姿
#   dist\nem-win-x64-<版>.zip  ← 生成物（.gitignore）。dist\nem-win-x64 の中身を根にして固めたもの
# 順: [1] ビルド（build.ps1 -NoInstall -BuildDir。別の置き場なので本体の build\ を乱さない）→ [2] built-in の JS が nem.mac の pin と同じか
#     → [3] dist\nem-win-x64 へ置く → [4] 個人・PC の情報の混入検査（scripts\package-privacy-scan.ps1。検出したら失敗）
#     → [5] nem-package.txt（版・commit・SHA-256）→ [6] zip → [-Test] scripts\package-test.ps1（展開 → install → 起動 → uninstall）
# バイナリを git に入れる運用（リポジトリの肥大を抑える）: dist\ の commit は「配る版」を決めた時だけ（版ごとに溜めない）。
param(
    [string]$BuildDir = "",
    [switch]$NoBuild,
    [switch]$NoZip,
    [switch]$Test,
    [switch]$Release
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $BuildDir) { $BuildDir = Join-Path $root "out\pkg" }
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
$pkgDir = Join-Path $root "dist\nem-win-x64"
$ps = (Get-Process -Id $PID).Path
function Step([string]$m) { Write-Host "[package] $m" }
function Fail([string]$m) { Write-Host "[package] FAIL: $m"; exit 1 }
$exeNames = @("nem.exe", "nem-mcp.exe", "nem-agent.exe")

$buildScript = Join-Path $root "build.ps1"
if ($Release) {
    # 配る版は、今の作業ツリー（他の人の未コミットの変更があるかもしれない）でなく HEAD の clean なコピーから作る（git worktree。out\pkg-src）。
    # exe の版の commit が実物と一致し、-dirty が付かない。作業ツリーのコピーは使い回す（2 回目からは差分のビルドだけ）
    $head = (& git -C $root rev-parse HEAD).Trim()
    $w = Join-Path $root "out\pkg-src"
    if (-not (Test-Path -LiteralPath (Join-Path $w ".git"))) { & git -C $root worktree add --detach $w $head 2>&1 | Out-Host } else { & git -C $w checkout -q -f --detach $head 2>&1 | Out-Host }
    if ($LASTEXITCODE -ne 0) { Fail "could not prepare the clean worktree $w" }
    if (-not (Test-Path -LiteralPath (Join-Path $w "external\nem.mac\docs\spec\README.md"))) {
        & git -C $w -c protocol.file.allow=always submodule update --init --reference (Join-Path $root "external\nem.mac") 2>&1 | Out-Host
        if ($LASTEXITCODE -ne 0) { Fail "could not initialize the submodule in $w" }
    }
    $sdk = Join-Path $root "external\webview2-sdk"
    if (-not (Test-Path -LiteralPath (Join-Path $sdk "build\native\include\WebView2.h"))) { Fail "external\webview2-sdk is missing in the main tree (run install.bat once)" }
    if (-not (Test-Path -LiteralPath (Join-Path $w "external\webview2-sdk"))) { New-Item -ItemType Junction -Path (Join-Path $w "external\webview2-sdk") -Target $sdk | Out-Null }
    $buildScript = Join-Path $w "build.ps1"
    $BuildDir = Join-Path $w "build"
    Step "-Release: building HEAD $($head.Substring(0, 7)) from the clean worktree $w"
}
Step "[1/6] build ($BuildDir)"
if (-not $NoBuild) {
    & $ps -NoProfile -ExecutionPolicy Bypass -File $buildScript -NoInstall -BuildDir $BuildDir
    if ($LASTEXITCODE -ne 0) { Fail "build failed" }
}
foreach ($n in $exeNames) { if (-not (Test-Path -LiteralPath (Join-Path $BuildDir $n) -PathType Leaf)) { Fail "$n is not built under $BuildDir" } }
$builtScripts = Join-Path $BuildDir "nem-resources\scripts"
if (@(Get-ChildItem -LiteralPath $builtScripts -Filter *.js -ErrorAction SilentlyContinue).Count -eq 0) { Fail "no built-in JavaScript under $builtScripts" }

Step "[2/6] built-in JavaScript equals the pinned nem.mac blobs"
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\builtin-bytes\check.ps1") -Placed $builtScripts
if ($LASTEXITCODE -ne 0) { Fail "built-in JavaScript differs from the pin" }

Step "[3/6] place into $pkgDir"
New-Item -ItemType Directory -Force -Path $pkgDir | Out-Null
foreach ($f in @("install.bat", "install.ps1", "uninstall.bat")) { if (-not (Test-Path -LiteralPath (Join-Path $pkgDir $f))) { Fail "$f is missing in $pkgDir (it is hand-written and tracked)" } }
foreach ($n in $exeNames) { Copy-Item -LiteralPath (Join-Path $BuildDir $n) -Destination (Join-Path $pkgDir $n) -Force }
$destScripts = Join-Path $pkgDir "nem-resources\scripts"
if (Test-Path -LiteralPath $destScripts) { Remove-Item -LiteralPath (Join-Path $pkgDir "nem-resources") -Recurse -Force }
New-Item -ItemType Directory -Force -Path $destScripts | Out-Null
foreach ($f in Get-ChildItem -LiteralPath $builtScripts -Filter *.js) { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $destScripts $f.Name) }

Step "[4/6] privacy scan of the binaries and JavaScript (no user / PC name, no local absolute path)"
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "package-privacy-scan.ps1") -Dir $pkgDir -Root $root
if ($LASTEXITCODE -ne 0) { Fail "personal / PC information found in the package (see the kinds above). Nothing is zipped. Fix the build (CMakeLists /pathmap) and run again" }

Step "[5/6] nem-package.txt (version, commit, SHA-256)"
$version = (Get-Content -LiteralPath (Join-Path $root "version.txt") -TotalCount 1).Trim()
$spec = (Get-Content -LiteralPath (Join-Path $root "docs\spec\VERSION") -TotalCount 1).Trim()
$productVersion = [string](Get-Item -LiteralPath (Join-Path $pkgDir "nem.exe")).VersionInfo.ProductVersion   # 例: 0.1.67 (spec 0.1.1, abc1234, 2026-12-07 00:30)
if ($productVersion -notmatch ('^' + [regex]::Escape($version) + ' ')) { Fail "nem.exe says '$productVersion' but version.txt is $version (stale build?)" }
if ($Release -and $productVersion -match '-dirty') { Fail "-Release: the exe says -dirty ($productVersion); the tree changed during the build" }
if ($productVersion -match '-dirty') { Write-Host "[package] WARN: the exe was built from a tree with uncommitted changes ($productVersion)" }
$sha = [System.Security.Cryptography.SHA256]::Create()
function Get-Sha([string]$p) { ([BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes($p)))).Replace("-", "").ToLowerInvariant() }
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("# nem.win package (made by scripts\make-package.ps1; install.ps1 verifies every line)")
$lines.Add("# version: $version")
$lines.Add("# spec: $spec")
$lines.Add("# product: $productVersion")
$files = @($exeNames | ForEach-Object { $_ }) + @(Get-ChildItem -LiteralPath $destScripts -Filter *.js | Sort-Object Name | ForEach-Object { "nem-resources\scripts\" + $_.Name })
foreach ($rel in $files) { $lines.Add((Get-Sha (Join-Path $pkgDir $rel)) + "  " + $rel) }
[System.IO.File]::WriteAllText((Join-Path $pkgDir "nem-package.txt"), (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding $false))
Step "OK: $($files.Count) files; $productVersion"

$zip = Join-Path $root ("dist\nem-win-x64-" + $version + ".zip")
if ($NoZip) { Step "[6/6] skipped (-NoZip)" }
else {
    Step "[6/6] zip -> $zip"
    if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [System.IO.Compression.ZipFile]::Open($zip, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        # 名前順・区切りは / ・更新時刻は固定（同じ中身なら同じ zip になる）
        $fixed = New-Object DateTimeOffset(2000, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
        foreach ($f in @(Get-ChildItem -LiteralPath $pkgDir -File -Recurse | Sort-Object { $_.FullName.Substring($pkgDir.Length + 1).Replace('\', '/') } )) {
            $name = $f.FullName.Substring($pkgDir.Length + 1).Replace('\', '/')
            $entry = $z.CreateEntry($name, [System.IO.Compression.CompressionLevel]::Optimal)
            $entry.LastWriteTime = $fixed
            $in = [System.IO.File]::OpenRead($f.FullName)
            $out = $entry.Open()
            try { $in.CopyTo($out) } finally { $out.Dispose(); $in.Dispose() }
        }
    } finally { $z.Dispose() }
    Step ("OK: {0} ({1:N2} MB)" -f $zip, ((Get-Item -LiteralPath $zip).Length / 1MB))
}
if ($Test) {
    if ($NoZip) { Fail "-Test needs the zip (omit -NoZip)" }
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "package-test.ps1") -Zip $zip
    if ($LASTEXITCODE -ne 0) { Fail "package-test failed" }
}
Step "done: commit dist\nem-win-x64 only when this version is the one to hand out (do not pile up a binary per commit)"
exit 0
