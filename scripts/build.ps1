[CmdletBinding()]
param(
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",
    [string]$OpenCVRoot = ""
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BuildRoot = Join-Path $ProjectRoot "build"

if (-not (Test-Path -LiteralPath (Join-Path $BuildRoot "CMakeCache.txt"))) {
    & (Join-Path $PSScriptRoot "configure.ps1") `
        -Configuration $Configuration -OpenCVRoot $OpenCVRoot
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $cacheLine = Get-Content -LiteralPath (Join-Path $BuildRoot "CMakeCache.txt") |
        Where-Object { $_ -like "CMAKE_COMMAND:INTERNAL=*" } | Select-Object -First 1
    if ($cacheLine) {
        $cachedCmake = ($cacheLine -split "=", 2)[1] -replace "/", "\"
        if (Test-Path -LiteralPath $cachedCmake) { $cmake = $cachedCmake }
    }
}
if (-not $cmake) {
    $searchRoots = @(
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio",
        "$env:ProgramFiles\Microsoft Visual Studio"
    ) | Where-Object { Test-Path -LiteralPath $_ }
    foreach ($root in $searchRoots) {
        $cmake = Get-ChildItem $root -Filter cmake.exe -File -Recurse `
            -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName
        if ($cmake) { break }
    }
}
if (-not $cmake) { throw "CMake is no longer available. Run scripts/configure.ps1 for diagnostics." }

Write-Host "Building BionicArm ($Configuration)..." -ForegroundColor Cyan
& $cmake --build $BuildRoot --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }

$exe = Join-Path $BuildRoot "$Configuration\BionicArm.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "Build completed but $exe was not found." }
Write-Host "Build succeeded: $exe" -ForegroundColor Green
