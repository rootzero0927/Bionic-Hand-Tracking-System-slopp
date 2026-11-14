[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",
    [int]$Camera = 0
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $ProjectRoot "build\$Configuration\BionicArm.exe"

if (-not (Test-Path -LiteralPath $exe)) {
    Write-Host "The app is not built yet; building now..." -ForegroundColor Yellow
    & (Join-Path $PSScriptRoot "build.ps1") -Configuration $Configuration
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "Starting camera $Camera. Press Q or Esc in the camera window to stop." -ForegroundColor Cyan
& $exe $Camera
exit $LASTEXITCODE
