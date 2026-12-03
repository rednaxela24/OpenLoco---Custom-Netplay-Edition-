# Arbeitsregeln für dieses Projekt

OpenLoco mit selbst gebautem Zwei-Spieler-Modus, **erweiterte Reihe (v4.x)**
mit den Extras (Tag/Nacht, Lichter, Routen-Manager, HQ, …). Quelle liegt lokal
unter `C:\OL\OpenLoco-Erweitert`, gebaut wird mit Visual Studio 2022 in
**Release / x64**. Der Ordner selbst ist **kein** Git-Repository; versioniert
wird nur `gitlab\`, ein Worktree des privaten Repositorys auf dem Zweig
**`erweitert`**.

**Zwei Reihen seit 03.12.2026:** `C:\OL\OpenLoco-master` (Zweig `main`) ist die
öffentliche **V1.x** – Original-OpenLoco plus Mehrspieler, ohne Extras
(Abschnitt 34 in MULTIPLAYER-STAND.md des main-Zweigs). Hier, in
`C:\OL\OpenLoco-Erweitert`, geht die Reihe mit Extras weiter (v4.12 …).
Mehrspieler-Fixes gehören in **beide** Ordner. Netzwerkversionen dürfen sich
nie überschneiden: V1.0 hat 16, diese Reihe seit v4.12 die 17; die nächste
Protokolländerung in *irgendeiner* Reihe nimmt die nächste freie Zahl (18).

## Erst lesen, dann arbeiten

Vor der ersten Änderung `gitlab\MULTIPLAYER-STAND.md` lesen. Dort stehen das
Grundprinzip des Netzwerkcodes, jeder bisher behobene Fehler mit Begründung,
die Bedeutung aller Log-Marker und die offenen Punkte. Ohne diesen Stand sind
Änderungen am Netzwerkcode Raten.

## Dokumentation aktuell halten — bei JEDER Änderung

`gitlab\` ist der Ordner, der nach GitLab hochgeladen wird. Er enthält beides:
den fertigen Build zum Spielen (`gitlab\build\`) und die Unterlagen zum
Weiterarbeiten. Alles darin muss jederzeit so stehen, dass **eine andere Person
damit weiterarbeiten kann**, ohne diese Unterhaltung gelesen zu haben.

Nach jeder inhaltlichen Änderung am Code, ohne Nachfrage und ohne Erinnerung:

1. **`gitlab\MULTIPLAYER-STAND.md` fortschreiben.** Was wurde geändert, und
   vor allem *warum* — welches Verhalten war falsch, welche Beobachtung hat
   darauf geführt. Betroffene Dateien in der Dateiliste ergänzen. Erledigte
   Punkte aus dem Abschnitt „Offen" entfernen, neu entstandene aufnehmen.
   Neue Log-Marker in die Tabelle eintragen.
2. **`gitlab\CHANGELOG.md` ergänzen**, ein Eintrag pro Änderung, neueste oben.
   Neue Einträge kommen **immer unter `## Unveröffentlicht`** ganz oben — dieser
   Abschnitt wird beim nächsten Release wörtlich zu dessen Release-Notizen.
