@echo off
rem Double-click launcher for Windows. Runs the site inside WSL (Ubuntu).
cd /d "%~dp0"
wsl --status >nul 2>&1
if errorlevel 1 (
  echo Windows Subsystem for Linux - WSL - is not installed.
  echo Open PowerShell as Administrator, run:  wsl --install
  echo Restart the computer, then double-click this file again.
  pause
  exit /b 1
)
wsl -e bash ./start.sh
echo.
echo The site has stopped. You can close this window.
pause
