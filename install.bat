@echo off
REM nem.win install: submodule -> WebView2 SDK -> toolchain check -> install.ps1
REM Run after clone and after every git pull. ASCII / CRLF.
REM Installs nem.exe, nem-mcp.exe, nem-agent.exe and nem-resources (replaces a previously installed nem in the same folder).
REM Arguments are passed to install.ps1 (e.g. install.bat -InstallDir D:\tools -NoShortcut).
REM Install dir: 1. -InstallDir  2. AGENT_INSTALL_DIR  3. %%USERPROFILE%%\.local\bin
setlocal
cd /d "%~dp0"
set N=5
REM WebView2 SDK (NuGet Microsoft.Web.WebView2). Pinned version; bump here when needed.
set WV2_VER=1.0.4370.26
set WV2_DIR=external\webview2-sdk

echo [1/%N%] cleaning leftovers (*.deleteme, ~*)
del /q "*.deleteme" >nul 2>&1
for /f "delims=" %%f in ('dir /b /a-d "~*" 2^>nul') do del /q "%%f" >nul 2>&1

echo [2/%N%] git submodule update --init --recursive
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

echo [3/%N%] WebView2 SDK %WV2_VER% (NuGet Microsoft.Web.WebView2 into %WV2_DIR%, required: nem needs it to run JavaScript)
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

echo [4/%N%] checking MSVC (cl.exe) and cmake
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

echo [5/%N%] install.ps1 (running-nem check, selftest, build, install nem and bundled JavaScript, check the installed files)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
if errorlevel 1 goto :fail_build
echo OK: nem is built, installed and checked.
exit /b 0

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
