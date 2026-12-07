# リポジトリ根の install.bat の「道」の決め方（ビルド環境が無い PC は、dist\nem-win-x64 の事前ビルド済みを入れる道へ）。
#   . (Join-Path $PSScriptRoot "lib\install-route.ps1")
#   Get-NemInstallRoute -Mode auto -Root <リポジトリの根>   # → Route = binary | dev と Reason（ASCII の 1 行）
# 検出は PATH の文字列・vswhere の置き場・根を引数で受ける（既定は今の環境）。試験は偽の置き場を渡して分岐を確かめる（製品側に試験用の分岐は無い）。
# 道 dev の条件（全部要る）: MSVC（cl.exe が PATH にある、または vswhere が C++ ツールの入った VS を返す）・CMake（PATH か VS 同梱）・git（PATH）・
#   根が git のリポジトリ（.git がある。Download ZIP や git archive の木には無い）。1 つでも欠ければ道 binary（ビルドも submodule 取得も要らない）。
function Find-NemTool([string]$Name, [string]$PathList) {
    foreach ($d in @($PathList -split ';')) {
        if (-not $d) { continue }
        try { if (Test-Path -LiteralPath (Join-Path $d.Trim('"') $Name) -PathType Leaf) { return $true } } catch { }
    }
    return $false
}
function Get-NemBuildEnv {
    param([string]$Root, [string]$PathList = $env:PATH, [string]$VsWhere = "")
    if (-not $VsWhere) {
        $pf86 = ${env:ProgramFiles(x86)}
        if ($pf86) { $VsWhere = Join-Path $pf86 "Microsoft Visual Studio\Installer\vswhere.exe" }
    }
    $vsInstall = ""
    if ($VsWhere -and (Test-Path -LiteralPath $VsWhere -PathType Leaf)) {
        try {
            $out = @(& $VsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null)
            if ($out.Count -gt 0 -and $out[0] -and (Test-Path -LiteralPath (Join-Path ([string]$out[0]) "Common7\Tools\VsDevCmd.bat"))) { $vsInstall = [string]$out[0] }
        } catch { }
    }
    $msvc = (Find-NemTool "cl.exe" $PathList) -or ($vsInstall -ne "")
    $cmake = (Find-NemTool "cmake.exe" $PathList)
    if (-not $cmake -and $vsInstall) { $cmake = Test-Path -LiteralPath (Join-Path $vsInstall "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe") -PathType Leaf }
    $git = (Find-NemTool "git.exe" $PathList)
    $repo = [bool]($Root -and (Test-Path -LiteralPath (Join-Path $Root ".git")))
    $missing = @()
    if (-not $msvc) { $missing += "MSVC" }
    if (-not $cmake) { $missing += "CMake" }
    if (-not $git) { $missing += "git" }
    if (-not $repo) { $missing += "git repository" }
    [pscustomobject]@{ Msvc = [bool]$msvc; Cmake = [bool]$cmake; Git = [bool]$git; Repo = $repo; Missing = $missing }
}
function Get-NemInstallRoute {
    param([ValidateSet("auto", "binary", "dev")][string]$Mode = "auto", [string]$Root, [string]$PathList = $env:PATH, [string]$VsWhere = "")
    if ($Mode -eq "binary") { return [pscustomobject]@{ Route = "binary"; Reason = "requested with -Binary"; Missing = @() } }
    $e = Get-NemBuildEnv -Root $Root -PathList $PathList -VsWhere $VsWhere
    if ($Mode -eq "dev") { return [pscustomobject]@{ Route = "dev"; Reason = "requested with -Dev"; Missing = $e.Missing } }
    if ($e.Missing.Count -eq 0) { return [pscustomobject]@{ Route = "dev"; Reason = "MSVC, CMake and git found"; Missing = @() } }
    [pscustomobject]@{ Route = "binary"; Reason = "no build environment here, missing: $($e.Missing -join ', '); installing the prebuilt package"; Missing = $e.Missing }
}
