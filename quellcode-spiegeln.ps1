<#
Spiegelt den kompletten Quellcode aus C:\OL\OpenLoco-master nach gitlab\quellcode\.

Das Arbeits-Repository (rednaxela24/OpenLoco---Custom-Netplay-Edition-, privat) soll alles
enthalten, womit man weiterarbeiten kann: Quellcode, Selbsttest, Skripte, Unterlagen, Build.
Das Verteilungs-Repository (Rednaxela2402/OpenLoco-Netplay) bekommt davon nichts, nur die
Spiel-Zip der Releases. release.ps1 ruft dieses Skript vor jedem Commit auf; von Hand geht es
ebenso.
#>
$ErrorActionPreference = 'Stop'
$gitlab = $PSScriptRoot
$quelle = Split-Path $gitlab -Parent
$ziel = Join-Path $gitlab 'quellcode'
New-Item -ItemType Directory -Force $ziel | Out-Null

# Ordner: vollstaendig gespiegelt. build\ (Kompilate, vcpkg) und der alte Unterordner
# OpenLoco-master\ (eine zweite, veraltete Kopie) bleiben draussen.
foreach ($ordner in @('src', 'data', 'cmake', 'thirdparty', 'distribution', 'scripts')) {
    $von = Join-Path $quelle $ordner
    if (Test-Path $von) {
        robocopy $von (Join-Path $ziel $ordner) /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "robocopy $ordner fehlgeschlagen ($LASTEXITCODE)" }
    }
}
# Projektdateien im Stamm.
foreach ($datei in @('CMakeLists.txt', 'CMakePresets.json', 'vcpkg.json', 'LICENSE', 'CONTRIBUTORS.md', 'README.md', 'CLAUDE.md', 'CHANGELOG.md')) {
    $von = Join-Path $quelle $datei
    if (Test-Path $von) { Copy-Item $von $ziel -Force }
}
$global:LASTEXITCODE = 0
Write-Host "Quellcode gespiegelt nach $ziel"
