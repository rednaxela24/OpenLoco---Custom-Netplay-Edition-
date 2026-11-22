# OpenLoco – Custom Netplay Edition

Da der offizielle Hauptzweig von OpenLoco bis heute keinen eigenen
Mehrspielermodus bietet, wurde in diesem Projekt auf Basis einer früheren
OpenLoco-Version ein komplett neuer Multiplayer-Modus entwickelt und integriert.

Zwei Spieler teilen sich **eine** Firma und damit auch das Geld, und beide
dürfen bauen, ohne dass der Host etwas freigeben muss.

## Nur spielen wollen

Unter **Releases** (rechts auf der Repository-Seite) liegt jede Version als
`OpenLoco-Mehrspieler-vX.Y.zip`. Herunterladen, entpacken, `LIESMICH.txt`
folgen. Ältere Versionen bleiben dort ebenfalls zum Download.

- Alle Mitspieler brauchen **dieselbe Netzwerkversion**. Sie steht im
  Titelbildschirm in Klammern: „Multiplayer v3.7 (Netz 5)". Abweichende
  Netzwerkversionen werden beim Verbinden abgelehnt. Bis v3.4 war das Netz 3,
  v3.5 und v3.6 hatten Netz 4, ab v3.7 ist es Netz 5. Am sichersten spielen
  alle mit genau demselben Release.
- Welche Version läuft, steht unten links im Titelbildschirm
  („Multiplayer v3.7 (Netz 5)") und in den ersten Zeilen jedes Logs
  (`MP-VERSION`).
- Nicht enthalten sind die Originaldaten von Chris Sawyer's Locomotion. Die
  braucht jeder Mitspieler selbst (GOG oder Steam).

## Inhalt dieses Repositorys

| Pfad | Zweck |
|---|---|
| `build\` | Der fertige Build des jeweiligen Stands. Anleitung in `build\LIESMICH.txt`. |
| `build\BUILD-INFO.txt` | Version, Baudatum, und ob die Programmdatei zum Quellstand passt. |
| `MULTIPLAYER-STAND.md` | Der Arbeitsstand: Grundprinzip, alle behobenen Fehler mit Begründung, Diagnose-Marker, Selbsttest, geänderte Dateien, offene Punkte. Das Hauptdokument. |
| `CHANGELOG.md` | Was sich in welcher Version geändert hat. Oben `Unveröffentlicht`, darunter die Releases. |
| `selbsttest.ps1` | Startet Host und Client, spielt die bekannten Desync-Fälle durch, vergleicht beide Welten. |
| `release.ps1` | Veröffentlicht eine neue Version (siehe unten). |
| `build-auffrischen.cmd` | Kopiert den aktuellen Build aus `..\build\windows\Release` hierher. |

Dies ist das **private Arbeits-Repository**; es wird nicht geteilt. Geteilt
wird ein eigenes Verteilungs-Repository, das nur die Spiel-Zips und die
Lizenztexte enthält (siehe `MULTIPLAYER-STAND.md`, Abschnitt 22).

Die Symboldatei `OpenLoco.pdb` wird ab v3.9 nicht mehr weitergegeben. Die zu
jedem Release passende liegt lokal unter `C:\OL\pdb-archiv\vX.Y`; mit ihr
lassen sich die `[exe+0x…]`-Angaben in Absturzberichten auflösen.

Der Quellcode liegt lokal unter `C:\OL\OpenLoco-master` und ist nicht Teil
dieses Repositorys.

## Eine neue Version veröffentlichen

    .\release.ps1              # bauen, Selbsttest, committen, taggen, pushen, Release
    .\release.ps1 -Probelauf   # nur bauen und testen

Das Skript

1. bestimmt die nächste Nummer: höchster Tag `vX.Y` → `vX.Y+1` (neue
   Hauptnummer nur mit `-Hauptversion N`),
2. nimmt den Abschnitt `## Unveröffentlicht` aus `CHANGELOG.md` als
   Release-Notizen (bricht ab, wenn er leer ist),
3. schreibt die Nummer ins Spiel, baut Release/x64 und lässt den Selbsttest
   laufen — schlägt der fehl, wird nichts veröffentlicht,
4. frischt `build\` und `BUILD-INFO.txt` auf, committet, setzt den Tag und
   pusht,
5. archiviert pdb und exe unter `C:\OL\pdb-archiv\vX.Y` und legt das
   GitHub-Release mit der Spiel-Zip (ohne pdb, ohne `BUILD-INFO.txt`) im
   Verteilungs-Repository aus `verteilung-repo.txt` an.

Einmalig nötig auf dem Rechner, der veröffentlicht:

- **Push:** Deploy Key dieses Repositorys, SSH-Alias `github-openloco` in
  `%USERPROFILE%\.ssh\config` (Remote:
  `git@github-openloco:rednaxela24/OpenLoco---Custom-Netplay-Edition-.git`).
- **Releases:** `gh auth login` mit einem Fine-grained Token, das nur für
  dieses Repository gilt und *Contents: Read and write* hat. Ohne ihn
  entstehen nur Tags, keine Release-Seiten.

## Pflege

Die Unterlagen werden **bei jeder Codeänderung** mitgeführt, nicht erst vor
dem Veröffentlichen. Die Regeln dazu stehen in `..\CLAUDE.md` im Projektstamm.
Wer hier etwas liest, das nicht mehr stimmt, korrigiert es sofort — ein
veralteter Stand ist schlimmer als keiner, weil ihm jemand glaubt.

## Einstieg für neue Mitarbeitende

1. `MULTIPLAYER-STAND.md` von vorn lesen, mindestens bis einschließlich des
   Abschnitts über die Diagnose-Marker.
2. Den Abschnitt „Offen" ansehen — Punkt 1 ist jeweils das, was als Nächstes
   ansteht.
3. Quelle besorgen, in Visual Studio 2022 als **Release / x64** bauen und
   einmal `selbsttest.ps1` laufen lassen. Wer die Logs beider Seiten einmal
   verglichen hat, versteht den Rest des Dokuments deutlich schneller.
