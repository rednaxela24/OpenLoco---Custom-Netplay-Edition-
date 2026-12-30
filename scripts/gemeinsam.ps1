<#
Gemeinsame Pfade und Hilfsfunktionen fuer build.ps1, selbsttest.ps1 und release.ps1.
Wird per Dot-Sourcing geladen:  . (Join-Path $PSScriptRoot 'gemeinsam.ps1')

Das Repository findet sich selbst ueber $PSScriptRoot. Alles Schwere liegt ausserhalb von Git
unter einem lokalen Ordner, Standard C:\OL\_lokal; umstellen ueber die Umgebungsvariable
OPENLOCO_LOKAL (z.B. auf einem zweiten Rechner).

  _lokal\build\windows          CMake-/MSBuild-Bau (Release liegt in ...\Release)
  _lokal\verteilung\aktuell     spielbarer Stand des letzten build.ps1 (Desktop-Verknuepfung)
  _lokal\verteilung\vX.Y        Spielpaket und Zip eines Releases
  _lokal\pdb-archiv\vX.Y        pdb und exe eines Releases (CRASH-STACK aufloesen)
#>

$Workspace = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Engine = Join-Path $Workspace 'engine'
$Distribution = Join-Path $Workspace 'distribution'
$Lokal = if ($env:OPENLOCO_LOKAL) { $env:OPENLOCO_LOKAL } else { 'C:\OL\_lokal' }
$BuildDir = Join-Path $Lokal 'build\windows'
$ReleaseDir = Join-Path $BuildDir 'Release'
$Solution = Join-Path $BuildDir 'openloco.sln'
$VerteilungDir = Join-Path $Lokal 'verteilung'
$AktuellDir = Join-Path $VerteilungDir 'aktuell'
$PdbArchiv = Join-Path $Lokal 'pdb-archiv'
$SrcDir = Join-Path $Engine 'src\OpenLoco\src'
$VersionHeader = Join-Path $SrcDir 'Network\MultiplayerVersion.h'
$NetworkHeader = Join-Path $SrcDir 'Network\Network.h'
$Utf8 = New-Object System.Text.UTF8Encoding($false)

function Get-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
}

function Get-CMake {
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -property installationPath
    Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}

function Get-MultiplayerVersion {
    [regex]::Match([IO.File]::ReadAllText($VersionHeader), 'kMultiplayerVersion = "([^"]*)"').Groups[1].Value
}

function Get-NetworkVersion {
    [regex]::Match([IO.File]::ReadAllText($NetworkHeader), 'kNetworkVersion\s*=\s*(\d+)').Groups[1].Value
}

# Stellt einen spielbaren Ordner zusammen: das Spiel aus dem Bau, die Vorlagen fuer Spieler
# aus distribution\, die Lizenzen und eine BUILD-INFO.txt. Ersetzt das fruehere
# build-auffrischen.cmd und das BUILD-INFO von Hand (CLAUDE.md, Regel 4).
# Gibt $false zurueck, wenn die exe im Ziel gesperrt ist (das Spiel laeuft von dort).
function New-Spielordner([string]$Ziel, [string]$Selbsttest) {
    foreach ($pflicht in 'OpenLoco.exe', 'OpenLoco.pdb', 'OpenAL32.dll') {
        if (-not (Test-Path (Join-Path $ReleaseDir $pflicht))) {
            throw "$pflicht fehlt in $ReleaseDir - erst scripts\build.ps1 laufen lassen. (OpenAL32.dll: siehe docs\ENTWICKLER.md)"
        }
    }
    New-Item -ItemType Directory -Force $Ziel | Out-Null
    $zielExe = Join-Path $Ziel 'OpenLoco.exe'
    if (Test-Path $zielExe) {
        try { [IO.File]::Open($zielExe, 'Open', 'ReadWrite', 'None').Dispose() }
        catch { return $false }
    }
    foreach ($datei in 'OpenLoco.exe', 'OpenLoco-Konsole.exe', 'OpenLoco.pdb', 'OpenAL32.dll') {
        $von = Join-Path $ReleaseDir $datei
        if (Test-Path $von) { Copy-Item $von $Ziel -Force -ErrorAction Stop }
    }
    robocopy (Join-Path $ReleaseDir 'data') (Join-Path $Ziel 'data') /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    robocopy (Join-Path $Distribution 'LIZENZEN') (Join-Path $Ziel 'LIZENZEN') /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    $global:LASTEXITCODE = 0
    Copy-Item (Join-Path $Distribution 'LIESMICH.txt') $Ziel -Force
    Copy-Item (Join-Path $Distribution 'README.txt') $Ziel -Force   # kurze englische Anleitung
    Copy-Item (Join-Path $Distribution 'RECHTE.txt') $Ziel -Force
    New-Item -ItemType Directory -Force (Join-Path $Ziel 'SETUP') | Out-Null
    Copy-Item (Join-Path $Distribution 'openloco.yml') (Join-Path $Ziel 'SETUP') -Force
    Copy-Item (Join-Path $Engine 'LICENSE') (Join-Path $Ziel 'LICENSE.txt') -Force
    Copy-Item (Join-Path $Engine 'CONTRIBUTORS.md') $Ziel -Force

    $exe = Get-Item (Join-Path $Ziel 'OpenLoco.exe')
    $neueste = Get-ChildItem (Join-Path $Engine 'src') -Recurse -File -Include *.cpp, *.h, *.hpp |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $relName = $neueste.FullName.Substring((Join-Path $Engine 'src').Length + 1)
    $passt = $exe.LastWriteTime -ge $neueste.LastWriteTime
    $stand = if ($passt) { 'AKTUELL - die Programmdatei ist neuer als jede Quelldatei.' } else { 'VERALTET - es gibt Quelldateien, die neuer sind als die Programmdatei!' }
    $net = Get-NetworkVersion
    $info = @"
Build-Information
=================

Version        : $(Get-MultiplayerVersion)
Programmdatei  : OpenLoco.exe, gebaut am $($exe.LastWriteTime.ToString('dd.MM.yyyy HH:mm')) (Ortszeit)
Konfiguration  : Release / x64, Visual Studio 2022
Netzwerkversion: $net (Instanzen mit abweichender Netzwerkversion werden abgelehnt;
                 im Titelbildschirm als "(Netz $net)" neben der Version)
Quelle         : $Workspace (engine\)
Git-Zweig      : $(git -C $Workspace rev-parse --abbrev-ref HEAD 2>$null) @ $(git -C $Workspace rev-parse --short HEAD 2>$null)

Neueste Quelldatei: $relName ($($neueste.LastWriteTime.ToString('dd.MM.yyyy HH:mm')) Ortszeit)

STAND: $stand

Selbsttest: $Selbsttest

OpenLoco.pdb gehoert exakt zu dieser OpenLoco.exe (derselbe Bau). Sie kommt nicht in die
Spiel-Zip; bei einem Release liegt sie mit der exe unter $PdbArchiv\<Version>.
Diese Datei (BUILD-INFO.txt) kommt ebenfalls nicht in die Zip.
"@
    [IO.File]::WriteAllText((Join-Path $Ziel 'BUILD-INFO.txt'), ($info -replace "`r?`n", "`r`n"), $Utf8)
    return $true
}
