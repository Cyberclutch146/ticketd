@echo off
cd /d "%~dp0"
title Kolkata Theatre Tickets
if not exist ticketd.exe (
  echo ticketd.exe was not found next to this file.
  echo Right-click the downloaded zip, choose Extract All, and run this file from the extracted folder.
  pause
  exit /b 1
)
echo ================================================
echo   Kolkata Theatre Tickets
echo ================================================
echo.
echo The site will open in your browser at http://localhost:8080
echo Admin page: http://localhost:8080/admin/
echo.
echo Demo admin login: phone 9000000000, password demo1234, OTP 123456
echo.
echo If Windows asks about the firewall, click Cancel. The site works on this laptop without it.
echo To stop the site, close this window.
echo.
start "" /min cmd /c "timeout /t 2 /nobreak >nul & start http://localhost:8080"
"%~dp0ticketd.exe"
echo.
echo The site has stopped. If you saw an error above, copy it and ask for help.
pause
