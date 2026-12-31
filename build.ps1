$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    g++ -std=c++20 -O2 -pedantic-errors src/deploy.cpp -o build/deploy.exe
} finally {Pop-Location}
