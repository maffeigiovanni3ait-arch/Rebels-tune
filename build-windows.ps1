$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build build --config Release --parallel
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Write-Host 'Output: build/RebelsTune_artefacts/Release'
