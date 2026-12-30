# Für Entwickler

Wie man die Netplay Edition baut, testet und veröffentlicht, und wo im Code was liegt. Für das
Warum hinter dem Netzwerkcode – jeder Fehler, jede Entscheidung – ist
[`MULTIPLAYER-STAND.md`](MULTIPLAYER-STAND.md) das Hauptdokument. Für alles am normalen
OpenLoco ist das [OpenLoco-Repository](https://github.com/OpenLoco/OpenLoco) die bessere Quelle.

## Aufbau des Repositorys

Seit dem 04.12.2026 liegt alles in diesem einen Repository: Quellcode, Mods, Unterlagen,
Entwürfe und Skripte. Gespielt wird mit den Zips aus den Releases; Mitspieler bekommen sie aus
dem Verteilungs-Repository (`scripts\verteilung-repo.txt`), ohne Code.

| Pfad | Zweck |
|---|---|
| `engine\` | Der C++-Quellcode (OpenLoco + Mehrspieler + Extras), CMake-Projekt. |
| `mods\custom-buildings\` | Eigene Gebäude-Objekte mit Vorschauen und Python-Werkzeugen. |
| `docs\MULTIPLAYER-STAND.md` | Das Hauptdokument: Grundprinzip des Netzwerkcodes, jeder behobene Fehler mit Begründung, Log-Marker, Selbsttest, offene Punkte. |
| `docs\ENTWICKLER.md` | Diese Datei. |
| `docs\bilder\` | Bildschirmfotos für die Startseite (`README.md`). |
| `docs\entwuerfe\` | Konzepte und Symbol-Entwürfe, mit den Generatoren dazu. |
| `scripts\` | `build.ps1`, `selbsttest.ps1`, `release.ps1` (und `gemeinsam.ps1` mit allen Pfaden). |
| `distribution\` | Vorlagen fürs Spielpaket: `LIESMICH.txt` (Spieler-Anleitung), `openloco.yml`, Lizenzen. |
| `CHANGELOG.md` | Was sich in welcher Version geändert hat. Oben `Unveröffentlicht`, darunter die Releases. |
| `CLAUDE.md` | Arbeitsregeln und Ordner-Karte. |

Bau-Ergebnisse, Symboldateien und Release-Pakete liegen **nicht** im Repository, sondern
unter `C:\OL\_lokal\` (siehe `CLAUDE.md`).

## Zweige und Versionen

| Zweig | Zweck |
|---|---|
| `main` | Die Netplay Edition (v5.x). Nur von hier wird veröffentlicht, Releases als Tags `v3.1` … `v4.12` … |
| `experimentell` | Unfertiges zum Ansehen und Testen, nur lokal und privat (nicht auf GitHub), wird nie als Release hochgeladen. Wie Änderungen zwischen `main` und `experimentell` wandern, steht in `CLAUDE.md`. |
| `v1` | Die eingefrorene öffentliche **V1.0** (Original-OpenLoco plus Mehrspieler, ohne Extras, Tag `v1.0`, öffentlich unter `rednaxela24/OpenLoco-Multiplayer`). |

Ob zwei Builds zusammen spielen, entscheidet allein die Netzwerkversion („(Netz N)“ im
Titelbildschirm). Aktuell: Netplay Edition 17, V1.0 16.

## Bauen (Windows)

Voraussetzung: **Visual Studio 2022** mit „Desktopentwicklung mit C++“. Die Bibliotheken
(SDL3, libpng, OpenAL, yaml-cpp, fmt …) holt vcpkg beim ersten Einrichten selbst.

```
.\scripts\build.ps1            # bauen + Spielordner auffrischen
.\scripts\build.ps1 -Neu       # CMake neu einrichten
.\scripts\build.ps1 -NurBauen  # Spielordner nicht anfassen
```

- Quelle ist `engine\`, gebaut wird nach `C:\OL\_lokal\build\windows` (Release / x64).
  Der Ort steht in `scripts\gemeinsam.ps1`; mit der Umgebungsvariable `OPENLOCO_LOKAL`
  lässt er sich auf einem anderen Rechner umstellen.
- Beim ersten Lauf richtet das Skript CMake ein (`cmake --preset windows`) und installiert
  OpenAL Soft als `OpenAL32.dll` (LGPL: Spieler sollen sie austauschen können).
- Danach liegt das spielbare Spiel mit `BUILD-INFO.txt` in `C:\OL\_lokal\verteilung\aktuell`.
  Läuft das Spiel gerade von dort, bleibt der Ordner stehen, und das Skript sagt es.
- In VS Code baut `Strg+Umschalt+B` über dasselbe Skript (`.vscode\tasks.json`).

Das Ergebnis im Bau-Ordner (`…\Release`): `OpenLoco.exe` (ohne Konsole),
`OpenLoco-Konsole.exe` (dieselbe exe mit Konsolenfenster für die Logs), `OpenLoco.pdb`,
`OpenAL32.dll`, `data\`.

## Testen

**Von Hand, auf einem Rechner:** `allow_multiple_instances: true` in
`%AppData%\OpenLoco\openloco.yml`, dann

```
OpenLoco.exe host "C:\Pfad\zum\Spielstand.SV5"
OpenLoco.exe join 127.0.0.1
```

**Automatisch – der Selbsttest:** startet Host und Client, spielt die bekannten Desync-Fälle
durch (Vorschauen, Signale, Bahnhöfe, Wagen verkaufen, Auftragsbefehle, Fahrplan kopieren,
Ersetzen, ein absichtlicher Desync mit Resync) und vergleicht am Ende beide Welten.

```
.\scripts\selbsttest.ps1 -Spielstand "$env:APPDATA\OpenLoco\save\selftest-input\aerophobia_2026-11-28.SV5"
```

Auf `127.0.0.1` geht nie ein Paket verloren. Vor einem Release deshalb auch einmal über eine
absichtlich schlechte Leitung (8 % Verlust, 90–150 ms, 3 % doppelt; braucht Python):

```
.\scripts\selbsttest.ps1 -Stoerung 8,90,60,3
```

Gut zehn Minuten; am Ende `SELBSTTEST: BESTANDEN` oder die Liste der Fehlschläge. Pflicht
nach jeder Änderung am Netzwerk- oder Simulationscode. Er kann Autosaves löschen.

Zwei Spielstände vergleichen: `OpenLoco-Konsole.exe compare -a host.SV5 client.SV5`.

## Veröffentlichen

**Nur nach ausdrücklichem OK.** Erst prüfen:

```
.\scripts\release.ps1 -Probelauf
.\scripts\release.ps1
.\scripts\release.ps1 -Grafik "C:\Pfad\zu\den\HD-Paketen"    # Grafik nicht aus hd-pack-eigen
```

Ablauf: Version hochzählen (höchster Tag + 1), Notizen aus `## Unveröffentlicht` in
`CHANGELOG.md`, bauen, Selbsttest, Spielpaket und Zip nach `C:\OL\_lokal\verteilung\vX.Y`,
pdb und exe nach `C:\OL\_lokal\pdb-archiv\vX.Y`, Commit, Tag, Push, GitHub-Release mit Zip im
Spieler-Repo und mit Zip + pdb im Workspace-Repo.

## Wo was liegt

| Datei | Aufgabe |
|---|---|
| `engine\src\OpenLoco\src\Network\Network.cpp/.h` | Einstieg: Server öffnen, beitreten, Chat, Ping, `kNetworkVersion` |
| `Network\NetworkServer.cpp`, `NetworkClient.cpp` | Befehle verteilen und im richtigen Tick ausführen, Beitritt, Resync |
| `Network\NetworkBase.cpp`, `NetworkConnection.cpp`, `Socket.cpp`, `Packet.h` | UDP, Empfangs-Thread, Paketformat, Wiederholung verlorener Pakete |
| `Network\DesyncGuard.cpp`, `DesyncReport.cpp` | Weltprüfsumme, Desync-Schnappschüsse, „Alle Logs exportieren“ |
| `Network\SelfTest.cpp` | der Selbsttest |
| `Network\Activity.cpp`, `ExpenseGuard.cpp`, `Upnp.cpp` | Bilanz pro Spieler, Ausgaben-Hinweis, Router-Port |
| `Graphics\DayNight.cpp`, `Lights.cpp`, `LitWindows.cpp`, `VehicleLamps.cpp` | Tag und Nacht, Lichter, Fenster, Fahrzeuglampen |
| `Graphics\HdSprites.cpp/.h` | HD-Grafik: lädt die Pakete aus dem Ordner `hd` neben der exe (`<Objekt>.hdp` Bilder, `.hdl` Fensterlicht, `.hds` Schnee; das Format steht in den Kommentaren) |
| `Graphics\Weather.cpp`, `Audio\WeatherAudio.cpp` | Regen, Schnee, nasse Straßen und Regengeräusch (nur Darstellung, aus dem Spieldatum berechnet) |
| `Ui\Cinema.cpp`, `Ui\Windows\SearchWindow.cpp` | Kinomodus, Suche |
| `Ui\Windows\RouteManager.cpp`, `ToolbarTop.cpp` | Routen-Manager und sein Menü in der Leiste |
| `World\Headquarters.cpp`, `FoodBrands.cpp`, `TownNameLists.cpp` | HQ-Vorteile, Lebensmittel-Marken, Städtelisten |
| `Ui\PixelIcons.cpp` | handgezeichnete Symbole (Entwürfe und Generatoren in `docs\entwuerfe\`) |

## Grundregeln für den Netzwerkcode

- **Beide Rechner rechnen die ganze Welt selbst**, übers Netz gehen nur Spielereingaben.
  Simulation (KI, Zäune, Stadtwachstum) läuft lokal in `GameCommands::WorldSimulationScope`.
- **Vorschauen gibt es nur bei einem Spieler** und dürfen nichts an der gemeinsamen Welt
  verändern – die häufigste Desync-Ursache dieses Projekts.
- Jede Änderung, die Pakete oder die Simulation verändert, braucht eine neue
  `kNetworkVersion` (aktuell 17, nächste 18; die 16 gehört der öffentlichen V1.0).
- Neue Log-Ausgaben bekommen ein Präfix und kommen in die Tabelle in `MULTIPLAYER-STAND.md`.
