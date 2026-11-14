[CmdletBinding()]
param(
    [string]$OpenCVRoot = "",
    [ValidateSet("Debug", "Release")]
    [string]$Configuration = "Debug",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BuildRoot = Join-Path $ProjectRoot "build"

function Find-CMake {
    $command = Get-Command cmake -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $bundled = @(
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "$env:ProgramFiles\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    )
    return $bundled | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}

function Find-VisualStudio {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path -LiteralPath $vswhere)) { return $null }

    # Prefer VS 2022 for the broadest compatibility with prebuilt vc16 OpenCV.
    $versionRange = "[17.0,18.0)"
    $installPath = & $vswhere -latest -products * -version $versionRange `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath
    $version = & $vswhere -latest -products * -version $versionRange `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationVersion

    if (-not $installPath) {
        $installPath = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath
        $version = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationVersion
    }
    if (-not $installPath) { return $null }

    $major = [int]($version -split '\.')[0]
    $generator = switch ($major) {
        18 { "Visual Studio 18 2026" }
        17 { "Visual Studio 17 2022" }
        16 { "Visual Studio 16 2019" }
        default { $null }
    }
    if (-not $generator) { return $null }
    return @{ Path = $installPath.Trim(); Version = $version.Trim(); Generator = $generator }
}

function Test-OpenCVConfig([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { return $null }
    $resolved = Resolve-Path -LiteralPath $Path -ErrorAction SilentlyContinue
    if (-not $resolved) { return $null }
    $current = $resolved.Path

    # Accept the OpenCV root, its build folder, or even x64/vc16/bin.
    for ($i = 0; $i -lt 6 -and $current; $i++) {
        foreach ($candidate in @($current, (Join-Path $current "build"))) {
            if (Test-Path -LiteralPath (Join-Path $candidate "OpenCVConfig.cmake")) {
                return (Resolve-Path -LiteralPath $candidate).Path
            }
        }
        $parent = Split-Path -Parent $current
        if ($parent -eq $current) { break }
        $current = $parent
    }

    $match = Get-ChildItem -LiteralPath $resolved.Path -Filter OpenCVConfig.cmake `
        -File -Recurse -Depth 4 -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($match) { return $match.Directory.FullName }
    return $null
}

function Find-OpenCV([string]$RequestedPath) {
    $candidates = @(
        $RequestedPath,
        $env:OpenCV_DIR,
        $env:OPENCV_DIR,
        "C:\opencv\build",
        "C:\opencv",
        "C:\tools\opencv\build",
        "C:\tools\opencv",
        (Join-Path $env:USERPROFILE "Downloads\opencv\build"),
        (Join-Path $env:USERPROFILE "Downloads\opencv"),
        (Join-Path $ProjectRoot "opencv"),
        (Join-Path $ProjectRoot "third_party\opencv")
    ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | Select-Object -Unique

    foreach ($candidate in $candidates) {
        $found = Test-OpenCVConfig $candidate
        if ($found) { return $found }
    }
    return $null
}

$cmake = Find-CMake
if (-not $cmake) {
    throw @"
CMake was not found.
Install CMake and select 'Add CMake to the system PATH', or install the
'C++ CMake tools for Windows' component in Visual Studio Installer.
"@
}

$visualStudio = Find-VisualStudio
if (-not $visualStudio) {
    throw @"
Microsoft's x64 C++ build tools were not found.
Open Visual Studio Installer > Modify, then enable:
  Desktop development with C++
Make sure MSVC, a Windows SDK, and C++ CMake tools are selected.
"@
}

$opencvDir = Find-OpenCV $OpenCVRoot
if (-not $opencvDir) {
    throw @"
OpenCVConfig.cmake was not found.
Run this again with your actual OpenCV folder, for example:
  .\scripts\configure.ps1 -OpenCVRoot "C:\opencv"

You may pass the OpenCV root, its build folder, or build\x64\vc16\bin.
The script will normalize it to the folder containing OpenCVConfig.cmake.
"@
}

if ($Clean -and (Test-Path -LiteralPath $BuildRoot)) {
    Write-Host "Removing old build output..." -ForegroundColor Yellow
    Remove-Item -LiteralPath $BuildRoot -Recurse -Force
}

Write-Host "`nBionic Arm configuration" -ForegroundColor Cyan
Write-Host "  CMake:       $cmake"
Write-Host "  Visual Studio $($visualStudio.Version): $($visualStudio.Path)"
Write-Host "  OpenCV:      $opencvDir"
Write-Host "  Build type:  $Configuration`n"

& $cmake -S $ProjectRoot -B $BuildRoot `
    -G $visualStudio.Generator -A x64 `
    "-DOpenCV_DIR=$($opencvDir -replace '\\', '/')"
if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed with exit code $LASTEXITCODE." }

Write-Host "`nConfiguration succeeded. Build with Ctrl+Shift+B." -ForegroundColor Green
