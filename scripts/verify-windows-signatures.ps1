param(
    [Parameter(Mandatory = $true, Position = 0)][string]$Portable,
    [Parameter(Mandatory = $true, Position = 1)][string]$App,
    [Parameter(Mandatory = $true, Position = 2)][string]$Sender,
    [Parameter(Mandatory = $true, Position = 3)][string]$Plugin
)

$ErrorActionPreference = 'Stop'
$publisher = 'SignPath Foundation'
$nameType = [System.Security.Cryptography.X509Certificates.X509NameType]::SimpleName
foreach ($file in @($Portable, $App, $Sender, $Plugin)) {
    $signature = Get-AuthenticodeSignature -LiteralPath $file
    if ($signature.Status -ne 'Valid' -or $null -eq $signature.TimeStamperCertificate) {
        throw "A valid timestamped Authenticode signature is required for '$file' ($($signature.Status))."
    }
    if ($publisher -cne $signature.SignerCertificate.GetNameInfo($nameType, $false)) {
        throw "Unexpected Authenticode publisher for '$file'."
    }
    Write-Host "Verified Authenticode signature for '$file'."
}
