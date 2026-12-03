<#
Baut engine\ (Release / x64) nach C:\OL\_lokal\build\windows und stellt das spielbare Spiel
nach C:\OL\_lokal\verteilung\aktuell (dorthin zeigt die Desktop-Verknuepfung).

  .\scripts\build.ps1               # bauen und Spielordner auffrischen
  .\scripts\build.ps1 -Neu          # CMake neu einrichten (z.B. nach Umzug des Bau-Ordners)
  .\scripts\build.ps1 -NurBauen     # Spielordner nicht anfassen

Beim ersten Mal (kein Bau-Ordner) richtet das Skript CMake ein und installiert OpenAL Soft als
DLL (Triplet engine\cmake\vcpkg-triplets\x64-windows-openal); vcpkg holt die Bibliotheken
dabei selbst, das dauert ein paar Minuten.
#>
param(
    [switch]$Neu,
    [switch]$NurBauen,
    [string]$Selbsttest = 'nicht gelaufen (nur gebaut)'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'gemeinsam.ps1')

$cmake = Get-CMake
$cache = Join-Path $BuildDir 'CMakeCache.txt'
$openal = Join-Path $BuildDir 'vcpkg_openal\x64-windows-openal\bin\OpenAL32.dll'

function Invoke-Configure {
    Write-Host "CMake einrichten: $Engine -> $BuildDir"
    Push-Location $Engine
    try {
        & $cmake --preset windows -B $BuildDir | Select-String -Pattern 'OpenAL|Configuring done|Generating done|Error' | ForEach-Object { Write-Host "  $($_.Line)" }
        if ($LASTEXITCODE -ne 0) { throw "CMake fehlgeschlagen." }
    }
    finally { Pop-Location }
}

if ($Neu -or -not (Test-Path $cache)) {
    New-Item -ItemType Directory -Force $BuildDir | Out-Null
    Invoke-Configure
}
if (-not (Test-Path $openal)) {
    Write-Host "OpenAL als DLL installieren (einmalig) ..."
    $vcpkg = Join-Path $BuildDir '_deps\vcpkg-src\vcpkg.exe'
    & $vcpkg install openal-soft:x64-windows-openal --classic `
        "--overlay-triplets=$(Join-Path $Engine 'cmake\vcpkg-triplets')" `
        "--x-install-root=$(Join-Path $BuildDir 'vcpkg_openal')" | Select-Object -Last 3 | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "vcpkg install openal-soft fehlgeschlagen." }
    # CMake muss den DLL-Ordner einmal sehen (thirdparty\CMakeLists.txt).
    Invoke-Configure
}

$msbuild = Get-MSBuild
if (-not $msbuild) { throw "MSBuild nicht gefunden." }
Write-Host "Baue Release/x64 ..."
$zeilen = & $msbuild $Solution /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
$fehler = $zeilen | Select-String -Pattern ' error |warning C\d+'
$fehler | ForEach-Object { Write-Host $_.Line -ForegroundColor Red }
if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen." }
Write-Host "Gebaut: $(Join-Path $ReleaseDir 'OpenLoco.exe')" -ForegroundColor Green

if (-not $NurBauen) {
    if (New-Spielordner -Ziel $AktuellDir -Selbsttest $Selbsttest) {
        Write-Host "Spielordner aufgefrischt: $AktuellDir" -ForegroundColor Green
    }
    else {
        Write-Host "Spielordner NICHT aufgefrischt: das Spiel laeuft gerade aus $AktuellDir. Spiel schliessen und erneut bauen (oder -NurBauen)." -ForegroundColor Yellow
    }
}
