param([switch]$Elevated, [switch]$Uninstall)
$ErrorActionPreference = 'Stop'
$installRoot = Join-Path $env:ProgramData 'CHZZK Stream Deck\Camera'
$resultPath = Join-Path $installRoot 'installed.json'
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    if ($Elevated) { throw 'Camera registration requires administrator permission.' }
    # MSIX hosts can virtualize AppData. Elevation must use the actual on-disk
    # script path so the administrator sees the same DLLs as the caller.
    Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
public static class CameraInstallPath {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern uint GetFinalPathNameByHandle(SafeFileHandle handle, StringBuilder text, uint size, uint flags);
}
'@
    $stream = [IO.File]::OpenRead($PSCommandPath)
    try {
        $buffer = New-Object Text.StringBuilder 32768
        $length = [CameraInstallPath]::GetFinalPathNameByHandle($stream.SafeFileHandle, $buffer, 32768, 0)
        if ($length -eq 0 -or $length -ge 32768) { throw 'Cannot resolve the camera installer path.' }
        $scriptPath = $buffer.ToString()
        if ($scriptPath.StartsWith('\\?\UNC\')) { $scriptPath = '\\' + $scriptPath.Substring(8) }
        elseif ($scriptPath.StartsWith('\\?\')) { $scriptPath = $scriptPath.Substring(4) }
    } finally { $stream.Dispose() }
    $arguments = '-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + $scriptPath + '" -Elevated'
    if ($Uninstall) { $arguments += ' -Uninstall' }
    try { $process = Start-Process powershell.exe -Verb RunAs -WindowStyle Hidden -ArgumentList $arguments -Wait -PassThru }
    catch { throw 'Camera installation was cancelled. Use Register camera to try again.' }
    if ($process.ExitCode -ne 0) { throw 'Camera registration failed. Close apps using CHZZK Buffered Camera and retry.' }
    exit 0
}
if ($Uninstall) {
    if (Test-Path -LiteralPath $resultPath) {
        $installed = Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json
        $unregister = Start-Process -FilePath "$env:WINDIR\System32\regsvr32.exe" -ArgumentList ('/u /s "' + $installed.dll + '"') -Wait -PassThru -WindowStyle Hidden
        if ($unregister.ExitCode -ne 0) { throw 'Camera unregister failed.' }
        Remove-Item -LiteralPath $resultPath
    }
    exit 0
}
$source = @('build\Release\chzzk-camera.dll', 'build-obs\Release\chzzk-camera.dll') |
    ForEach-Object { Get-Item -LiteralPath (Join-Path $PSScriptRoot $_) -ErrorAction SilentlyContinue } |
    Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1 -ExpandProperty FullName
if (-not $source) { throw 'Camera DLL is missing. Run npm run build:ndi first.' }
New-Item -ItemType Directory -Path $installRoot -Force | Out-Null
# Hash-specific names allow upgrades while older clients still hold the old DLL.
$hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLower()
$destination = Join-Path $installRoot ('chzzk-camera-' + $hash.Substring(0,16) + '.dll')
if (-not (Test-Path -LiteralPath $destination)) { Copy-Item -LiteralPath $source -Destination $destination }
$register = Start-Process -FilePath "$env:WINDIR\System32\regsvr32.exe" -ArgumentList ('/s "' + $destination + '"') -Wait -PassThru -WindowStyle Hidden
if ($register.ExitCode -ne 0) { throw 'DirectShow camera registration failed.' }
@{version=1; name='CHZZK Buffered Camera'; dll=$destination; sha256=$hash; architecture='x64'} | ConvertTo-Json | Set-Content -LiteralPath $resultPath -Encoding UTF8
Write-Host 'CHZZK Buffered Camera registered. Restart the camera list in your application.'
