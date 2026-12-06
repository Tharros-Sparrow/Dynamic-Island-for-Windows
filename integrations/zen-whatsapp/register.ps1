param([switch]$Remove)

$ErrorActionPreference = 'Stop'
$hostName = 'com.dynamic_island.whatsapp_reply'
$registryPath = "HKCU:\Software\Mozilla\NativeMessagingHosts\$hostName"
$manifestPath = Join-Path $PSScriptRoot "$hostName.json"

if ($Remove) {
    $registration = Get-Item -LiteralPath $registryPath -ErrorAction SilentlyContinue
    if ($registration -and $registration.GetValue('') -eq $manifestPath) {
        Remove-Item -LiteralPath $registryPath
    }
    if (Test-Path -LiteralPath $manifestPath) {
        Remove-Item -LiteralPath $manifestPath
    }
    return
}

$hostExe = Join-Path (Split-Path -Parent $PSScriptRoot) 'island-whatsapp-host.exe'
if (-not (Test-Path -LiteralPath $hostExe -PathType Leaf)) {
    throw "Run this script from the zen-whatsapp folder next to island-whatsapp-host.exe."
}

$manifest = @{
    name = $hostName
    description = 'Dynamic Island WhatsApp reply bridge'
    path = $hostExe
    type = 'stdio'
    allowed_extensions = @('whatsapp-reply@dynamic-island-for-windows')
} | ConvertTo-Json
[System.IO.File]::WriteAllText($manifestPath, $manifest)

New-Item -Path $registryPath -Force | Out-Null
Set-Item -LiteralPath $registryPath -Value $manifestPath
Write-Output 'Load manifest.json from this folder as a temporary extension in Zen at about:debugging#/runtime/this-firefox.'
