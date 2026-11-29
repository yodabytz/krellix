param([Parameter(Mandatory = $true)][string]$PreviousZip,
      [Parameter(Mandatory = $true)][string]$Destination)
$ErrorActionPreference = 'Stop'
if ((Get-FileHash -LiteralPath $PreviousZip).Hash -ne 'f7073fb68799c96b0cdcd4b7f0d30ce2e6b25fe77f093fa5a318a09f405925c2') {
    throw 'Use the published Windows preview.19 archive.'
}
New-Item -ItemType Directory -Path $Destination | Out-Null
$stage = Join-Path $Destination 'stage'
Expand-Archive -LiteralPath $PreviousZip -DestinationPath $stage
$app = Join-Path $stage 'Krellix'
$extras = Join-Path $app 'extras'
if (@(Get-ChildItem -LiteralPath $extras -Force).Count -ne 1) { throw 'Unexpected bundled extras.' }
$addon = Join-Path $stage 'krelltop'
Move-Item -LiteralPath "$extras\krelltop" -Destination $addon
Remove-Item -LiteralPath $extras
$manifest = Get-Content -LiteralPath "$addon\manifest.json" -Raw | ConvertFrom-Json
if ((Get-FileHash -LiteralPath "$app\krellix.exe").Hash -ne $manifest.host_sha256 -or
    (Get-FileHash -LiteralPath "$addon\krelltop.dll").Hash -ne $manifest.plugin_sha256) { throw 'Plugin does not match the original host.' }
Copy-Item -LiteralPath "$PSScriptRoot\README.md" -Destination "$app\README-Windows.md" -Force
Compress-Archive -LiteralPath $app -DestinationPath "$Destination\krellix-0.1.2-windows-preview.19-core-x86_64.zip"
Compress-Archive -LiteralPath $addon -DestinationPath "$Destination\krellix-krelltop-0.1.4-windows.2-preview.19-x86_64.zip"
