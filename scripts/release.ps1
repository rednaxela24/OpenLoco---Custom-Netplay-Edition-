<#
Veroeffentlicht eine neue Version des Mehrspieler-Builds.

  .\release.ps1                  # bauen, Selbsttest, committen, taggen, pushen, Release
  .\release.ps1 -Probelauf       # nur bauen und testen, nichts committen oder hochladen
  .\release.ps1 -OhneSelbsttest  # Selbsttest auslassen (nur im Notfall)
  .\release.ps1 -Hauptversion 4  # neue Hauptnummer (v4.0) statt weiterzuzaehlen

Ablauf
 1. Naechste Versionsnummer: hoechster Tag vX.Y -> vX.Y+1 (z.B. v3.4 -> v3.5).
    Seit v3.5 unabhaengig von kNetworkVersion (Network.h). Ob zwei Builds zusammen
    spielen, zeigt die Netzwerkversion; sie steht im Titelbildschirm als "(Netz N)".
    Eine neue Hauptnummer gibt es nur ausdruecklich mit -Hauptversion N (dann vN.0).
 2. Release-Notizen = Abschnitt "## Unveroeffentlicht" (mit oe) oben in CHANGELOG.md.
    Ist er leer, wird abgebrochen: ein Release ohne Beschreibung gibt es nicht.
 3. Versionsnummer in Network\MultiplayerVersion.h schreiben, Release/x64 bauen.
 4. Selbsttest (selbsttest.ps1); muss bestehen.
 5. gitlab\build auffrischen, BUILD-INFO.txt schreiben, Changelog-Abschnitt in
    "## vX.Y - Datum" umbenennen und einen neuen leeren "Unveroeffentlicht" anlegen.
 6. Commit "Release vX.Y", annotierter Tag vX.Y, Push (Deploy Key, SSH-Alias github-openloco).
 7. Wenn gh angemeldet ist: GitHub-Release mit Notizen und Spiel-Zip im Verteilungs-
    Repository (verteilung-repo.txt). Ohne pdb und ohne BUILD-INFO.txt: die Zip geht an
    Mitspieler, die den Code nicht kennen sollen. Die pdb wird lokal unter
    C:\OL\pdb-archiv\vX.Y archiviert (mit der passenden exe), damit CRASH-STACK-Zeilen
    aus Mitspieler-Logs trotzdem aufgeloest werden koennen.
 8. MultiplayerVersion.h auf "vX.Y-dev", damit spaetere lokale Builds nicht wie das
    Release aussehen.
#>
param(
    [switch]$Probelauf,
    [switch]$OhneSelbsttest,
    [string]$Spielstand = (Join-Path $env:APPDATA 'OpenLoco\save\selftest-input\oiloasis_2026-11-23.SV5'),
    [int]$Dauerlauf = 0,
    [int]$Hauptversion = 0
)

# Nicht 'Stop': git und gh schreiben Statusmeldungen auf stderr, und Windows PowerShell 5.1
# macht daraus bei 'Stop' einen Abbruch, obwohl alles geklappt hat. Externe Programme werden
# ueber $LASTEXITCODE geprueft, wichtige Cmdlets einzeln mit -ErrorAction Stop.
$ErrorActionPreference = 'Continue'
$utf8 = New-Object System.Text.UTF8Encoding($false)
$unreleased = 'Unver' + [char]0x00F6 + 'ffentlicht'

$gitlab = $PSScriptRoot
$root = (Resolve-Path (Join-Path $gitlab '..')).Path
$src = Join-Path $root 'src\OpenLoco\src'
$versionHeader = Join-Path $src 'Network\MultiplayerVersion.h'
$networkHeader = Join-Path $src 'Network\Network.h'
$solution = Join-Path $root 'build\windows\openloco.sln'
$releaseDir = Join-Path $root 'build\windows\Release'
$changelog = Join-Path $gitlab 'CHANGELOG.md'
$buildInfo = Join-Path $gitlab 'build\BUILD-INFO.txt'
# Wohin das GitHub-Release mit der Spiel-Zip geht. Eine Zeile "besitzer/repo". Fehlt die
# Datei, bricht das Skript vor dem Veroeffentlichen ab, statt ins Arbeits-Repository zu laden.
$verteilungDatei = Join-Path $gitlab 'verteilung-repo.txt'
$pdbArchiv = Join-Path (Split-Path $root -Parent) 'pdb-archiv'

