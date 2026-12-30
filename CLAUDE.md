# Arbeitsregeln für dieses Projekt

OpenLoco mit selbst gebautem Zwei-Spieler-Modus: die **OpenLoco Netplay Edition** (v5.x,
mit Extras wie HD-Grafik, Tag/Nacht, Wetter, Routen-Manager, HQ). Seit dem 04.12.2026 liegt alles in
**diesem einen Git-Repository**, `C:\OL\OpenLoco-Workspace` (seit 07.12.2026 öffentlich:
`rednaxela24/OpenLoco---Custom-Netplay-Edition-`, SSH-Alias `github-openloco`). Gebaut wird
mit Visual Studio 2022 in **Release / x64**.

## Ordner-Karte (verbindlich)

| Ordner | Inhalt |
|---|---|
| `engine\` | Der **eine** C++-Quellcode (OpenLoco + Mehrspieler + Extras). CMake-Projekt. `engine\README-OpenLoco.md` und `engine\CHANGELOG-OpenLoco.md` sind die Dateien des Original-OpenLoco. |
| `mods\custom-buildings\` | Eigene Gebäude-Objekte (`.DAT`), Vorschauen, Python-Werkzeuge. `previews\originals` sind Renderings der Original-Locomotion-Gebäude: **nur lokal, nie veröffentlichen** – per `.gitignore` ausgeschlossen und am 07.12.2026 aus der ganzen Git-Historie entfernt, Kopie in `C:\OL\_lokal\privat-originals`. |
| `docs\` | `MULTIPLAYER-STAND.md` (Netzwerk-Grundprinzip, jeder Fehler mit Begründung, Log-Marker, Offenes), `ENTWICKLER.md` (Aufbau, Zweige, bauen, testen), `bilder\` (Bildschirmfotos für `README.md`), `entwuerfe\` (Konzepte, Symbol-Entwürfe mit Generatoren). |
| `scripts\` | `build.ps1`, `selbsttest.ps1` (mit `-Stoerung` über `netzstoerung.py` auf einer schlechten Leitung), `release.ps1`, gemeinsame Pfade in `gemeinsam.ps1`, Ziel-Repo der Spieler-Releases in `verteilung-repo.txt`. |
| `distribution\` | Vorlagen für das Spielpaket: `LIESMICH.txt` (Spieler-Anleitung, die **einzige** Kopie), `README.txt` (kurze englische Fassung), `RECHTE.txt`, `openloco.yml` (kommentierte Einstellungen), `LIZENZEN\`. Keine `.exe`/`.dll`. |
| Wurzel | `CLAUDE.md`, `README.md`, `CHANGELOG.md` (Release-Notizen der Netplay Edition), `LICENSE`. |

Außerhalb von Git, unter `C:\OL\_lokal\` (umstellbar mit der Umgebungsvariable
`OPENLOCO_LOKAL`): `build\windows\` (CMake-Bau), `verteilung\aktuell\` (spielbarer Stand des
letzten Baus, dorthin zeigt die Desktop-Verknüpfung „OpenLoco Mehrspieler"),
`verteilung\vX.Y\` (Release-Pakete und Zips), `pdb-archiv\vX.Y\` (pdb + exe je Release),
`archiv-alt\` (eingefrorene Ordner von vor dem Monorepo).

## Verbote

- **Keine Kopien alter Stände** im Workspace: kein `backup\`, kein `v1.0-entfernt\`, keine
  zweiten Quellcode-Ordner. Alte Stände liegen in der Git-Historie und in Tags (`git tag`,
  `git show v4.11:engine/...`).
- **Keine Binärdateien committen:** `.exe`, `.dll`, `.pdb`, `.rar`, `.7z`, `.zip`, `.SV5`/`.SC5`
  (Testspielstände), Logs. `.gitignore` fängt das ab, umgehen ist verboten. Ausnahme:
  die Mod-Objekte (`.DAT`) und Bilder unter `mods\` und `docs\entwuerfe\` - sie *sind* der Inhalt -
  sowie die Bildschirmfotos der Startseite unter `docs\bilder\` (klein halten; PNG, bewegte als WebP bis 5 MB).
- **Nichts veröffentlichen ohne ausdrückliches OK** des Nutzers (Push von Releases, GitHub-
  Releases, öffentliche Repos).

## HD-Grafik, Startseite und Trailer

- Die **HD-Pakete** (`.hdp`, `.hdl`, `.hds`, über 500 MB) liegen nie in Git. `release.ps1` legt sie
  aus `C:\OL\_lokal\hd-pack-eigen` (oder `-Grafik <Ordner>`) als Ordner `hd` in die Spiel-Zip: Die Grafik ist
  Teil des Spiels, kein Extra-Download. Auswahl „Original / HD“: Optionen, Reiter „Rendering“ (`hd_world`); **neue Spieler
  starten mit „Original“** (Wunsch vom 30.12.2026: Hauptsache ist der Mehrspieler, auch auf der Startseite). Die
  Werkzeuge, mit denen sie entstehen (`mods\hd-grafik`), gibt es nur auf dem Zweig `experimentell`.
- Die **Startseite** auf GitHub ist `README.md`. Bewegte Vorschauen sind animierte WebP in `docs\bilder\` (GitHub
  zeigt keine Videodateien aus dem Repository an). Der Player mit Ton ganz oben ist ein `user-attachments`-Link: Den gibt es
  nur, wenn der Nutzer das Video (bis 10 MB) im Browser in ein Textfeld auf github.com zieht. Der ganze Trailer hängt als Datei am Release v5.0, nie in Git.
- Eine eigene Webseite kommt später (Wunsch vom 30.12.2026). Ein fertiger Entwurf liegt unter `C:\OL\_lokal\seite`, der
  Quelltext dazu auf `experimentell` in `docs\seite`. Nicht hochladen ohne Auftrag.

## Zwei Ausgaben, eine davon eingefroren

Die öffentliche **V1.0** (Original-OpenLoco plus Mehrspieler, ohne Extras, MIT) ist
eingefroren: Tag `v1.0`, Zweig `v1` in diesem Repository, Quelltext öffentlich unter
`rednaxela24/OpenLoco-Multiplayer`. Daran wird nur auf ausdrücklichen Wunsch gearbeitet.
Die Netplay Edition hier ist im README jenes Repos als „erscheint demnächst, Open Source"
angekündigt. Ein Export dorthin (`scripts\publish-public.ps1`) wird erst gebaut, wenn das
ansteht - **nie** den Quellcode mit Extras in das V1.0-Repository spiegeln.

**Netzwerkversionen** dürfen sich zwischen den Ausgaben nie überschneiden: V1.0 = 16,
Netplay Edition seit v4.12 = 17; die nächste Protokolländerung nimmt 18.

## Zweige

| Zweig | Zweck |
|---|---|
| `main` | Netplay Edition. **Nur von hier wird veröffentlicht** (`release.ps1` bricht sonst ab). |
| `experimentell` | Unfertiges zum Ansehen (z. B. die HD-Grafik; die Fahrzeuglichter sind seit v4.14 auf `main`). **Nur lokal, nur für die private Nutzung:** seit 07.12.2026 nicht mehr auf GitHub, **nie pushen** (das Repo ist öffentlich), Lizenz dort „Alle Rechte vorbehalten“. Wird gebaut und getestet, aber nie als Release hochgeladen. Fertiges wird nach `main` übernommen, danach `experimentell` wieder auf `main` aufsetzen. **Achtung:** `main` hatte die Lichter in Commit `b6ce003` zurückgenommen und am 10.12.2026 dateiweise wieder übernommen – ein `git merge` zwischen den Zweigen bringt deshalb Falsches mit. Fertige Dateien auf `main` mit `git checkout experimentell -- <Datei>` übernehmen. Umgekehrt Skript-/Doku-Änderungen von `main` genauso dateiweise nach `experimentell` holen, nie `main` hineinmergen (das würde die Lichter dort löschen). |
| `v1` | Eingefrorene V1.0 (siehe unten). |

Vor dem Arbeiten `git branch --show-current` prüfen. Der Spielordner `_lokal\verteilung\aktuell`
zeigt immer den zuletzt gebauten Zweig – `BUILD-INFO.txt` nennt ihn.

## Erst lesen, dann arbeiten

Vor der ersten Änderung am Netzwerk- oder Simulationscode `docs\MULTIPLAYER-STAND.md`
lesen. Ohne diesen Stand sind Änderungen am Netzwerkcode Raten.

## Dokumentation aktuell halten - bei JEDER Änderung

Alles im Repository muss jederzeit so stehen, dass **eine andere Person damit
weiterarbeiten kann**, ohne diese Unterhaltung gelesen zu haben. Nach jeder inhaltlichen
Änderung am Code, ohne Nachfrage:

1. **`docs\MULTIPLAYER-STAND.md` fortschreiben:** was geändert wurde und vor allem *warum*.
   Dateiliste, Abschnitt „Offen" und Log-Marker-Tabelle pflegen.
2. **`CHANGELOG.md` ergänzen**, neueste Einträge immer unter `## Unveröffentlicht` ganz oben
   - dieser Abschnitt wird beim nächsten Release wörtlich zu dessen Release-Notizen.
