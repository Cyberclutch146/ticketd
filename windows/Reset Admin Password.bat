@echo off
cd /d "%~dp0"
echo Reset the admin password. Close the Start Ticket Site window first.
echo.
set /p NAME=Admin name:
set /p PHONE=Admin mobile number, 10 digits:
echo.
"%~dp0ticketd.exe" --create-admin "%NAME%" %PHONE%
echo.
echo Write down the new password above.
pause
