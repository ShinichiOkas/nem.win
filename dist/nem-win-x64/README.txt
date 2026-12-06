nem.win - prebuilt package (x64, Windows 11)

Install (no Visual Studio, CMake, git or submodules needed):
  1. Extract this whole zip to any folder.
  2. Run install.bat   (options: -InstallDir <dir>  -NoShortcut  -NoPath)
     Install dir: -InstallDir, else environment variable AGENT_INSTALL_DIR, else %USERPROFILE%\.local\bin
  Re-run install.bat with a newer package to update. A running nem is not stopped: the new files are placed,
  and the running window keeps the old version until you restart it.

Uninstall: run uninstall.bat from this folder (add -InstallDir <dir> if you installed elsewhere).
Your ~\.nem folder is not touched.

Requires the WebView2 runtime (included in Windows 11; otherwise https://developer.microsoft.com/microsoft-edge/webview2/).
install.bat checks the SHA-256 of every file against nem-package.txt before placing anything.