3. Ändert sich Bedienung, Einstellungen oder Netzwerkversion: `distribution\LIESMICH.txt`
   und ggf. `distribution\openloco.yml` nachziehen.
4. **Nach jedem Bau** schreibt `scripts\build.ps1` den Spielordner samt `BUILD-INFO.txt`
   (Baudatum, Netzwerkversion, neueste Quelldatei, AKTUELL/VERALTET) selbst. Konnte er den
   Ordner nicht auffrischen (Spiel lief), sagt er das - dann nach dem Schließen erneut bauen.
   Die `OpenLoco.pdb` muss exakt zur exe passen, sonst liefern `CRASH-STACK`-Zeilen keine
   Funktionsnamen.

Eine Änderung gilt erst als fertig, wenn die Dokumentation sie abbildet.

## Bauen, testen, veröffentlichen

```
.\scripts\build.ps1                       # bauen nach C:\OL\_lokal\build, Spielordner auffrischen
.\scripts\build.ps1 -Neu                  # CMake neu einrichten
.\scripts\selbsttest.ps1 -Spielstand "$env:APPDATA\OpenLoco\save\selftest-input\aerophobia_2026-11-28.SV5"
.\scripts\release.ps1 -Probelauf          # bauen + Selbsttest, nichts veröffentlichen
.\scripts\release.ps1                     # NUR nach ausdrücklichem OK des Nutzers
```

