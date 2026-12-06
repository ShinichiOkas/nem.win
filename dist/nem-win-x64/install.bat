@echo off
REM nem.win installer (prebuilt package; no Visual Studio, CMake, git or submodules needed).
REM Extract the whole zip, then run install.bat. Re-run to update. ASCII / CRLF.
REM Arguments are passed to install.ps1 (e.g. install.bat -InstallDir D:\tools -NoShortcut -NoPath).
REM Install dir: 1. -InstallDir  2. AGENT_INSTALL_DIR  3. %%USERPROFILE%%\.local\bin
setlocal
cd /d "%~dp0"

echo [1/2] unblocking the extracted files (zip downloaded from the internet is marked untrusted)
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-ChildItem -LiteralPath '%~dp0.' -Recurse -File | Unblock-File -ErrorAction SilentlyContinue"

echo [2/2] install.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
if errorlevel 1 goto :fail
exit /b 0

:fail
echo FAIL: install.ps1 failed (see the message above)
exit /b 1
