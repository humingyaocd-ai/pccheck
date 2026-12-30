@echo off
setlocal DisableDelayedExpansion
for %%I in ("%~dp0..\Reports") do set "dest=%%~fI"
"%~dp0PCCheck-Core.exe" --output "%dest%" --list
set "rc=%errorlevel%"
pause
exit /b %rc%
