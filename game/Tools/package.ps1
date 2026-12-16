# Package the locally built game. Keep the two targets in separate, new output folders.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Output,
    [string]$Engine = $env:BROKEN_SKY_ENGINE,
    [switch]$Public,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'
if (-not $Engine) { throw 'Set BROKEN_SKY_ENGINE to the folder containing Engine.' }
$game = Split-Path $PSScriptRoot
$project = Join-Path $game 'BrokenSky.uproject'
$uat = Join-Path $Engine 'Engine/Build/BatchFiles/RunUAT.bat'
$target = if ($Public) { 'BrokenSkyPublic' } else { 'BrokenSky' }
$config = if ($Public) { 'Shipping' } else { 'Development' }
$archive = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
$arguments = @(
    'BuildCookRun', "-project=$project", "-target=$target", '-noP4', '-platform=Win64',
    "-clientconfig=$config", '-build', '-cook', '-stage', '-pak', '-iostore', '-prereqs',
    '-archive', "-archivedirectory=$archive", '-nocompileeditor', '-utf8output', '-unattended', '-nosplash'
)
if ($DryRun) { Write-Output (@($uat) + $arguments); return }
if (Test-Path -LiteralPath $archive) { throw "Choose a new output folder. $archive exists." }
& python (Join-Path $PSScriptRoot 'setup.py') --engine $Engine
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $uat @arguments
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$launcher = Join-Path $archive "Windows/$target.exe"
if (-not (Test-Path -LiteralPath $launcher -PathType Leaf)) { throw "Missing $launcher" }
if ($Public) {
    $program = Join-Path $archive "Windows/BrokenSky/Binaries/Win64/$target-Win64-Shipping.exe"
    if (-not (Test-Path -LiteralPath $program -PathType Leaf)) { throw "Missing $program" }
}
Write-Output $launcher
