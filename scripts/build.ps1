chcp 65001 > $null
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

$env:Path = "C:\opt\.deps\ninja_1.12.0_x64;C:\opt\Qt\Tools\CMake_64\bin;$env:Path"

cmake --preset vs2022
cmake --build --preset vs2022-debug
