<#
Veroeffentlicht eine neue Version der OpenLoco Netplay Edition.

  .\scripts\release.ps1                  # bauen, Selbsttest, committen, taggen, pushen, Release
  .\scripts\release.ps1 -Probelauf       # nur bauen und testen, nichts committen oder hochladen
  .\scripts\release.ps1 -OhneSelbsttest  # Selbsttest auslassen (nur im Notfall / auf Zuruf)
  .\scripts\release.ps1 -Hauptversion 5  # neue Hauptnummer (v5.0) statt weiterzuzaehlen
  .\scripts\release.ps1 -Grafik <Ordner> # dazu die HD-Pakete aus <Ordner> als eigene Zip

Ablauf (seit dem Monorepo, 04.12.2026; vorher gitlab\release.ps1 mit denselben Schritten)
 1. Naechste Versionsnummer: hoechster Tag vX.Y -> vX.Y+1 (z.B. v4.11 -> v4.12). Unabhaengig
    von kNetworkVersion (Network.h); die steht im Titelbildschirm als "(Netz N)". Eine neue
    Hauptnummer nur ausdruecklich mit -Hauptversion N (dann vN.0). Der Tag v1.0 gehoert zur
    oeffentlichen V1.0 und stoert das Weiterzaehlen nicht (es zaehlt der hoechste).
 2. Release-Notizen = Abschnitt "## Unveroeffentlicht" (mit oe) oben in CHANGELOG.md (Wurzel).
    Ist er leer, wird abgebrochen: ein Release ohne Beschreibung gibt es nicht.
 3. Versionsnummer in engine\...\Network\MultiplayerVersion.h schreiben, bauen (build.ps1).
 4. Selbsttest (selbsttest.ps1); muss bestehen.
 5. Spielpaket nach C:\OL\_lokal\verteilung\vX.Y (mit BUILD-INFO), Changelog-Abschnitt in
    "## vX.Y - Datum" umbenennen und einen neuen leeren "Unveroeffentlicht" anlegen.
    pdb und exe nach C:\OL\_lokal\pdb-archiv\vX.Y.
 6. Commit "Release vX.Y", annotierter Tag vX.Y, Push (Deploy Key, SSH-Alias github-openloco).
    Ins Repository kommt nur Quelltext - Binaries haelt .gitignore draussen.
 7. Wenn gh angemeldet ist: GitHub-Release mit Notizen und Spiel-Zip im Verteilungs-
    Repository (scripts\verteilung-repo.txt), dazu dasselbe mit pdb im privaten Repository.
    Die Spiel-Zip enthaelt keine pdb und keine BUILD-INFO.txt. Mit -Grafik kommt eine zweite
    Zip dazu (Ordner hd\ mit .hdp/.hdl/.hds, GRAFIK.txt, LICENSE.txt), weil die Pakete ueber
    500 MB gross sind und sich seltener aendern als das Spiel.
 8. MultiplayerVersion.h auf "vX.Y-dev", damit spaetere lokale Builds nicht wie das
    Release aussehen (wird beim naechsten Commit mitgenommen).
#>
param(
    [switch]$Probelauf,
    [switch]$OhneSelbsttest,
    [string]$Spielstand = (Join-Path $env:APPDATA 'OpenLoco\save\selftest-input\aerophobia_2026-11-28.SV5'),
    [int]$Dauerlauf = 0,
    [int]$Hauptversion = 0,
    [string]$Grafik = ''
)

# Nicht 'Stop': git und gh schreiben Statusmeldungen auf stderr, und Windows PowerShell 5.1
# macht daraus bei 'Stop' einen Abbruch, obwohl alles geklappt hat. Externe Programme werden
# ueber $LASTEXITCODE geprueft, wichtige Cmdlets einzeln mit -ErrorAction Stop.
$ErrorActionPreference = 'Continue'
. (Join-Path $PSScriptRoot 'gemeinsam.ps1')
$unreleased = 'Unver' + [char]0x00F6 + 'ffentlicht'
$changelog = Join-Path $Workspace 'CHANGELOG.md'
# Wohin das GitHub-Release mit der Spiel-Zip geht. Eine Zeile "besitzer/repo". Fehlt die
# Datei, bricht das Skript vor dem Veroeffentlichen ab, statt ins Arbeits-Repository zu laden.
$verteilungDatei = Join-Path $PSScriptRoot 'verteilung-repo.txt'