function Stop-Release([string]$grund) {
    Write-Host "ABBRUCH: $grund" -ForegroundColor Red
    exit 1
}

function Set-MultiplayerVersion([string]$version) {
    $text = [IO.File]::ReadAllText($versionHeader, $utf8)
    $neu = [regex]::Replace($text, 'kMultiplayerVersion = "[^"]*"', "kMultiplayerVersion = `"$version`"")
    [IO.File]::WriteAllText($versionHeader, $neu, $utf8)
}

# --- Voraussetzungen -------------------------------------------------------------
Push-Location $gitlab
try {
    git rev-parse --is-inside-work-tree 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) { Stop-Release "gitlab\ ist kein Git-Repository." }
    $remote = git remote get-url origin 2>$null
    if (-not $remote) { Stop-Release "Kein Remote 'origin' eingerichtet." }
    $repoSlug = ([regex]::Match($remote, '[:/]([^/:]+/[^/]+?)(\.git)?$')).Groups[1].Value
    $verteilungSlug = if (Test-Path $verteilungDatei) { ([IO.File]::ReadAllText($verteilungDatei)).Trim() } else { '' }
    if (-not $Probelauf -and -not $verteilungSlug) { Stop-Release "verteilung-repo.txt fehlt (eine Zeile besitzer/repo des Verteilungs-Repositorys)." }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\amd64\MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) { Stop-Release "MSBuild nicht gefunden." }

    # --- 1. Versionsnummer ---------------------------------------------------------
    $net = [regex]::Match([IO.File]::ReadAllText($networkHeader), 'kNetworkVersion\s*=\s*(\d+)').Groups[1].Value
    if (-not $net) { Stop-Release "kNetworkVersion nicht gefunden." }
    git fetch --tags --quiet origin 2>$null
    # Die Versionsnummer ist seit v3.5 von der Netzwerkversion entkoppelt: Sie zaehlt die
    # Releases (hoechster Tag vX.Y -> vX.Y+1), die Netzwerkversion steht getrennt daneben.
    # Neue Hauptnummer nur ausdruecklich mit -Hauptversion.
    $tags = git tag --list 'v*' | ForEach-Object { if ($_ -match '^v(\d+)\.(\d+)$') { [pscustomobject]@{ Major = [int]$Matches[1]; Minor = [int]$Matches[2] } } }
    $hoechster = $tags | Sort-Object Major, Minor | Select-Object -Last 1
    if ($Hauptversion -gt 0) {
        if ($hoechster -and $Hauptversion -lt $hoechster.Major) { Stop-Release "-Hauptversion $Hauptversion ist kleiner als die vorhandene v$($hoechster.Major).x." }
        $gleich = $tags | Where-Object { $_.Major -eq $Hauptversion } | Sort-Object Minor | Select-Object -Last 1
        $version = if ($gleich) { "v$Hauptversion.$($gleich.Minor + 1)" } else { "v$Hauptversion.0" }
    }
    elseif ($hoechster) {
        $version = "v$($hoechster.Major).$($hoechster.Minor + 1)"
    }
    else {
        $version = "v1.0"
    }
    Write-Host "Neue Version: $version  (Repository $repoSlug)"

    # --- 2. Release-Notizen --------------------------------------------------------
    $clText = [IO.File]::ReadAllText($changelog, $utf8)
    $m = [regex]::Match($clText, "(?ms)^## $unreleased[^\r\n]*\r?\n(.*?)(?=^## |\z)")
    if (-not $m.Success) { Stop-Release "CHANGELOG.md hat keinen Abschnitt '## $unreleased'." }
    $notizen = $m.Groups[1].Value.Trim()
    if (-not $notizen) { Stop-Release "Der Abschnitt '## $unreleased' in CHANGELOG.md ist leer." }

    # --- 3. Bauen -------------------------------------------------------------------
    $vorher = [IO.File]::ReadAllText($versionHeader, $utf8)
    Set-MultiplayerVersion $version
    Write-Host "Baue Release/x64 ..."
    & $msbuild $solution /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo | Select-String -Pattern ' error ' | ForEach-Object { Write-Host $_.Line }
    if ($LASTEXITCODE -ne 0) {
        [IO.File]::WriteAllText($versionHeader, $vorher, $utf8)
        Stop-Release "Build fehlgeschlagen."
    }

    # --- 4. Selbsttest ---------------------------------------------------------------
    if (-not $OhneSelbsttest) {
        & (Join-Path $gitlab 'selbsttest.ps1') -Spielstand $Spielstand -Dauerlauf $Dauerlauf
        if ($LASTEXITCODE -ne 0) {
            [IO.File]::WriteAllText($versionHeader, $vorher, $utf8)
            Stop-Release "Selbsttest nicht bestanden - kein Release."
        }
    }

    if ($Probelauf) {
        [IO.File]::WriteAllText($versionHeader, $vorher, $utf8)
        Write-Host "Probelauf: Build und Selbsttest in Ordnung. $version wuerde jetzt veroeffentlicht." -ForegroundColor Green
        Write-Host "Notizen:"; Write-Host $notizen
        exit 0
    }

    # --- 5. Build-Ordner, BUILD-INFO, Changelog ------------------------------------
    cmd /c (Join-Path $gitlab 'build-auffrischen.cmd') | Out-Null
    if ($LASTEXITCODE -ne 0) { Stop-Release "build-auffrischen.cmd fehlgeschlagen." }

    $exe = Get-Item (Join-Path $releaseDir 'OpenLoco.exe')
    $neueste = Get-ChildItem (Join-Path $root 'src') -Recurse -File -Include *.cpp, *.h, *.hpp | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    $relName = $neueste.FullName.Substring((Join-Path $root 'src').Length + 1)
    $passt = $exe.LastWriteTime -ge $neueste.LastWriteTime
    $info = @"
Build-Information
=================

Version        : $version
Programmdatei  : OpenLoco.exe, gebaut am $($exe.LastWriteTime.ToString('dd.MM.yyyy HH:mm')) (Ortszeit)
Konfiguration  : Release / x64, Visual Studio 2022
Netzwerkversion: $net (Instanzen mit abweichender Netzwerkversion werden abgelehnt;
                 im Titelbildschirm als "(Netz $net)" neben der Version)

Neueste Quelldatei: $relName ($($neueste.LastWriteTime.ToString('dd.MM.yyyy HH:mm')) Ortszeit)

STAND: $(if ($passt) { 'AKTUELL - die Programmdatei ist neuer als jede Quelldatei.' } else { 'VERALTET - es gibt Quelldateien, die neuer sind als die Programmdatei!' })

Selbsttest: $(if ($OhneSelbsttest) { 'AUSGELASSEN' } else { 'bestanden (' + (Get-Date).ToString('dd.MM.yyyy HH:mm') + ')' })

OpenLoco.pdb wird nicht weitergegeben (weder im Repository noch in der Spiel-Zip).
Die zu dieser exe passende liegt lokal unter C:\OL\pdb-archiv\$version, zusammen
mit einer Kopie der exe. Mit ihr lassen sich CRASH-STACK-Zeilen aus Mitspieler-Logs
nachtraeglich aufloesen. Diese Datei (BUILD-INFO.txt) kommt ebenfalls nicht in die Zip.

Inhalt
------
OpenLoco.exe       das Spiel
OpenLoco-Konsole.exe  dieselbe exe mit Terminal-Fenster fuer die Logs (fuer Entwickler)
OpenAL32.dll       Tonbibliothek OpenAL Soft (LGPL), gehoert neben die exe
data\              Sprachdateien und Objekte. Gehoeren neben die exe.
SETUP\openloco.yml vollstaendige kommentierte Konfiguration
LIESMICH.txt       Installations- und Spielanleitung fuer Mitspieler
RECHTE.txt         Rechte an der Netplay Edition (alle Rechte vorbehalten)
LICENSE.txt        MIT-Lizenz von OpenLoco, CONTRIBUTORS.md die Mitwirkenden
LIZENZEN\          Lizenztexte der mitgelieferten Bibliotheken

Nicht enthalten: die Originaldaten von Chris Sawyer's Locomotion. Die braucht
jeder Mitspieler selbst (GOG oder Steam), OpenLoco startet ohne sie nicht.
"@
    [IO.File]::WriteAllText($buildInfo, ($info -replace "`r?`n", "`r`n"), $utf8)

    $datum = (Get-Date).ToString('yyyy-MM-dd')
    $clNeu = $clText.Substring(0, $m.Index) + "## $unreleased`r`n`r`n## $version - $datum`r`n`r`n" + $notizen + "`r`n`r`n" + $clText.Substring($m.Index + $m.Length)
    [IO.File]::WriteAllText($changelog, $clNeu, $utf8)

    # --- 5b. pdb lokal archivieren --------------------------------------------------
    $archiv = Join-Path $pdbArchiv $version
    New-Item -ItemType Directory -Force $archiv | Out-Null
    Copy-Item (Join-Path $releaseDir 'OpenLoco.pdb') $archiv -Force -ErrorAction Stop
    Copy-Item (Join-Path $releaseDir 'OpenLoco.exe') $archiv -Force -ErrorAction Stop
    Write-Host "pdb archiviert: $archiv"

    # --- 6. Commit, Tag, Push ---------------------------------------------------------
    # Das Arbeits-Repository bekommt den kompletten Quellcode (gitlab\quellcode\).
    & (Join-Path $gitlab 'quellcode-spiegeln.ps1')
    git add -A
    # Ueber eine Datei: Windows PowerShell 5.1 reicht Argumente mit Anfuehrungszeichen
    # beschaedigt an externe Programme weiter, und die Notizen enthalten welche.
    $nachricht = Join-Path $env:TEMP "openloco-release-$version.txt"
    [IO.File]::WriteAllText($nachricht, "Release $version`n`n$notizen`n", $utf8)
    git commit --quiet -F $nachricht
    $commitOk = ($LASTEXITCODE -eq 0)
    Remove-Item $nachricht -ErrorAction SilentlyContinue
    if (-not $commitOk) { Stop-Release "git commit fehlgeschlagen." }
    git tag -a $version -m "OpenLoco Mehrspieler $version"
    git push --quiet origin HEAD
    if ($LASTEXITCODE -ne 0) { Stop-Release "git push fehlgeschlagen (Deploy Key?). Commit und Tag liegen lokal." }
    git push --quiet origin $version
    if ($LASTEXITCODE -ne 0) { Stop-Release "Push des Tags $version fehlgeschlagen." }
    Write-Host "Gepusht: $version" -ForegroundColor Green

    # --- 7. GitHub-Release (nur mit angemeldetem gh) --------------------------------
    # Nicht ueber PATH suchen: ein Terminal, das vor der gh-Installation geoeffnet wurde,
    # kennt den Ordner nicht.
    $gh = (Get-Command gh -ErrorAction SilentlyContinue).Source
    if (-not $gh -and (Test-Path 'C:\Program Files\GitHub CLI\gh.exe')) { $gh = 'C:\Program Files\GitHub CLI\gh.exe' }
    $ghOk = $false
    if ($gh) { & $gh auth status 2>$null | Out-Null; $ghOk = ($LASTEXITCODE -eq 0) }
    if ($ghOk) {
        $tmp = Join-Path $gitlab 'release-tmp'
        if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }
        New-Item -ItemType Directory $tmp | Out-Null
        # Bis v3.8 kam die pdb mit in die Zip. Seit v3.9 geht die Zip an Mitspieler, die den
        # Code nicht kennen sollen, und die pdb enthaelt Funktionsnamen und Quellzeilen der
        # ganzen exe. Sie bleibt lokal (pdb-archiv); CRASH-STACK-Zeilen zeigen dann nur
        # Adressen, die sich mit der archivierten pdb aufloesen lassen. BUILD-INFO.txt ist
        # Arbeitsinformation und bleibt ebenfalls draussen.
        $spielZip = Join-Path $tmp "OpenLoco-Mehrspieler-$version.zip"
        $staging = Join-Path $tmp "OpenLoco-Mehrspieler-$version"
        Copy-Item (Join-Path $gitlab 'build') $staging -Recurse -ErrorAction Stop
        Remove-Item (Join-Path $staging 'BUILD-INFO.txt') -ErrorAction SilentlyContinue
        Remove-Item (Join-Path $staging 'OpenLoco.pdb') -ErrorAction SilentlyContinue
        # Die Spieler lesen die Neuerungen, nicht den CHANGELOG im Arbeits-Repository: alle
        # Versionsabschnitte (ohne die Kopfzeilen fuer Entwickler) als AENDERUNGEN.txt in die Zip.
        $clAlle = [IO.File]::ReadAllText($changelog, $utf8)
        $abErster = $clAlle.IndexOf('## v')
        if ($abErster -ge 0) { [IO.File]::WriteAllText((Join-Path $staging 'AENDERUNGEN.txt'), "OpenLoco Mehrspieler - Aenderungen`r`n`r`n" + $clAlle.Substring($abErster), $utf8) }
        Compress-Archive -Path $staging -DestinationPath $spielZip -ErrorAction Stop
        $notizDatei = Join-Path $tmp 'notizen.md'
        [IO.File]::WriteAllText($notizDatei, $notizen, $utf8)
        & $gh release create $version $spielZip --repo $verteilungSlug --title "OpenLoco Mehrspieler $version" --notes-file $notizDatei
        if ($LASTEXITCODE -ne 0) { Write-Host "GitHub-Release konnte nicht angelegt werden - Tag und Push sind trotzdem erfolgt." -ForegroundColor Yellow }
        # Das Arbeits-Repository bekommt dasselbe Release, dazu die passende pdb (es ist privat und
        # enthaelt ohnehin den ganzen Quellcode). Braucht einen gh-Zugang, der auch dieses
        # Repository sieht; ohne ihn nur eine Warnung.
        $arbeitsSlug = 'rednaxela24/OpenLoco---Custom-Netplay-Edition-'
        & $gh release create $version $spielZip (Join-Path $archiv 'OpenLoco.pdb') --repo $arbeitsSlug --title "OpenLoco Mehrspieler $version" --notes-file $notizDatei
        if ($LASTEXITCODE -ne 0) { Write-Host "Release im Arbeits-Repository nicht angelegt (gh-Zugang fuer $arbeitsSlug fehlt?)." -ForegroundColor Yellow }
        Remove-Item $tmp -Recurse -Force
    }
    else {
        Write-Host "gh nicht angemeldet: kein GitHub-Release, nur Tag $version. (Einmalig 'gh auth login' mit dem Repo-Token.)" -ForegroundColor Yellow
    }

    # --- 8. Folgeversion markieren ----------------------------------------------------
    Set-MultiplayerVersion "$version-dev"
    Write-Host "Fertig: $version veroeffentlicht. Lokale Builds heissen ab jetzt $version-dev." -ForegroundColor Green
}
finally {
    Pop-Location
}
