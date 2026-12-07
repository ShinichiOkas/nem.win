# リポジトリ根の install.bat の「道」の試験: ビルド環境が無い PC（git・VS・CMake・.git が無い。Download ZIP / git archive の木）でも、
# 根の install.bat だけで dist\nem-win-x64 の事前ビルド済みが入ること、道の自動選択がビルド環境の有無で分かれることを確かめる。regress.ps1 から呼ばれる。単独でも走る:
#   powershell -File tests\install-route\run.ps1
# 隔離: 木・置き先は %TEMP%\nem-install-route-<pid>（git のリポジトリの外）の下。本物の置き先・利用者の PATH（-NoPath）・スタートメニュー（-NoShortcut）・レジストリ（NEM_NO_SHELL_REGISTER）・稼働中の nem には触れない。
# 製品側に試験用の分岐は無い: 検出は PATH の文字列・vswhere の置き場・根を引数で受ける関数（scripts\lib\install-route.ps1）に偽の置き場を渡す。
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $root "scripts\lib\install-route.ps1")
$ps = (Get-Process -Id $PID).Path
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-install-route-" + $PID)
$failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "ok   $name" } else { Write-Host "FAIL $name $detail"; $script:failed++ }
}
function Invoke-Native([string]$exe, [string]$arguments) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo $exe, $arguments
    $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true; $psi.UseShellExecute = $false
    $p = [System.Diagnostics.Process]::Start($psi)
    $so = $p.StandardOutput.ReadToEndAsync(); $se = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit(600000)) { $p.Kill(); return @{ code = -1; out = "timeout" } }
    return @{ code = $p.ExitCode; out = ($so.Result + $se.Result) }
}
$saved = @{}
$envs = @{ "NEM_NO_SHELL_REGISTER" = "1"; "AGENT_INSTALL_DIR" = $null }
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
try {
    New-Item -ItemType Directory -Force -Path $work | Out-Null

    # ---- 1. 道の自動選択（偽の PATH・偽の根）
    $bin = Join-Path $work "fakebin"
    New-Item -ItemType Directory -Force -Path $bin | Out-Null
    foreach ($n in "cl.exe", "cmake.exe", "git.exe") { Set-Content -LiteralPath (Join-Path $bin $n) -Value "x" }
    $repo = Join-Path $work "repo"
    New-Item -ItemType Directory -Force -Path (Join-Path $repo ".git") | Out-Null
    $zipTree = Join-Path $work "ziptree"   # .git が無い木
    New-Item -ItemType Directory -Force -Path $zipTree | Out-Null
    $noVs = Join-Path $work "no-vswhere.exe"   # 無い vswhere
    $emptyBin = Join-Path $work "emptybin"
    New-Item -ItemType Directory -Force -Path $emptyBin | Out-Null

    $r = Get-NemInstallRoute -Mode auto -Root $repo -PathList $bin -VsWhere $noVs
    Check "auto: MSVC・CMake・git・.git が揃えば dev" ($r.Route -eq "dev") ($r | Out-String)
    foreach ($drop in "cl.exe", "cmake.exe", "git.exe") {
        $d = Join-Path $work ("without-" + $drop)
        New-Item -ItemType Directory -Force -Path $d | Out-Null
        foreach ($n in "cl.exe", "cmake.exe", "git.exe") { if ($n -ne $drop) { Set-Content -LiteralPath (Join-Path $d $n) -Value "x" } }
        $r = Get-NemInstallRoute -Mode auto -Root $repo -PathList $d -VsWhere $noVs
        Check "auto: $drop が無ければ binary（Missing に出る）" (($r.Route -eq "binary") -and ($r.Missing.Count -eq 1)) ($r | Out-String)
    }
    $r = Get-NemInstallRoute -Mode auto -Root $zipTree -PathList $bin -VsWhere $noVs
    Check "auto: 道具が揃っても .git が無い木（Download ZIP）は binary" (($r.Route -eq "binary") -and ($r.Missing -contains "git repository")) ($r | Out-String)
    $r = Get-NemInstallRoute -Mode auto -Root $zipTree -PathList $emptyBin -VsWhere $noVs
    Check "auto: 何も無い PC は binary（4 つとも Missing）" (($r.Route -eq "binary") -and ($r.Missing.Count -eq 4)) ($r | Out-String)
    $r = Get-NemInstallRoute -Mode binary -Root $repo -PathList $bin -VsWhere $noVs
    Check "-Binary: 道具が揃っていても binary" ($r.Route -eq "binary") ($r | Out-String)
    $r = Get-NemInstallRoute -Mode dev -Root $zipTree -PathList $emptyBin -VsWhere $noVs
    Check "-Dev: 道具が無くても dev を指定できる（後段が足りない物を致命で言う）" (($r.Route -eq "dev") -and ($r.Missing.Count -eq 4)) ($r | Out-String)

    # 入口（batch が読む 2 行だけを出す）
    $o = Invoke-Native $ps "-NoProfile -ExecutionPolicy Bypass -File `"$(Join-Path $root 'scripts\install-route.ps1')`" -Mode binary"
    Check "install-route.ps1: ROUTE=binary と REASON= の 2 行" (($o.code -eq 0) -and ($o.out -match '(?m)^ROUTE=binary\r?$') -and ($o.out -match '(?m)^REASON=.+') -and (@($o.out -split "`n" | Where-Object { $_.Trim() }).Count -eq 2)) $o.out

    # ---- 2. Download ZIP 相当の木（.git・submodule・external が無い。配る物だけ）で、根の install.bat だけで入る
    $tree = Join-Path $work "tree"
    New-Item -ItemType Directory -Force -Path (Join-Path $tree "scripts\lib") | Out-Null
    Copy-Item -LiteralPath (Join-Path $root "install.bat") -Destination $tree
    Copy-Item -LiteralPath (Join-Path $root "scripts\install-route.ps1") -Destination (Join-Path $tree "scripts")
    Copy-Item -LiteralPath (Join-Path $root "scripts\lib\install-route.ps1") -Destination (Join-Path $tree "scripts\lib")
    Copy-Item -LiteralPath (Join-Path $root "dist\nem-win-x64") -Destination (Join-Path $tree "dist\nem-win-x64") -Recurse
    Check "木に .git・external・build が無い（ビルド環境の無い PC の再現）" (-not (Test-Path (Join-Path $tree ".git")) -and -not (Test-Path (Join-Path $tree "external")))
    $inst = Join-Path $work "a b\bin"   # 空白を含む置き先
    $bat = Join-Path $tree "install.bat"
    $o = Invoke-Native "$env:SystemRoot\System32\cmd.exe" "/c `"`"$bat`" -InstallDir `"$inst`" -NoPath -NoShortcut`""
    Write-Host $o.out
    Check "install.bat（引数なしの道: 自動）: exit 0" ($o.code -eq 0) $o.out
    Check "自動で binary の道（[1/3] の行で言う）" ($o.out -match '\[1/3\] install route: binary - no build environment here') $o.out
    Check "[2/3] [3/3] が出る・成功の行" (($o.out -match '\[2/3\]') -and ($o.out -match '\[3/3\]') -and ($o.out -match 'OK: nem is installed from the prebuilt package')) $o.out
    foreach ($n in "nem.exe", "nem-mcp.exe", "nem-agent.exe") { Check "$n が置かれた" (Test-Path -LiteralPath (Join-Path $inst $n)) }
    $js = @(Get-ChildItem -LiteralPath (Join-Path $inst "nem-resources\scripts") -Filter *.js -ErrorAction SilentlyContinue)
    Check "built-in JS が置かれた（$($js.Count) 本）" ($js.Count -gt 0)
    $expected = (Get-Content -LiteralPath (Join-Path $root "version.txt") -TotalCount 1).Trim()
    $v = Invoke-Native (Join-Path $inst "nem.exe") "--version"
    Check "nem.exe --version が出る（版は dist の物。version.txt は $expected。配る版が古ければ make-package -Release）" (($v.code -eq 0) -and ($v.out -match '^nem \d+\.\d+\.\d+ \(spec ')) $v.out
    $h = Invoke-Native (Join-Path $inst "nem.exe") "--help"
    Check "nem.exe --help が出る" (($h.code -eq 0) -and ($h.out -match '使い方: nem')) $h.out

    # ---- 3. 再実行が安全・-Binary 明示・展開直後の「インターネットから取得」の印を外す
    $o = Invoke-Native "$env:SystemRoot\System32\cmd.exe" "/c `"`"$bat`" --binary -InstallDir `"$inst`" -NoPath -NoShortcut`""
    Check "再実行（--binary 明示）: exit 0・route は requested" (($o.code -eq 0) -and ($o.out -match 'install route: binary - requested with -Binary')) $o.out
    $v2 = Invoke-Native (Join-Path $inst "nem.exe") "--version"
    Check "再実行の後も nem.exe --version が出る" (($v2.code -eq 0) -and ($v2.out -eq $v.out)) $v2.out

    # ---- 4. 取り除く（パッケージ側の uninstall.bat）
    $un = Join-Path $tree "dist\nem-win-x64\uninstall.bat"
    $o = Invoke-Native "$env:SystemRoot\System32\cmd.exe" "/c `"`"$un`" -InstallDir `"$inst`"`""
    Check "uninstall.bat: exit 0" ($o.code -eq 0) $o.out
    Check "uninstall: exe と nem-resources が消えた" (-not (Test-Path -LiteralPath (Join-Path $inst "nem.exe")) -and -not (Test-Path -LiteralPath (Join-Path $inst "nem-resources"))) $o.out

    # ---- 5. 配る物が欠けた木は、分かる文言で致命（exit 1）
    $broken = Join-Path $work "broken"
    New-Item -ItemType Directory -Force -Path (Join-Path $broken "scripts\lib") | Out-Null
    Copy-Item -LiteralPath (Join-Path $root "install.bat") -Destination $broken
    Copy-Item -LiteralPath (Join-Path $root "scripts\install-route.ps1") -Destination (Join-Path $broken "scripts")
    Copy-Item -LiteralPath (Join-Path $root "scripts\lib\install-route.ps1") -Destination (Join-Path $broken "scripts\lib")
    $o = Invoke-Native "$env:SystemRoot\System32\cmd.exe" "/c `"`"$(Join-Path $broken 'install.bat')`" -Binary -InstallDir `"$inst`" -NoPath -NoShortcut`""
    Check "dist が無い木: exit 1・prebuilt package is missing" (($o.code -eq 1) -and ($o.out -match 'prebuilt package is missing') -and -not (Test-Path -LiteralPath (Join-Path $inst "nem.exe"))) $o.out

    # ---- 6. -Dev をビルド環境の無い木（.git が無い）で指定したら、何も始めず 1 行の理由で exit 1（git が無い PC でも同じ）
    $o = Invoke-Native "$env:SystemRoot\System32\cmd.exe" "/c `"`"$bat`" -Dev -InstallDir `"$inst`" -NoPath -NoShortcut`""
    Check "-Dev を .git の無い木で: exit 1・git が無い／git checkout ではないと言う・何も置かない" (($o.code -eq 1) -and ($o.out -match 'FAIL: (git not found|this folder is not a git checkout)') -and -not (Test-Path -LiteralPath (Join-Path $inst "nem.exe"))) $o.out
} finally {
    foreach ($k in $envs.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    try { . (Join-Path $root "scripts\lib\remove-nem-tree.ps1"); if (Test-Path -LiteralPath $work) { Remove-NemTree $work | Out-Null } } catch { Write-Host "WARN: cleanup $work : $($_.Exception.Message)" }
}
if ($failed) { Write-Host "FAIL: $failed"; exit 1 }
Write-Host "OK: install-route"
exit 0
