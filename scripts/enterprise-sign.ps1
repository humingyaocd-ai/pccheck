# Windows release workstation only. Run against freshly rebuilt unsigned binaries.
param(
  [Parameter(Mandatory)][string]$Thumbprint,
  [Parameter(Mandatory)][string]$BuildDir,
  [Parameter(Mandatory)][string]$OutputDir,
  [string]$TimestampUrl='http://timestamp.digicert.com',
  [switch]$OfflineNoTimestamp
)
$ErrorActionPreference='Stop'
if ($Thumbprint -notmatch '^[A-Fa-f0-9]{40}$') {throw 'Use exactly one authorized certificate thumbprint'}
$cert=Get-Item -LiteralPath "Cert:\CurrentUser\My\$Thumbprint"
if (!$cert.HasPrivateKey -or $cert.NotAfter -le (Get-Date) -or $cert.NotBefore -gt (Get-Date)) {throw 'Certificate not usable'}
if (Test-Path -LiteralPath $OutputDir) {throw 'Use a new output directory'}
$tool=(Get-Command signtool.exe -CommandType Application).Source
$verFull=(Get-Content -LiteralPath (Join-Path $PSScriptRoot '..\VERSION') -Raw).Trim()
$verShort=($verFull.Split('.')[0..2] -join '.')
$files=@(Get-ChildItem -LiteralPath $BuildDir -File -Filter "*-v$verShort-*.exe")
if ($files.Count -ne 3) {throw 'Expected exactly 3 unsigned builds'}
New-Item -ItemType Directory -Path $OutputDir | Out-Null
foreach ($f in $files) {
 if ((Get-AuthenticodeSignature -FilePath $f.FullName).Status -ne 'NotSigned') {throw 'Rebuild unsigned files first'}
 $to=Join-Path $OutputDir $f.Name
 Copy-Item -LiteralPath $f.FullName -Destination $to
 if ($OfflineNoTimestamp) {
  & $tool sign /sha1 $Thumbprint /fd SHA256 $to
 } else {
  & $tool sign /sha1 $Thumbprint /fd SHA256 /tr $TimestampUrl /td SHA256 $to
 }
 if ($LASTEXITCODE -ne 0) {throw 'Signing failed. Do not distribute partial output'}
 & $tool verify /pa /v $to
 if ($LASTEXITCODE -ne 0) {throw 'Not trusted'}
 $s=Get-AuthenticodeSignature -FilePath $to
 if ($s.Status -ne 'Valid' -or $s.SignerCertificate.Thumbprint -ne $Thumbprint) {throw 'Identity mismatch'}
 if (-not $OfflineNoTimestamp -and $null -eq $s.TimeStamperCertificate) {throw 'Missing RFC 3161 timestamp'}
 Get-FileHash -Algorithm SHA256 -LiteralPath $to
}
