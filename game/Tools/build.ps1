# Build the editor target from any working directory. Run setup.py first.
[CmdletBinding()]
param([string]$Engine = $env:BROKEN_SKY_ENGINE, [switch]$DryRun)
$ErrorActionPreference = 'Stop'
if (-not $Engine) { throw 'Set BROKEN_SKY_ENGINE to the folder containing Engine.' }
$project = Join-Path (Split-Path $PSScriptRoot) 'BrokenSky.uproject'
$bat = Join-Path $Engine 'Engine/Build/BatchFiles/Build.bat'
$arguments = @('BrokenSkyEditor', 'Win64', 'Development', "-Project=$project", '-WaitMutex')
if ($DryRun) { Write-Output (@($bat) + $arguments); return }
if (-not (Test-Path -LiteralPath $bat -PathType Leaf)) { throw "Missing $bat" }
& $bat @arguments
exit $LASTEXITCODE