function Stop-Release([string]$grund) {
    Write-Host "ABBRUCH: $grund" -ForegroundColor Red
    exit 1
}

function Set-MultiplayerVersion([string]$version) {
    $text = [IO.File]::ReadAllText($VersionHeader, $Utf8)
    $neu = [regex]::Replace($text, 'kMultiplayerVersion = "[^"]*"', "kMultiplayerVersion = `"$version`"")
    [IO.File]::WriteAllText($VersionHeader, $neu, $Utf8)
}

# --- Voraussetzungen -------------------------------------------------------------
Push-Location $Workspace
try {
    git rev-parse --is-inside-work-tree 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) { Stop-Release "$Workspace ist kein Git-Repository." }
    $remote = git remote get-url origin 2>$null
    if (-not $remote) { Stop-Release "Kein Remote 'origin' eingerichtet." }
    $repoSlug = ([regex]::Match($remote, '[:/]([^/:]+/[^/]+?)(\.git)?$')).Groups[1].Value
    if ($Grafik -and -not (Get-ChildItem $Grafik -Filter *.hdp -ErrorAction SilentlyContinue)) { Stop-Release "Keine HD-Pakete (.hdp) in '$Grafik'." }
    $verteilungSlug = if (Test-Path $verteilungDatei) { ([IO.File]::ReadAllText($verteilungDatei)).Trim() } else { '' }
    if (-not $Probelauf -and -not $verteilungSlug) { Stop-Release "scripts\verteilung-repo.txt fehlt (eine Zeile besitzer/repo des Verteilungs-Repositorys)." }
    if (-not $Probelauf -and (git status --porcelain)) { Stop-Release "Es gibt uncommittete Aenderungen - erst committen, dann veroeffentlichen." }
    # Vor dem Bauen pruefen, nicht erst beim Commit: das erste Release aus dem Monorepo (v4.12)
    # lief durch Bau und Selbsttest und scheiterte dann am fehlenden user.name des frischen Klons.
    if (-not (git config user.name) -or -not (git config user.email)) {
        Stop-Release "Git kennt keinen Namen/keine E-Mail: git config user.name ... und git config user.email <noreply-Adresse> setzen."
    }
    # Experimente (Zweig "experimentell" u. a.) sollen nie versehentlich als Release rausgehen.
    $zweig = (git rev-parse --abbrev-ref HEAD).Trim()
    if (-not $Probelauf -and $zweig -ne 'main') {
        Stop-Release "Releases nur vom Zweig main (aktuell: $zweig). Experimente erst nach main uebernehmen."
    }

    # --- 1. Versionsnummer ---------------------------------------------------------
    $net = Get-NetworkVersion
    if (-not $net) { Stop-Release "kNetworkVersion nicht gefunden." }
    git fetch --tags --quiet origin 2>$null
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
    Write-Host "Neue Version: $version  (Netz $net, Repository $repoSlug)"

    # --- 2. Release-Notizen --------------------------------------------------------
    $clText = [IO.File]::ReadAllText($changelog, $Utf8)
    $m = [regex]::Match($clText, "(?ms)^## $unreleased[^\r\n]*\r?\n(.*?)(?=^## |\z)")
    if (-not $m.Success) { Stop-Release "CHANGELOG.md hat keinen Abschnitt '## $unreleased'." }
    $notizen = $m.Groups[1].Value.Trim()
    if (-not $notizen) { Stop-Release "Der Abschnitt '## $unreleased' in CHANGELOG.md ist leer." }

    # --- 3. Bauen -------------------------------------------------------------------
    $vorher = [IO.File]::ReadAllText($VersionHeader, $Utf8)
    Set-MultiplayerVersion $version
    try {
        & (Join-Path $PSScriptRoot 'build.ps1') -NurBauen
    }
    catch {
        [IO.File]::WriteAllText($VersionHeader, $vorher, $Utf8)
        Stop-Release "Build fehlgeschlagen: $_"
    }

    # --- 4. Selbsttest ---------------------------------------------------------------
    if (-not $OhneSelbsttest) {
        & (Join-Path $PSScriptRoot 'selbsttest.ps1') -Spielstand $Spielstand -Dauerlauf $Dauerlauf
        if ($LASTEXITCODE -ne 0) {
            [IO.File]::WriteAllText($VersionHeader, $vorher, $Utf8)
            Stop-Release "Selbsttest nicht bestanden - kein Release."
        }
    }

    if ($Probelauf) {
        [IO.File]::WriteAllText($VersionHeader, $vorher, $Utf8)
        Write-Host "Probelauf: Build und Selbsttest in Ordnung. $version wuerde jetzt veroeffentlicht." -ForegroundColor Green
        Write-Host "Notizen:"; Write-Host $notizen
        exit 0
    }

    # --- 5. Spielpaket, Changelog, pdb ------------------------------------------------
    $paket = Join-Path $VerteilungDir $version
    $selbsttestText = if ($OhneSelbsttest) { 'AUSGELASSEN' } else { 'bestanden (' + (Get-Date).ToString('dd.MM.yyyy HH:mm') + ')' }
    if (Test-Path $paket) { Remove-Item $paket -Recurse -Force -ErrorAction Stop }
    if (-not (New-Spielordner -Ziel $paket -Selbsttest $selbsttestText)) { Stop-Release "Spielpaket $paket konnte nicht geschrieben werden." }

    $datum = (Get-Date).ToString('yyyy-MM-dd')
    $clNeu = $clText.Substring(0, $m.Index) + "## $unreleased`r`n`r`n## $version - $datum`r`n`r`n" + $notizen + "`r`n`r`n" + $clText.Substring($m.Index + $m.Length)
    [IO.File]::WriteAllText($changelog, $clNeu, $Utf8)

    $archiv = Join-Path $PdbArchiv $version
    New-Item -ItemType Directory -Force $archiv | Out-Null
    Copy-Item (Join-Path $ReleaseDir 'OpenLoco.pdb') $archiv -Force -ErrorAction Stop
    Copy-Item (Join-Path $ReleaseDir 'OpenLoco.exe') $archiv -Force -ErrorAction Stop
    Write-Host "pdb archiviert: $archiv"

    # --- 6. Commit, Tag, Push ---------------------------------------------------------
    git add -A
    # Ueber eine Datei: Windows PowerShell 5.1 reicht Argumente mit Anfuehrungszeichen
    # beschaedigt an externe Programme weiter, und die Notizen enthalten welche.
    $nachricht = Join-Path $env:TEMP "openloco-release-$version.txt"
    [IO.File]::WriteAllText($nachricht, "Release $version`n`n$notizen`n", $Utf8)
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

    # --- 7. Spiel-Zip und GitHub-Release ----------------------------------------------
    # Die Zip geht an Mitspieler: ohne pdb (Funktionsnamen und Quellzeilen der ganzen exe,
    # liegt im pdb-archiv) und ohne BUILD-INFO.txt (Arbeitsinformation). Dazu alle
    # Versionsabschnitte des Changelogs als AENDERUNGEN.txt.
    $spielName = "OpenLoco-Mehrspieler-$version"
    $staging = Join-Path $paket $spielName
    $spielZip = Join-Path $paket "$spielName.zip"
    New-Item -ItemType Directory -Force $staging | Out-Null
    Get-ChildItem $paket | Where-Object { $_.Name -ne $spielName -and $_.Name -notin 'OpenLoco.pdb', 'BUILD-INFO.txt' } |
        Copy-Item -Destination $staging -Recurse -Force -ErrorAction Stop
    $clAlle = [IO.File]::ReadAllText($changelog, $Utf8)
    $abErster = $clAlle.IndexOf('## v')
    if ($abErster -ge 0) { [IO.File]::WriteAllText((Join-Path $staging 'AENDERUNGEN.txt'), "OpenLoco Mehrspieler - Aenderungen`r`n`r`n" + $clAlle.Substring($abErster), $Utf8) }
    Compress-Archive -Path $staging -DestinationPath $spielZip -Force -ErrorAction Stop
    Remove-Item $staging -Recurse -Force
    Write-Host "Spiel-Zip: $spielZip"

    $grafikZip = @()
    if ($Grafik) {
        $grafikName = "OpenLoco-HD-Grafik-$version"
        $staging = Join-Path $paket $grafikName
        New-Item -ItemType Directory -Force (Join-Path $staging 'hd') | Out-Null
        Get-ChildItem $Grafik -File | Where-Object { $_.Extension -in '.hdp', '.hdl', '.hds' } |
            Copy-Item -Destination (Join-Path $staging 'hd') -Force -ErrorAction Stop
        Copy-Item (Join-Path $Workspace 'distribution\GRAFIK.txt') $staging -Force -ErrorAction Stop
        Copy-Item (Join-Path $Workspace 'LICENSE') (Join-Path $staging 'LICENSE.txt') -Force -ErrorAction Stop
        $grafikZip = @(Join-Path $paket "$grafikName.zip")
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::CreateFromDirectory($staging, $grafikZip[0], [IO.Compression.CompressionLevel]::Optimal, $false)
        Remove-Item $staging -Recurse -Force
        Write-Host "Grafik-Zip: $($grafikZip[0]) ($([int]((Get-Item $grafikZip[0]).Length / 1MB)) MB)"
    }

    # Nicht ueber PATH suchen: ein Terminal, das vor der gh-Installation geoeffnet wurde,
    # kennt den Ordner nicht.
    $gh = (Get-Command gh -ErrorAction SilentlyContinue).Source
    if (-not $gh -and (Test-Path 'C:\Program Files\GitHub CLI\gh.exe')) { $gh = 'C:\Program Files\GitHub CLI\gh.exe' }
    $ghOk = $false
    if ($gh) { & $gh auth status 2>$null | Out-Null; $ghOk = ($LASTEXITCODE -eq 0) }
    if ($ghOk) {
        $notizDatei = Join-Path $paket 'notizen.md'
        [IO.File]::WriteAllText($notizDatei, $notizen, $Utf8)
        & $gh release create $version $spielZip @grafikZip --repo $verteilungSlug --title "OpenLoco Mehrspieler $version" --notes-file $notizDatei
        if ($LASTEXITCODE -ne 0) { Write-Host "GitHub-Release konnte nicht angelegt werden - Tag und Push sind trotzdem erfolgt." -ForegroundColor Yellow }
        # Das Arbeits-Repository bekommt dasselbe Release mit der passenden pdb (der
        # Quellcode ist dort ohnehin oeffentlich).
        & $gh release create $version $spielZip @grafikZip (Join-Path $archiv 'OpenLoco.pdb') --repo $repoSlug --title "OpenLoco Mehrspieler $version" --notes-file $notizDatei
        if ($LASTEXITCODE -ne 0) { Write-Host "Release im Arbeits-Repository nicht angelegt (gh-Zugang fuer $repoSlug fehlt?)." -ForegroundColor Yellow }
        Remove-Item $notizDatei -ErrorAction SilentlyContinue
    }
    else {
        Write-Host "gh nicht angemeldet: kein GitHub-Release, nur Tag $version. Die Zip liegt unter $spielZip." -ForegroundColor Yellow
    }

    # --- 8. Folgeversion markieren ----------------------------------------------------
    Set-MultiplayerVersion "$version-dev"
    Write-Host "Fertig: $version veroeffentlicht. Lokale Builds heissen ab jetzt $version-dev." -ForegroundColor Green
}
finally {
    Pop-Location
}
