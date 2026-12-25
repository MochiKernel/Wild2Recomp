@echo off
rem Starts the builder on Windows. Keep this file next to Wild2Recomp-x86_64.AppImage and double-click it.
rem It needs WSL (Linux inside Windows). Nothing else is installed.
setlocal
title Wild2Recomp
cd /d "%~dp0"
if not exist "Wild2Recomp-x86_64.AppImage" (
    echo Wild2Recomp-x86_64.AppImage was not found. Unzip or move both files into the same folder.
    goto failed
)
wsl.exe -e bash -c "exit 0" >nul 2>&1
if errorlevel 1 (
    echo WSL with Ubuntu is needed. Open PowerShell as administrator and run:
    echo.
    echo     wsl --install -d Ubuntu-24.04
    echo.
    echo Restart the computer, open Ubuntu once from the Start menu, then open this file again.
    goto failed
)
rem Unpacking first (EXTRACT_AND_RUN) works even where WSL has no FUSE.
echo Starting. This takes a moment...
wsl.exe -e env APPIMAGE_EXTRACT_AND_RUN=1 ./Wild2Recomp-x86_64.AppImage %*
if errorlevel 1 goto failed
exit /b 0

:failed
echo.
if not defined CI pause
exit /b 1
