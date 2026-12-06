@echo off
REM nem.win uninstaller: removes what install.bat placed (exe files, built-in JavaScript, PATH entry, start menu shortcut)
REM and unregisters the Explorer integration. Your ~\.nem folder is not touched. ASCII / CRLF.
REM Arguments are passed to install.ps1 (e.g. uninstall.bat -InstallDir D:\tools).
setlocal
cd /d "%~dp0"

echo [1/1] install.ps1 -Uninstall
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Uninstall %*
if errorlevel 1 goto :fail
exit /b 0

:fail
echo FAIL: uninstall failed (see the message above)
exit /b 1
