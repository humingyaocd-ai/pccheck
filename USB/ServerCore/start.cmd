@echo off
setlocal DisableDelayedExpansion
"%~dp0PCCheck-Core.exe" --menu
set "rc=%errorlevel%"
pause
exit /b %rc%