- Der **Selbsttest** gehört nach jede Änderung am Netzwerk- oder Simulationscode. Er startet
  Host und Client, spielt die bekannten Desync-Fälle durch und vergleicht beide Welten. Er
  kann Autosaves löschen (vom Nutzer akzeptiert).
- **Versionen** zählen Releases (`v4.11` → `v4.12` …), unabhängig von der Netzwerkversion.
  Eine neue Hauptnummer nur auf ausdrücklichen Wunsch (`release.ps1 -Hauptversion N`).
  Die Nummer steht in `engine\src\OpenLoco\src\Network\MultiplayerVersion.h`, wird nur von
  `release.ps1` geschrieben und erscheint im Titelbildschirm und als `MP-VERSION` im Log.
- `release.ps1` baut, testet, packt nach `_lokal\verteilung\vX.Y`, archiviert pdb und exe,
  committet, taggt, pusht und legt mit `gh` die GitHub-Releases an: Spiel-Zip im
  Spieler-Repo (`scripts\verteilung-repo.txt`, ohne pdb), Zip + pdb im Workspace-Repo.

## Arbeitsweise

- **Nicht raten, instrumentieren.** Jeder Fehler in diesem Projekt wurde über einen
  Logvergleich oder einen Stacktrace gefunden. Bei einem Desync immer die Logs **beider**
  Seiten vergleichen.
- **Netzwerkregel:** was aus synchronisiertem Zustand auf beiden Maschinen gleich abläuft,
  ist Simulation und wird lokal ausgeführt (`GameCommands::WorldSimulationScope`). Nur
  echte Spielereingaben werden repliziert. Vorschauen („Geister") gibt es nur bei einem
  Spieler und dürfen nichts an der gemeinsamen Welt ändern.
- **Protokoll- oder Simulationsänderungen** erfordern eine Erhöhung von `kNetworkVersion`
  in `Network.h` (aktuell **17**, nächste **18**, siehe oben).
- Neue Diagnoseausgaben bekommen ein eindeutiges Präfix (`CMD-MISMATCH`, `GHOST-SWEEP`, …)
  und kommen in die Tabelle in `docs\MULTIPLAYER-STAND.md`.
- Ausführliche Tick-Protokollierung bleibt hinter `networkDesyncTrace` (Standard aus).
- Kommentare im Code erklären das *Warum*, nicht das Was.
- Sprache: Deutsch im Gespräch und in der Dokumentation, Englisch in Codekommentaren und
  Logausgaben.
