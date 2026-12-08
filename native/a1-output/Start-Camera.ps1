param([Parameter(Mandatory=$true)][string]$CameraExe)
$ErrorActionPreference = 'Stop'
$logs = Join-Path $PSScriptRoot 'logs\camera'
New-Item -ItemType Directory -Path $logs -Force | Out-Null
Remove-Item -LiteralPath (Join-Path $logs 'status.json') -ErrorAction SilentlyContinue
Start-Process -FilePath $CameraExe -WorkingDirectory $PSScriptRoot -WindowStyle Hidden -RedirectStandardOutput "$logs\run.log" -RedirectStandardError "$logs\run-error.log"
