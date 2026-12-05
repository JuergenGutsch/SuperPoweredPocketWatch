<#
.SYNOPSIS
  Runs idf.py for this project with the ESP-IDF environment activated.
.EXAMPLE
  ./tools/idf.ps1 build
  ./tools/idf.ps1 -p COM5 flash
  ./tools/idf.ps1 menuconfig    # interactive: run in a real terminal, not via an agent
#>
$ErrorActionPreference = 'Stop'

# ESP-IDF v6.1.1 installed by the Espressif Installation Manager (EIM).
$activate = 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
if (-not (Test-Path $activate)) { throw "ESP-IDF activation script not found: $activate (see docs/dev-environment.md)" }
. $activate *> $null

Push-Location (Join-Path $PSScriptRoot '..')
try {
    idf.py @args
    exit $LASTEXITCODE
} finally {
    Pop-Location
}
