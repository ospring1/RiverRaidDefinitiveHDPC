# Builds the project with the MSVC toolchain + Ninja (Windows).
#   .\build.ps1                 -> Release build in build/
#   .\build.ps1 -Config Debug   -> Debug build
#   .\build.ps1 -NoApp          -> core + tools only (no SDL3 download)
param(
    [string]$Config = "Release",
    [switch]$NoApp
)
$ErrorActionPreference = "Stop"

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$vs = & "$installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio C++ build tools not found." }
$cmakeDir = Join-Path $vs "Common7\IDE\CommonExtensions\Microsoft\CMake"
$app = if ($NoApp) { "OFF" } else { "ON" }
$root = $PSScriptRoot
$buildDir = Join-Path $root "build"
New-Item -ItemType Directory -Force $buildDir | Out-Null

$bat = @"
@echo off
set "PATH=$installer;%PATH%"
call "$vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=$cmakeDir\CMake\bin;$cmakeDir\Ninja;%PATH%"
cmake -S "$root" -B "$buildDir" -G Ninja -DCMAKE_BUILD_TYPE=$Config -DRR_BUILD_APP=$app || exit /b 1
cmake --build "$buildDir" || exit /b 1
"@
$batPath = Join-Path $buildDir "_build.bat"
Set-Content -Path $batPath -Value $bat -Encoding ASCII
# Native tools (git, cmake) write progress to stderr; don't treat that as failure.
$ErrorActionPreference = "Continue"
& cmd /c "`"$batPath`" 2>&1"
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }
