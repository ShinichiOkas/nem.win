# nem.win のビルドと配置（PowerShell のみ。bash は使わない）
#   CMake configure + build（Release, x64, build/）→ nem.exe を PATH 上の置き先へコピー
# 置き先の決め方（CLAUDE.md の規則）:
#   1. -InstallDir <パス>
#   2. 環境変数 AGENT_INSTALL_DIR
#   3. 既定 $env:USERPROFILE\.local\bin
# ツールチェーン（W-1）: 既定は MSVC（本線・配布用）。-Toolchain Clang は AI の確かめ用の代替経路
#   -ClangRoot <llvm-mingw の bin の親>（環境変数 NEM_CLANG_ROOT でも可）。cmake が無ければ失敗にする（直接コンパイルはしない）
param(
    [string]$InstallDir = "",
    [string]$Config = "Release",
    [switch]$NoInstall,
    [ValidateSet("MSVC", "Clang")]
    [string]$Toolchain = "MSVC",
    [string]$ClangRoot = ""
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

function Step([string]$msg) { Write-Host "[build] $msg" }

if ([string]::IsNullOrEmpty($InstallDir)) {
    if (-not [string]::IsNullOrEmpty($env:AGENT_INSTALL_DIR)) {
        $InstallDir = $env:AGENT_INSTALL_DIR
    } else {
        $InstallDir = Join-Path $env:USERPROFILE ".local\bin"
    }
}

$buildDir = Join-Path $PSScriptRoot "build"

# cmake 自体が無ければ失敗（cmake 無しの直接コンパイルはしない）。環境変数 NEM_CMAKE で exe を指定できる
$cmake = $null
if (-not [string]::IsNullOrEmpty($env:NEM_CMAKE) -and (Test-Path -LiteralPath $env:NEM_CMAKE)) {
    $cmake = $env:NEM_CMAKE
} else {
    $c = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($c) { $cmake = $c.Source }
}
if (-not $cmake) {
    Write-Host "[build] FAIL: cmake.exe not found. install: winget install Kitware.CMake  (or unzip cmake-*-windows-x86_64.zip to a user dir and set NEM_CMAKE=<...>\bin\cmake.exe)"
    exit 1
}

Step "configure (CMake, $Config, x64, toolchain=$Toolchain) -> $buildDir"
$gen = @()
$compilers = @()
if ($Toolchain -eq "Clang") {
    # llvm-mingw（clang++）。-ClangRoot > NEM_CLANG_ROOT > PATH 上の clang++
    if ([string]::IsNullOrEmpty($ClangRoot) -and -not [string]::IsNullOrEmpty($env:NEM_CLANG_ROOT)) { $ClangRoot = $env:NEM_CLANG_ROOT }
    $clangBin = ""
    if (-not [string]::IsNullOrEmpty($ClangRoot)) {
        $clangBin = Join-Path $ClangRoot "bin"
        if (-not (Test-Path -LiteralPath (Join-Path $clangBin "clang++.exe"))) {
            Write-Host "[build] FAIL: clang++.exe not found under $clangBin (-ClangRoot / NEM_CLANG_ROOT = llvm-mingw root, the parent of bin)"
            exit 1
        }
        $env:PATH = "$clangBin;$env:PATH"
    } elseif (-not (Get-Command clang++.exe -ErrorAction SilentlyContinue)) {
        Write-Host "[build] FAIL: clang++.exe not on PATH. pass -ClangRoot <llvm-mingw root> or set NEM_CLANG_ROOT"
        exit 1
    }
    # project(nem LANGUAGES CXX) なので C コンパイラは渡さない（渡すと「使われない変数」の警告になる）
    $cxx = (Get-Command clang++.exe).Source
    $compilers = @("-DCMAKE_CXX_COMPILER=$cxx")
    if (Get-Command ninja.exe -ErrorAction SilentlyContinue) {
        $gen = @("-G", "Ninja", "-DCMAKE_BUILD_TYPE=$Config")
    } else {
        $make = Get-Command mingw32-make.exe -ErrorAction SilentlyContinue
        if (-not $make) { Write-Host "[build] FAIL: neither ninja.exe nor mingw32-make.exe found (llvm-mingw ships mingw32-make under bin)"; exit 1 }
        $gen = @("-G", "MinGW Makefiles", "-DCMAKE_BUILD_TYPE=$Config", "-DCMAKE_MAKE_PROGRAM=$($make.Source)")
    }
} else {
    # MSVC（本線）: Ninja があればそれ、無ければ Visual Studio のジェネレータ
    if (Get-Command ninja.exe -ErrorAction SilentlyContinue) {
        $gen = @("-G", "Ninja", "-DCMAKE_BUILD_TYPE=$Config")
    } else {
        $gen = @("-G", "Visual Studio 17 2022", "-A", "x64")
    }
}
& $cmake -S $PSScriptRoot -B $buildDir @gen @compilers
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: cmake configure"; exit 1 }

Step "build ($Config)"
& $cmake --build $buildDir --config $Config --parallel
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: cmake build"; exit 1 }

# 出力の場所はジェネレータで変わる（Ninja: build/、VS: build/Release/）
function Find-Exe([string]$name) {
    $cands = @((Join-Path $buildDir "$Config\$name"), (Join-Path $buildDir $name))
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { return $c } }
    return $null
}

$nem = Find-Exe "nem.exe"
$selftest = Find-Exe "nem-selftest.exe"
if (-not $nem) { Write-Host "[build] FAIL: nem.exe not found under $buildDir"; exit 1 }
if (-not $selftest) { Write-Host "[build] FAIL: nem-selftest.exe not found under $buildDir"; exit 1 }

Step "selftest: $selftest"
& $selftest
if ($LASTEXITCODE -ne 0) { Write-Host "[build] FAIL: nem-selftest exit=$LASTEXITCODE"; exit 1 }

if ($NoInstall) { Step "skip install (-NoInstall)"; exit 0 }

Step "install nem.exe -> $InstallDir"
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$dest = Join-Path $InstallDir "nem.exe"
try {
    Copy-Item -LiteralPath $nem -Destination $dest -Force
} catch {
    # 稼働中の nem.exe が掴んでいるときは殺さない（師匠が作業中かもしれない）。失敗として報告する
    Write-Host "[build] FAIL: could not copy to $dest (is nem.exe running?) : $($_.Exception.Message)"
    exit 1
}
Step "OK: $dest"
exit 0
