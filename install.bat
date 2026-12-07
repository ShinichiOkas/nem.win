@echo off
REM nem.win install. Run after clone / Download ZIP, and after every git pull. ASCII / CRLF.
REM Two routes (chosen automatically; -Binary / -Dev force one):
REM   binary: no build environment (no MSVC / CMake / git, or no .git folder such as a Download ZIP).
REM           Installs the prebuilt package under dist\nem-win-x64 (no build, no submodule, no network needed).
REM   dev:    MSVC + CMake + git found. Sets up the development environment, builds, installs.
REM Installs nem.exe, nem-mcp.exe, nem-agent.exe and nem-resources (replaces a previously installed nem in the same folder).
REM Other arguments are passed to install.ps1 (e.g. install.bat -InstallDir D:\tools -NoShortcut). -NoPath is for the binary route.
REM Install dir: 1. -InstallDir  2. AGENT_INSTALL_DIR  3. %%USERPROFILE%%\.local\bin
setlocal
cd /d "%~dp0"
REM WebView2 SDK (NuGet Microsoft.Web.WebView2), dev route only. Pinned version; bump here when needed.
set WV2_VER=1.0.4370.26
set WV2_DIR=external\webview2-sdk

REM ---- arguments: -Binary / -Dev (also --binary / --dev) choose the route; the rest goes to install.ps1
set "MODE=auto"
set "PASS="
:args
if "%~1"=="" goto :args_done
if /i "%~1"=="-Binary" set "MODE=binary" & shift & goto :args
if /i "%~1"=="--binary" set "MODE=binary" & shift & goto :args
if /i "%~1"=="-Dev" set "MODE=dev" & shift & goto :args
if /i "%~1"=="--dev" set "MODE=dev" & shift & goto :args
set "PASS=%PASS% "%~1""
shift
goto :args
:args_done

set "ROUTE="
set "REASON="
for /f "usebackq tokens=1,* delims==" %%a in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install-route.ps1" -Mode %MODE%`) do set "%%a=%%b"
if /i "%ROUTE%"=="binary" goto :route_binary
if /i "%ROUTE%"=="dev" goto :route_dev
echo FAIL: could not decide the install route (scripts\install-route.ps1 failed)
exit /b 1

REM ================= binary route: prebuilt package =================
:route_binary
set N=3
echo [1/%N%] install route: binary - %REASON%
set "PKG=%~dp0dist\nem-win-x64"
if not exist "%PKG%\install.ps1" goto :fail_no_pkg
if not exist "%PKG%\nem-package.txt" goto :fail_no_pkg
if not exist "%PKG%\nem.exe" goto :fail_no_pkg
echo [2/%N%] unblocking the files (a Download ZIP is marked as untrusted by Windows)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%PKG%' -Recurse -File | Unblock-File -ErrorAction SilentlyContinue"
echo [3/%N%] dist\nem-win-x64\install.ps1 (verifies SHA-256, installs, adds PATH and the start menu shortcut)
powershell -NoProfile -ExecutionPolicy Bypass -File "%PKG%\install.ps1" %PASS%
if errorlevel 1 goto :fail_pkg_install
echo OK: nem is installed from the prebuilt package (no build was needed).
exit /b 0

REM ================= dev route: build environment =================
:route_dev
set N=6
echo [1/%N%] install route: dev - %REASON%
REM fail fast with a clear reason (-Dev on a PC without git, or on a folder without .git such as a Download ZIP)
where git.exe >nul 2>&1
if errorlevel 1 goto :fail_no_git
if not exist "%~dp0.git" goto :fail_no_repo

echo [2/%N%] cleaning leftovers (*.deleteme, ~*)
del /q "*.deleteme" >nul 2>&1
for /f "delims=" %%f in ('dir /b /a-d "~*" 2^>nul') do del /q "%%f" >nul 2>&1

echo [3/%N%] git submodule update --init --recursive
git submodule update --init --recursive
if errorlevel 1 goto :fail_submodule
if not exist "external\nem.mac\docs\spec\README.md" goto :fail_submodule_empty
REM nem.mac keeps its built-in JavaScript under Resources\scripts (since pin 935f011; it was Resources\modes before); nem.win installs it as nem-resources\scripts.
if not exist "external\nem.mac\Resources\scripts\*.js" goto :fail_submodule_empty
REM docs\spec is a byte-exact mirror of nem.mac docs/spec (see docs\spec\SYNCED-FROM-NEM-MAC.txt). Sync it from the pinned submodule commit.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\sync-spec.ps1"
if errorlevel 1 goto :fail_spec
REM pre-commit hook: refuses a commit whose submodule pin and docs\spec disagree.
git config core.hooksPath scripts/hooks
if errorlevel 1 goto :fail_hooks