3. Ändert sich etwas an Bedienung, Einstellungen oder Netzwerkversion, auch
   `build\windows\Release\LIESMICH.txt` und die Zweitkopie in
   `distribution\multiplayer\` nachziehen.
4. **Nach jedem Neubau** `gitlab\build-auffrischen.cmd` ausführen lassen und
   `gitlab\build\BUILD-INFO.txt` neu schreiben: Baudatum, Netzwerkversion,
   neueste Quelldatei und die Angabe, ob die Programmdatei noch zum Quellstand
   passt. Liegt dort eine Programmdatei, die älter ist als die neueste
   Quelldatei, muss das im Dokument ausdrücklich stehen — sonst gibt jemand
   einen Build weiter, der die dokumentierten Änderungen gar nicht enthält.
   Die Symboldatei `OpenLoco.pdb` gehört dazu und muss exakt zur
   Programmdatei passen, sonst liefern die `CRASH-STACK`-Zeilen keine
   Funktionsnamen und Quellzeilen mehr.

Eine Änderung gilt erst als fertig, wenn die Dokumentation sie abbildet. Lieber
einen Satz zu viel als einen Zusammenhang, den später niemand mehr
rekonstruieren kann.

## Bauen, testen, veröffentlichen

- **Bauen** geht ohne Visual-Studio-Oberfläche: MSBuild (über `vswhere`) auf
  `build\windows\openloco.sln`, `/p:Configuration=Release /p:Platform=x64`.
- **Selbsttest** nach jeder Änderung am Netzwerk- oder Simulationscode:
  `gitlab\selbsttest.ps1 -Spielstand <SV5>`. Startet Host und Client, spielt die
  bekannten Desync-Fälle durch und vergleicht am Ende beide Welten. Details im
  Abschnitt „Selbsttest" von MULTIPLAYER-STAND.md.
- **Versionen** zählen die Releases weiter: `v3.4` → `v3.5` → … Seit v3.5 hängen
  sie **nicht** mehr an der Netzwerkversion (Wunsch des Nutzers). Ob zwei Builds
  zusammen spielen können, entscheidet allein `kNetworkVersion`; der
  Titelbildschirm zeigt sie als „(Netz N)" neben der Version. Eine neue
  Hauptnummer nur auf ausdrücklichen Wunsch (`release.ps1 -Hauptversion N`).
  Die Nummer steht in
  `Network\MultiplayerVersion.h`, wird nur von `gitlab\release.ps1` geschrieben
  und erscheint im Titelbildschirm und als `MP-VERSION` in jedem Log.
- **Releases nur auf Zuruf** des Nutzers. Nach einer größeren, getesteten
  Änderung ein Release *vorschlagen*, aber erst nach ausdrücklichem OK
  `gitlab\release.ps1` ausführen. Es baut, testet, committet, taggt, pusht nach
  GitHub (`rednaxela24/OpenLoco---Custom-Netplay-Edition-`, privat, Deploy Key
  über den SSH-Alias `github-openloco`) und legt — wenn `gh` angemeldet ist —
  das GitHub-Release mit der Spiel-Zip an.
- Ins Repository kommt nur `gitlab\` (Build + Unterlagen). Die `OpenLoco.pdb`
  steckt in der Spiel-Zip des Releases, nicht im Repository — so landen bei
  Abstürzen von Mitspielern Funktionsnamen in deren Log.

## Arbeitsweise

- **Nicht raten, instrumentieren.** Jeder Fehler in diesem Projekt wurde über
  einen Logvergleich oder einen Stacktrace gefunden. Jede Vermutung ohne Daten
  war falsch. Bei einem Desync immer die Logs **beider** Seiten vergleichen;
  der Einzeiler dafür steht in MULTIPLAYER-STAND.md.
- **Netzwerkregel:** was aus synchronisiertem Zustand auf beiden Maschinen
  gleich abläuft, ist Simulation und wird lokal ausgeführt
  (`GameCommands::WorldSimulationScope`). Nur echte Spielereingaben werden
  repliziert. Wer das verletzt, baut einen Desync.
- **Protokolländerungen** erfordern eine Erhöhung von `kNetworkVersion` in
  `Network.h`. Aktuell **17** (seit v4.12; die 16 hat die öffentliche V1.0,
  die nächste ist 18). Die Versionsnummer bleibt davon unberührt.
- Neue Diagnoseausgaben bekommen ein eindeutiges Präfix im Stil der
  vorhandenen (`CMD-MISMATCH`, `GHOST-SWEEP`, `TICK-SLOW`, …) und werden in
  die Tabelle in MULTIPLAYER-STAND.md eingetragen.
- Ausführliche Tick-Protokollierung bleibt hinter `networkDesyncTrace`
  (Standard aus) — sie bremst spürbar und hat schon Verbindungsabbrüche
  verursacht.
- Kommentare im Code erklären das *Warum*, nicht das Was. Besonders bei den
  Stellen, die nur im Mehrspieler schiefgehen.
- Sprache: Deutsch im Gespräch und in der Dokumentation, Englisch in
  Codekommentaren und Logausgaben.
