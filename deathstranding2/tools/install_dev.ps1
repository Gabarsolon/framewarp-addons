# Copies the development build next to the game. -CoreOnly is safe while the game runs:
# the core goes in under a temporary name and is renamed, so the loader never sees half a file.
param(
    [string]$Game = 'C:\Program Files\Epic Games\CrosshairV2QGIkt',
    [switch]$CoreOnly
)
$ErrorActionPreference = 'Stop'
$build = Join-Path $PSScriptRoot '..\build\dev'
if (!$CoreOnly) {
    if (Get-Process -Name Crosshair -ErrorAction SilentlyContinue) { throw 'Close the game first, or use -CoreOnly.' }
    Copy-Item (Join-Path $build 'ds2fw.addon64') $Game -Force
}
$pending = Join-Path $Game 'ds2fw_core.dll.pending'
Copy-Item (Join-Path $build 'ds2fw_core.dll') $pending -Force
Move-Item $pending (Join-Path $Game 'ds2fw_core.dll') -Force
Write-Output ('Installed to ' + $Game + $(if ($CoreOnly) { ' (core only; the running game swaps it within a second)' } else { '' }))