echo [4/%N%] WebView2 SDK %WV2_VER% (NuGet Microsoft.Web.WebView2 into %WV2_DIR%, required: nem needs it to run JavaScript)
REM Windows SDK does not ship WebView2.h; fetch the .nupkg (zip) from nuget.org and expand it.
REM Only the header and the static loader are used (W-2). No DLL is distributed.
if exist "%WV2_DIR%\build\native\include\WebView2.h" if exist "%WV2_DIR%\build\native\x64\WebView2LoaderStatic.lib" goto :have_wv2
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12;" ^
  "$v='%WV2_VER%'; $dir='%WV2_DIR%';" ^
  "$zip=Join-Path $env:TEMP ('microsoft.web.webview2.'+$v+'.zip');" ^
  "Invoke-WebRequest -Uri ('https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/'+$v+'/microsoft.web.webview2.'+$v+'.nupkg') -OutFile $zip -UseBasicParsing;" ^
  "if (Test-Path $dir) { . (Join-Path '%~dp0' 'scripts\lib\remove-nem-tree.ps1'); Remove-NemTree $dir -Throw };" ^
  "Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory($zip,$dir);" ^
  "Remove-Item $zip -Force"
if errorlevel 1 goto :fail_wv2
if not exist "%WV2_DIR%\build\native\include\WebView2.h" goto :fail_wv2
if not exist "%WV2_DIR%\build\native\x64\WebView2LoaderStatic.lib" goto :fail_wv2
:have_wv2

echo [5/%N%] checking MSVC (cl.exe) and cmake
where cl.exe >nul 2>&1
if not errorlevel 1 goto :have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :fail_no_vs
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL goto :fail_no_vs
if not exist "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" goto :fail_no_vs
REM VsDevCmd.bat looks for vswhere.exe on PATH and prints "not recognized" without this.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo >nul
where cl.exe >nul 2>&1
if errorlevel 1 goto :fail_no_vs
:have_cl
where cmake.exe >nul 2>&1
if not errorlevel 1 goto :have_cmake
if defined VSINSTALL set "PATH=%VSINSTALL%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where cmake.exe >nul 2>&1
if errorlevel 1 goto :fail_no_cmake
:have_cmake
cmake --version | findstr /i version

echo [6/%N%] install.ps1 (running-nem check, selftest, build, install nem and bundled JavaScript, check the installed files)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %PASS%
if errorlevel 1 goto :fail_build
echo OK: nem is built, installed and checked.
exit /b 0

:fail_no_pkg
echo FAIL: the prebuilt package is missing (dist\nem-win-x64\install.ps1, nem-package.txt, nem.exe). Get the whole repository (git clone or Download ZIP) again.
exit /b 1
:fail_pkg_install
echo FAIL: dist\nem-win-x64\install.ps1 failed (see the message above)
exit /b 1
:fail_no_git
echo FAIL: git not found (the dev route needs git, MSVC and CMake). Install: winget install Git.Git
echo   (or run install.bat -Binary to install the prebuilt package without a build environment)
exit /b 1
:fail_no_repo
echo FAIL: this folder is not a git checkout (no .git folder; a Download ZIP has none), so the dev route cannot run. Use git clone,
echo   or run install.bat -Binary to install the prebuilt package without a build environment
exit /b 1
:fail_submodule
echo FAIL: git submodule update failed (check network and .gitmodules)
exit /b 1
:fail_submodule_empty
echo FAIL: external\nem.mac is empty. Run: git submodule update --init --recursive
exit /b 1
:fail_spec
echo FAIL: scripts\sync-spec.ps1 failed (docs\spec could not be synced from the nem.mac submodule)
exit /b 1
:fail_hooks
echo FAIL: git config core.hooksPath failed
exit /b 1
:fail_no_vs
echo FAIL: MSVC (cl.exe) not found. Install Visual Studio 2022 Build Tools with the C++ workload:
echo   winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
echo   (or run install.bat -Binary to install the prebuilt package without a build environment)
exit /b 1
:fail_wv2
echo FAIL: WebView2 SDK could not be fetched into %WV2_DIR%. Retry install.bat with network.
exit /b 1
:fail_no_cmake
echo FAIL: cmake not found. Install: winget install Kitware.CMake  (or add the CMake component to Build Tools)
exit /b 1
:fail_build
echo FAIL: install.ps1 failed
exit /b 1