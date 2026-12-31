@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul
REM PCCheck V2.5.2 Authenticode Release Signing Helper (Windows SDK signtool.exe)
REM Usage:
REM   1) Using Windows Certificate Store (USB Token / EV / OV cert):
REM        sign-release.cmd /sha1 <CERT_THUMBPRINT>
REM   2) Using PFX file:
REM        sign-release.cmd /f <PATH_TO_PFX> /p <PFX_PASSWORD>
REM Optional: set TSA_URL=http://timestamp.digicert.com (RFC 3161 timestamp server)

if "%~1"=="" (
    echo Usage:
    echo   %~nx0 /sha1 ^<CERT_THUMBPRINT^>
    echo   %~nx0 /f ^<CERT.pfx^> /p ^<PASSWORD^>
    exit /b 1
)

if "%TSA_URL%"=="" set "TSA_URL=http://timestamp.digicert.com"
set "ROOT=%~dp0.."
for /f "usebackq tokens=1-3 delims=." %%a in ("%ROOT%\VERSION") do set "VER_SHORT=%%a.%%b.%%c"

set "T1=%ROOT%\USB\Windows\电脑基础信息核查软件-v%VER_SHORT%-x64.exe"
set "T2=%ROOT%\USB\Windows\电脑基础信息核查软件-v%VER_SHORT%-x86.exe"
set "T3=%ROOT%\USB\ServerCore\PCCheck-Core.exe"

for %%F in ("%T1%" "%T2%" "%T3%") do (
    if not exist "%%~F" (
        echo [ERROR] Missing binary: %%~F
        exit /b 2
    )
    echo [SIGN] %%~nxF
    signtool sign /fd sha256 /td sha256 /tr "%TSA_URL%" /d "电脑基础信息核查软件" %* "%%~F"
    if errorlevel 1 (
        echo [ERROR] Signing failed for %%~F
        exit /b 3
    )
    signtool verify /pa /v "%%~F"
    if errorlevel 1 (
        echo [ERROR] Signature verification failed for %%~F
        exit /b 4
    )
)

echo.
echo [DONE] All 3 binaries signed and verified.
echo [INFO] Updated SHA-256 hashes (please refresh USB\SHA256SUMS.txt):
for %%F in ("%T1%" "%T2%" "%T3%") do (
    certutil -hashfile "%%~F" SHA256 | findstr /v "SHA256 CertUtil"
)
exit /b 0
