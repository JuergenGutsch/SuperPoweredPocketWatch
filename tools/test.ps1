<#
.SYNOPSIS
  Builds and runs the host (PC) unit tests in WSL with g++ + GoogleTest.
.PARAMETER Filter
  Optional GoogleTest-style regex passed to ctest -R, e.g. "FormatTime".
.PARAMETER Clean
  Delete the test build directory first.
.EXAMPLE
  ./tools/test.ps1
  ./tools/test.ps1 -Filter HandAngles
#>
param(
    [string]$Filter = '',
    [switch]$Clean,
    [string]$Distro = 'Ubuntu-22.04'
)
$ErrorActionPreference = 'Stop'

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path -replace '\\', '/'
$wslRepo = (wsl -d $Distro -- wslpath -a $repo).Trim()
# Build dir lives in the WSL filesystem: much faster than /mnt/c and keeps the repo clean.
$buildDir = '$HOME/.cache/superpoweredpocketwatch/host-tests'

$steps = @()
if ($Clean) { $steps += "rm -rf $buildDir" }
$steps += "cmake -S '$wslRepo/tests/host' -B $buildDir -G Ninja -DCMAKE_BUILD_TYPE=Debug > /dev/null"
$steps += "cmake --build $buildDir"
$ctest = "ctest --test-dir $buildDir --output-on-failure"
if ($Filter) { $ctest += " -R '$Filter'" }
$steps += $ctest

wsl -d $Distro -- bash -lc ($steps -join ' && ')
exit $LASTEXITCODE
