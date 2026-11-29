@echo off
REM nem.win install: submodule -> toolchain check -> build.ps1
REM Run after clone and after every git pull. ASCII / CRLF.
setlocal
cd /d "%~dp0"
set N=4

echo [1/%N%] cleaning leftovers (*.deleteme, ~*)
del /q /s "*.deleteme" >nul 2>&1
for /f "delims=" %%f in ('dir /b /a-d "~*" 2^>nul') do del /q "%%f" >nul 2>&1

echo [2/%N%] git submodule update --init --recursive
git submodule update --init --recursive
if errorlevel 1 goto :fail_submodule
if not exist "external\nem.mac\docs\spec\README.md" goto :fail_submodule_empty

echo [3/%N%] checking MSVC (cl.exe) and cmake
where cl.exe >nul 2>&1
if not errorlevel 1 goto :have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :fail_no_vs
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL goto :fail_no_vs
if not exist "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" goto :fail_no_vs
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

echo [4/%N%] build.ps1 (CMake configure + build + install nem.exe)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1"
if errorlevel 1 goto :fail_build
echo OK: nem.win is built and nem.exe is installed.
exit /b 0

:fail_submodule
echo FAIL: git submodule update failed (check network and .gitmodules)
exit /b 1
:fail_submodule_empty
echo FAIL: external\nem.mac is empty. Run: git submodule update --init --recursive
exit /b 1
:fail_no_vs
echo FAIL: MSVC (cl.exe) not found. Install Visual Studio 2022 Build Tools with the C++ workload:
echo   winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
exit /b 1
:fail_no_cmake
echo FAIL: cmake not found. Install: winget install Kitware.CMake  (or add the CMake component to Build Tools)
exit /b 1
:fail_build
echo FAIL: build.ps1 failed
exit /b 1
