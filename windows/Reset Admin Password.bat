@echo off
cd /d "%~dp0"
echo Reset the admin password to the demo one. Close the Start Ticket Site window first.
echo.
set /p NAME=Admin name:
set /p PHONE=Admin mobile number, 10 digits:
echo.
"%~dp0ticketd.exe" --create-admin "%NAME%" %PHONE%
echo.
echo The admin login is shown above.
pause
