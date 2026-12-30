@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul
REM PCCheck Windows Local Sync Helper
REM Syncs GitHub repo (humingyaocd-ai/pccheck) + latest Release unsigned/signed USB binaries into local directory.
REM Default target: F:\Project\pccheck (override by passing target path as 1st argument)

set "TARGET=%~1"
if "%TARGET%"=="" set "TARGET=F:\Project\pccheck"
set "REPO_URL=https://github.com/humingyaocd-ai/pccheck.git"
set "RELEASE_API=https://api.github.com/repos/humingyaocd-ai/pccheck/releases/latest"

echo [INFO] Target directory: %TARGET%
where git >nul 2>&1
if errorlevel 1 (
    echo [ERROR] git not found in PATH. Please install Git for Windows first.
    exit /b 1
)

if exist "%TARGET%\.git" (
    echo [GIT] Pulling latest main branch...
    git -C "%TARGET%" fetch origin --tags
    if errorlevel 1 exit /b 2
    git -C "%TARGET%" pull --ff-only origin main
    if errorlevel 1 exit /b 2
) else (
    echo [GIT] Cloning %REPO_URL% into %TARGET% ...
    for %%D in ("%TARGET%\..") do if not exist "%%~fD" mkdir "%%~fD"
    git clone "%REPO_URL%" "%TARGET%"
    if errorlevel 1 exit /b 2
)

echo [RELEASE] Downloading latest GitHub Release USB package and standalone EXEs...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop';" ^
  "$rel = Invoke-RestMethod -Uri '%RELEASE_API%' -Headers @{'User-Agent'='PCCheck-Sync'};" ^
  "Write-Host ('Latest Release: ' + $rel.tag_name + ' (' + $rel.published_at + ')');" ^
  "$outDir = Join-Path '%TARGET%' ('releases\' + $rel.tag_name);" ^
  "New-Item -ItemType Directory -Force -Path $outDir | Out-Null;" ^
  "foreach ($a in $rel.assets) {" ^
  "  $dst = Join-Path $outDir $a.name;" ^
  "  Write-Host ('  Downloading ' + $a.name + ' ...');" ^
  "  Invoke-WebRequest -Uri $a.browser_download_url -OutFile $dst;" ^
  "}" ^
  "$zip = Get-ChildItem -LiteralPath $outDir -Filter 'PCCheck-*-USB-*.zip' | Select-Object -First 1;" ^
  "if ($zip) {" ^
  "  Write-Host ('  Extracting ' + $zip.Name + ' into %TARGET% ...');" ^
  "  Expand-Archive -LiteralPath $zip.FullName -DestinationPath '%TARGET%' -Force;" ^
  "}" ^
  "Write-Host '[DONE] Synced source + latest release assets to %TARGET%'."

if errorlevel 1 (
    echo [ERROR] Release download failed. Check network access to github.com.
    exit /b 3
)

echo.
echo [INFO] Local synced layout:
echo   Source & Git repo : %TARGET%
echo   Portable USB dir  : %TARGET%\USB
echo   Release archive   : %TARGET%\releases
exit /b 0
