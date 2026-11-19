# OpenLoco Mehrspieler — Arbeitsstand

Dieses Dokument ist der Arbeitsstand: es beschreibt, was gebaut wurde, warum,
und was offen ist. Daneben liegen `README.md` (wie dieser Ordner nach GitLab
kommt) und `CHANGELOG.md` (was wann geändert wurde). Die Pflegeregeln stehen
in `..\CLAUDE.md`.

**Dieses Dokument wird bei jeder Codeänderung mitgeführt.** Steht hier etwas,
das nicht mehr stimmt, wird es sofort korrigiert — ein veralteter Stand ist
schlimmer als keiner, weil ihm jemand glaubt.

Ziel: funktionierender Zwei-Spieler-Modus für OpenLoco. Beide Spieler teilen
sich **eine** Firma und damit auch das Geld, und beide dürfen bauen, ohne dass
der Host etwas freigeben muss.

---

## Das Grundprinzip

Deterministischer Lockstep. Es werden **Spielbefehle** repliziert, niemals der
Weltzustand. Beide Instanzen rechnen aus demselben Zustand dasselbe aus, und
der Zufallsgenerator (`getGameState().rng`, über `gPrng1()`) ist der Prüfstein:
laufen die beiden Zufallsströme auseinander, sind die Welten auseinander.

Daraus folgt die Regel, an der sich fast jeder Fehler in diesem Projekt
entschieden hat:

> Alles, was aus synchronisiertem Zustand heraus auf beiden Maschinen gleich
> abläuft, ist **Simulation** und muss lokal ausgeführt werden — nicht über
> das Netz. Nur echte Spielereingaben werden repliziert.

Dafür gibt es `GameCommands::WorldSimulationScope` (GameCommands.h/.cpp).
Innerhalb dieses Bereichs geht `doCommand` direkt an `doCommandForReal`, statt
den Befehl in die Netzwerkwarteschlange zu legen. In `OpenLoco.cpp::tickLogic`
umschließt der Bereich Datum, Kacheln, Wellen, Städte, Industrien, Fahrzeuge,
Stationen, Effekte, Animationen, Audio und Titel.

`CompanyManager::update` steht bewusst **außerhalb** dieses Blocks, weil es
auch spielerseitige Arbeit erledigt. Die KI darin öffnet ihren eigenen
`WorldSimulationScope` um `aiThink` (siehe unten).

---

## Was behoben wurde, und warum

### 1. Szenen-Flag wurde nie gesetzt (Grundfehler)

`NetworkClient::processFullState` setzte das `networked`-Flag **nach**
`S5::importSaveToGameState`. Diese Funktion endet aber mit
`GameException::Interrupt`, um den laufenden Tick abzubrechen — alles danach
wurde nie erreicht. Der Client hielt sich die ganze Zeit für Einzelspieler:
eigene Spielgeschwindigkeit, falsche Tick-Behandlung, Einfrieren bei Pause.
Das Flag wird jetzt **vor** dem Import gesetzt.

### 2. Die KI muss auf beiden Seiten denken

Upstream schränkt `aiThink` auf den Host ein, mit der Begründung, die
KI-Befehle würden ohnehin an die Clients geschickt. Das stimmt nicht:
`aiThink` zieht an vierzehn Stellen aus `gPrng1` und schreibt Planungsdaten
direkt in die Company-Struktur. Beides geht nicht über die Leitung. Sobald die
erste KI-Firma dachte, lief der Zufall auseinander — messbar binnen einer
Sekunde.

Jetzt läuft `aiThink` auf jeder Instanz, innerhalb eines
`WorldSimulationScope` (World/CompanyManager.cpp). Geprüft: die KI liest keine
Config, keinen UI-Zustand, keine lokale Firma und fasst `gPrng2` nicht an —
sie ist also deterministisch.

### 3. Weitere behobene Fehler (Auswahl)

- Pause fror beide Seiten ein, weil die Befehlspumpe im vorzeitigen Return von
  `tickLogic` nicht lief.
- `_gameCommandFlags` wurde in `doCommandForReal` nicht gesetzt — veraltete
  Flags ließen Ghost-Prüfungen falsch entscheiden (Gleise kosteten den Client
  nichts).
- Join-Rennen: der Server schickte den **eingereihten** statt des
  **ausgeführten** Befehlsindex; der neue Client übersprang dadurch Befehle
  dauerhaft.
- `receiveGameCommandPacket` kehrte bei Paketen außer der Reihe vorzeitig
  zurück und übersprang `updateLocalTick()`.
- Vorspulen war im Mehrspieler gesperrt und sprang zurück; jetzt auf beiden
  Seiten nutzbar.
- `Ui::Point(x, y)` war in TitleMenu.cpp vertauscht — daher die unbeschriftete
  Box im Titelbildschirm.
- Fehlende Versionsprüfung beim Verbinden.

### 4. Abstürze — drei fehlende Null-Prüfungen (Fehler im Original-OpenLoco)

Alle drei sind auch im Einzelspieler falsch; der Mehrspieler legt sie nur
zuverlässig frei, weil zwischen Klick und Wirkung eine Rundreise liegt.

- **`VehicleRearrange.cpp`**: holte Quell- und Zielfahrzeug per
  `EntityManager::get<>` und griff sofort auf `->getHead()` zu. Der einzige
  Fahrzeugbefehl im Ordner ohne Null-Prüfung. Absturz beim schnellen
  Umhängen mehrerer Wagen.
- **`VehicleList.cpp::sortVehicleList`**: sortiert die Fahrzeugliste in
  `onUpdate` jedes Bild neu, füllt sie aber nur bei Reiter- oder Filterwechsel
  neu. Verschwindet ein Zug (verkauft, oder letzter Wagen weggezogen), zeigt
  eine Zeile ins Leere. Jetzt werden tote Zeilen vor dem Sortieren entfernt,
  plus Null-Prüfung im Vergleicher.
- **`StationWindow.cpp::sortVehicleList`**: dasselbe, und dort sogar
  garantiert — `removeTrainFromList` schreibt absichtlich `EntityId::null` in
  eine Zeile, die der Vergleicher dann dereferenziert hat.

Wichtig bei beiden Sortierungen: die Vergleicher müssen eine **strenge
schwache Ordnung** liefern, sonst läuft `std::sort` selbst über das Ende des
Bereichs hinaus. Nullwerte sortieren deshalb konsistent ans Ende.

### 5. Fahrplan-Beschriftungen (MP-spezifischer Absturz)

Das Fahrzeugfenster merkt sich die Kartenbeschriftungen der Fahrplannummern
als **rohe Offsets** in die globale Fahrplantabelle, und zwar direkt nach
`doCommand`. Im Mehrspieler führt `doCommand` nichts aus — die Offsets
beschreiben die Tabelle von vorher. Kommt der Befehl zurück und verschiebt die
Tabelle, zeigen sie mitten in andere Einträge. Der Zeichencode las dann einen
unsinnigen Fahrplantyp und warf `Invalid order type!` mitten aus dem Rendern,
wo es niemand abfängt — Prozessende ohne Logzeile.

Behoben an drei Stellen: `clearNumDisplayFrames()` wird gerufen, sobald ein
replizierter Befehl die Tabellenlänge ändert (NetworkClient/NetworkServer);
`Viewport.cpp::drawRoutingNumbers` überspringt Offsets außerhalb der Tabelle
und fängt Ausnahmen ab; `generateNumDisplayFrames` schreibt nicht mehr über
das Ende seines `static_vector` hinaus.

Zusätzlich in `VehicleOrderInsert.cpp`: die Bereichsprüfung war um eins
daneben (`>` statt `>=`), wodurch `shiftOrdersRight` `std::rotate` einen
Startzeiger hinter dem eigenen Ende geben konnte. Dazu eine Laufzeitprüfung in
`OrderManager::insertOrder`, weil das dortige `assert` im Release-Build
wegkompiliert ist.

### 6. Geister-Vorschauen — die hartnäckigste Desync-Quelle

Bauvorschauen (`Flags::ghost`) sind rein lokal, sitzen aber als ganz normale
Elemente in der Kachel. Verliert das Baufenster die Buchhaltung über eine
Vorschau, bleibt sie für immer liegen — und verändert dann, was ein später
replizierter Befehl kostet. Eine Haltestelle für 0 statt 174 ist eine
Haltestelle, die auf dieser Seite schon stand.

Warum die Buchhaltung verlorengeht (Verdacht, nicht bewiesen): das Werkzeug
entfernt seine alte Vorschau, bevor es die neue setzt. Im Mehrspieler kommt
dazwischen der echte Bau vom Server an und verändert die Kachel. Der
Entfernen-Befehl findet dann nicht mehr vor, was er erwartet, tut still
nichts — und das Werkzeug hakt die Vorschau trotzdem als erledigt ab.

`World::TileManager::removeAllGhostElements()` läuft vor jedem replizierten
Befehl (NetworkClient.cpp, NetworkServer.cpp) und räumt auf. Schneller
Vorabtest über das flache Elementarray, damit der Normalfall nichts kostet.

**Wichtige Lehre dabei:** nicht jedes Geisterelement darf einfach aus dem
Array gerissen werden.

- **Gleis und Straße**: in sich geschlossen, direktes Entfernen ist in Ordnung.
- **Haltestelle**: nein. Das Setzen markiert zusätzlich die Straße bzw. das
  Gleis darunter mit `hasStationElement` und hebt deren `clearZ` an. Ein
  früherer Versuch, sie direkt zu löschen, hat genau den Desync erzeugt, den
  der Kehraus verhindern sollte. Wird aktuell nur als `GHOST-STRAY` gemeldet.
- **Signal**: wird über den echten Entfernen-Befehl beseitigt. Ein
  Signalelement liegt immer direkt hinter seinem Gleiselement, und dieses
  kennt alle Felder, die `SignalRemovalArgs` braucht. Eine Versuchsobergrenze
  von 32 pro Kachel verhindert eine Endlosschleife, falls der Befehl ablehnt.
  Vom Selbsttest am 18.11.2026 auf beiden Seiten bestätigt.
- **Signal-Vorschau neben einem echten Signal**: der heimtückischste Fall.
  Zeigt das Signalwerkzeug auf die freie Seite eines Gleises, das auf der
  anderen Seite schon ein echtes Signal hat, legt `CreateSignal` die Vorschau
  in das **vorhandene** Element und markiert nur die Seite
  (`isLeftGhost`/`isRightGhost`) — das Element selbst ist kein Geist. Der
  Kehraus fragte nur `isGhost()` und sah sie nie. Nachgewiesen im Selbsttest:
  die Seite blieb liegen, ein danach dort gebautes echtes Signal kostete den
  Host 19 und den Client 0 → `CMD-MISMATCH` auf `cmd=13`. Jetzt erkennt der
  Kehraus solche Seiten und lässt `RemoveSignal` im Ghost-Modus genau diese
  Seite entfernen; das echte Signal bleibt, weil `RemoveSignal` mit
  `Flags::ghost` nur als Geist markierte Seiten anfasst. Log:
  `GHOST-SWEEP: stray signal preview … sides=0x4000 (beside a real signal)`.

### 7. Start über die Kommandozeile hostete die Titelkarte (Fehler im Original)

`openloco.exe host <Datei>` (und genauso `openloco.exe <Datei>`) lud die
Datei, und **im nächsten Bild** lud der Titelbildschirm seine Demo-Karte
darüber. Laden endet immer mit `GameException::Interrupt`; dadurch wurde in
`tick()` das `Intro::state(none)` nach erfolgreichem Start übersprungen, das
Intro blieb in `end2`, und `Intro::updateEnd2()` rief `Title::reset()`. Das
lädt die Titelkarte und löscht obendrein das Flag `networked` — der Host lief
danach mit `networkHost`, aber ohne `networked`, also ohne Vorspul-Bremse und
mit Einzelspieler-Takt. Gefunden über den Selbsttest: der Host erkannte sich
nicht als Netzwerkspiel (`sceneFlags=0x28`), und die Spielerfirma besaß kein
einziges Gleis — es war die Titelkarte mit zwölf KI-Firmen. Jetzt wird das
Intro **vor** dem Start verlassen (`OpenLoco.cpp`, `tick()`). Wer den Server
bisher aus dem Spielmenü geöffnet hat, war nicht betroffen.

### 8. Chatnachrichten trugen ihren Nullterminator mit

Der Sender zählt das abschließende `'\0'` in die Länge, `getText()` nahm die
Länge wörtlich — jede empfangene Nachricht endete auf `'\0'`, über den Server
weitergereicht sogar auf zwei. Im Log unsichtbar, aber jeder Textvergleich
schlug fehl (der Selbsttest-Host verstand das `READY` des Clients nicht).
`Packet.h::chatText()` schneidet jetzt am ersten `'\0'` ab und liest nie über
den Puffer hinaus, egal was `length` behauptet. Was über die Leitung geht,
ist unverändert — Netzwerkversion bleibt 3.

---

## Funktionen, die dazugekommen sind

- **Ping-/Latenzanzeige** in der Zeitleiste neben dem Datum (TimePanel.cpp).
  Blinkt alle 5 Sekunden kurz auf. Gelb mit Zahl = Rückstand in Ticks
  (harmlos), rot `DESYNC` = Welten auseinander.
- **Resync-Knopf**. Entweder auf die rote DESYNC-Anzeige klicken oder im
  Karten-/Chat-Menü „Mit Server neu synchronisieren". Nutzt die vorhandene
  Beitritts-Maschinerie erneut. Erscheint nur beim Client. Getestet und
  funktioniert; dauert ein paar Sekunden, weil der komplette Weltzustand
  übertragen wird.
  Dabei zu beachten: während der Übertragung führt der Client **keine**
  Befehle aus und tickt nicht, sonst gingen sie in der neuen Welt verloren.
  Nach dem Import werden Befehle mit Index <= Schnappschuss-Index verworfen.
  Zeitgrenze 30 Sekunden, damit ein verlorenes UDP-Paket das Spiel nicht
  dauerhaft einfriert.
- **Startguthaben im Mehrspieler ×1,5** (`CompanyManager::getStartingCash`).
  Als Geschenk, nicht als zusätzlicher Kredit — es fallen also keine Zinsen
  darauf an. Zwei Wege: bei Firmengründung (Start über Kommandozeile `host`,
  dort ist der Server vorher offen) und nachträglich in `Network::openServer`
  für Firmen, die noch unberührt sind (Server aus der Leiste geöffnet).
- **Menütext** „Multiplayer Mode" statt „Single Player Mode" unter dem
  Mehrspieler-Knopf. Eigener String 2439 statt Überschreiben des
  Originaltexts; en-GB und de-DE gepflegt, übrige Sprachen fallen auf en-GB
  zurück.

---

## Selbsttest — Host und Client ohne Mitspieler testen

`Network/SelfTest.cpp` spielt die Situationen nach, die bisher Desyncs
verursacht haben, ohne dass jemand am Rechner sitzt. Gestartet wird er mit
`gitlab\selbsttest.ps1` (PowerShell):

```
.\selbsttest.ps1 -Spielstand "C:\Pfad\Karte.SV5"
.\selbsttest.ps1 -Spielstand "F:\Locomotion\Scenarios\Szenario.SC5" -Dauerlauf 20000
```

Das Skript startet Host und Client mit `--selftest <Ticks>`, wartet, bis sich
beide selbst beendet haben, vergleicht danach die beiden Spielstände mit dem
eingebauten `openloco compare` und gibt eine Zusammenfassung aus. Rund
17 000 Ticks sind ein Spieljahr.

**Ablauf.** Der Host steuert, der Client folgt. Abgesprochen wird über ganz
normale Chatnachrichten (`SELFTEST <absender> <befehl>`), das
Netzwerkprotokoll bleibt also unverändert. Zwischen zwei Schritten liegen
600 Ticks. Das ist deutlich mehr als die 240 Ticks, die der Host dem Client
höchstens vorauslaufen darf, und garantiert, dass der Client einen replizierten
Befehl ausgeführt hat, bevor das Ergebnis geprüft wird.

1. Client meldet `READY`. Beide suchen bis zu drei gerade, signalfreie
   Gleisstücke der eigenen Firma („Kandidaten"). Ohne eigene Gleise, z.B. in
   einem frischen Szenario, entfallen alle Signalschritte.
2. **Vergessene Vorschau:** jede Seite setzt eine Signal-Vorschau mit genau den
   Flags des Signalwerkzeugs und merkt sich nichts davon. Dann schickt der Host
   einen harmlosen replizierten Befehl; vorher muss der Kehraus die Vorschau
   auf beiden Seiten entfernen.
3. **Echte Signale:** Host und Client bauen je ein Signal (der Client über die
   Netzwerkwarteschlange) und reißen es wieder ab.
4. **Dauerlauf** (wenn `-Dauerlauf` > 0): Extra-Vorspulen, alle 4000 Ticks
   eine weitere Runde aus Schritt 2 — dann mit laufender KI und mehreren Ticks
   pro Bild.
5. Zwischenstand `checkpoint` wird gespeichert.
6. **Seiten-Vorschau:** echtes Signal links (Host), der Client legt eine
   Vorschau auf die rechte Seite, dann baut der Host rechts ein echtes Signal.
7. Endstand `final` wird gespeichert, beide beenden sich.

Gespeichert wird am Ende eines Ticks, auf beiden Seiten am selben Tick, nach
`%AppData%\OpenLoco\save\selftest\`. Ein Wächter beendet eine hängende Instanz
nach 600 s plus Dauerlauf/50 s.

**Was der Weltvergleich immer meldet, ohne dass es ein Fehler ist.**
`selbsttest.ps1` vergleicht mit `compare -a` und blendet genau diese Felder
aus — jedes ist nachgewiesen lokal:

| Feld | Warum es auf jeder Seite anders ist |
|---|---|
| `var_014A` | Bildzähler, `++` pro Bild in `tick()` |
| `vehiclePreviewRotationFrame` | Drehung der Fahrzeugvorschau im Kauffenster |
| `savedView*`, `lastMapWindow*` | Kamera und Kartenfenster |
| `companies`, Offset 18–21 | `Company::updateCounter`: `updateOwnerStatus()` zählt ihn einmal **pro Bild** hoch und liest ihn nur selbst (alle 128 Bilder ein replizierter Statusbefehl). Beeinflusst die Simulation nicht. Verhalten des Originals. |
| `unkRng` | `gPrng2`, der lokale Zufall für Klang und Anzeige |
| `waves` und Oberflächen-Byte 1, **nur Bit `0x40`** | Wasserwellen: `createWave()` läuft zwar im Simulationstick, würfelt aber mit `gPrng2` und markiert die Oberfläche mit `flag6`, das nur `createWave` und `PaintSurface` lesen. Rein optisch. |

Alles andere ist ein echter Unterschied. Die Gegenprobe — Zwischen- und
Endstand derselben Seite verglichen — meldet zehntausende echte
Abweichungen, der Filter verschluckt also nichts Wesentliches. **Neue
Einträge in diese Liste nur mit Nachweis**, nie nur, weil ein Vergleich
scheitert.

---

## Diagnose — was im Log steht und was es bedeutet

Logs liegen unter `%AppData%\Roaming\OpenLoco\logs\`, pro Start eine Datei.
**Bei einem Problem immer die Logs BEIDER Seiten aufheben** — ein Desync
lässt sich nur im Vergleich finden.

| Marker | Bedeutung |
|---|---|
| `CMD-EXEC` | jeder replizierte Befehl mit Index, Befehls-ID, Tick, Firma, Ergebnis, Geld vorher/nachher und Elementanzahl |
| `CMD-MISMATCH` | derselbe Befehl lieferte auf Host und Client verschiedene Ergebnisse — **die früheste und genaueste Desync-Meldung** |
| `NET-DESYNC` | Zufallsgeneratoren weichen ab; fällt erst auf, wenn die Abweichung einen Würfelwurf erreicht |
| `GHOST-SWEEP` | verwaiste Vorschau gefunden und entfernt (Gleis, Straße, Signal; bei Signalen mit `sides=` und ggf. `(beside a real signal)`) |
| `MP-VERSION` | dritte Zeile jedes Logs: Mehrspieler-Version und Netzwerkversion dieses Builds |
| `GHOST-STRAY` | verwaiste Vorschau gefunden, aber nicht sicher entfernbar (Haltestelle) — Verdachtsfall für den nächsten Mismatch |
| `GHOST-VEHICLE` | Fahrzeugvorschau vor einem replizierten Befehl hochgehoben |
| `TICK-SLOW` | ein Teilschritt eines Ticks brauchte über 250 ms — zeigt Hänger mit Namen |
| `CRASH` / `CRASH-STACK` | Stacktrace mit Funktion und Quellzeile, aufgelöst über die `OpenLoco.pdb` neben der exe |
| `ORDER-INSERT: refused` | Fahrplaneinfügung mit unmöglichem Offset abgelehnt statt Speicher zu zerlegen |
| `NET-DIAG` | pro Sekunde: RTT, Tick-Rückstand, Befehlsindizes, Pakete/s, Desync-Flag |
| `SELFTEST:` | Ablauf des Selbsttests: Kandidaten, Schritte, gesendete Absprachen, gesetzte Vorschauen mit Zustand der Kachel |
| `SELFTEST-RESULT` | ein Prüfpunkt, `PASS` oder `FAIL`, mit dem gesehenen Signalzustand in Klammern. Host und Client prüfen jeweils ihre eigene Welt |
| `SELFTEST-SAVE` | Spielstand für den Weltvergleich geschrieben, mit Tick |
| `SELFTEST-SUMMARY` | letzte Zeile des Selbsttests: Anzahl PASS/FAIL und wie er endete (`done` oder `watchdog`) |
| `CLIENT-STATE` | Client übernimmt den vollständigen Weltzustand (Beitritt oder Resync), mit Tick |
| `Step 1` … `Step 5` | Ablauf eines Verbindungsaufbaus (Empfangsschleife, Connect-Paket, Status). Folgt nach 5 s „Failed to connect to server", war der Server noch nicht offen |
| `MEM-DEBUG` | alle 5 s: Durchläufe der Empfangsschleife, empfangene und gültige Pakete (`Network/NetworkBase.cpp`). Rest einer Untersuchung vom Mai 2026 zu einem vermuteten Speicherleck im Servermodus, deren Ergebnis nirgends festgehalten ist. Normalwerte: rund 2 500–2 900 Durchläufe, gültig = empfangen |

Ausführliche Tick-für-Tick-Protokollierung liegt hinter der Einstellung
`networkDesyncTrace` (Standard aus). Sie schreibt eine Zeile pro Tick, bremst
sichtbar und hat früher über die Logflut Verbindungsabbrüche verursacht.

**Die wichtigste Arbeitsweise in diesem Projekt:** nicht raten, sondern
instrumentieren und beide Logs vergleichen. Jeder Fehler, der hier gefunden
wurde, kam aus einem Logvergleich oder einem Stacktrace. Jede Vermutung ohne
Daten war falsch.

Nützlicher Einzeiler zum Vergleich der Befehlsströme:

```
grep -ao "CMD-EXEC client: idx=[0-9]* cmd=[0-9]* tick=[0-9]* company=[0-9]* result=[A-Za-z0-9()=-]*" client.log | sed 's/client: //' > c.txt
grep -ao "CMD-EXEC server: idx=[0-9]* cmd=[0-9]* tick=[0-9]* company=[0-9]* result=[A-Za-z0-9()=-]*" server.log | sed 's/server: //' > s.txt
diff s.txt c.txt
```

---

## Geänderte Dateien

```
src/OpenLoco/src/OpenLoco.cpp                        Tick-Schleife, WorldSimulationScope, TICK-SLOW, Crash-Diagnose, Selbsttest-Aufrufe, Kommandozeilen-Start, MP-VERSION
src/OpenLoco/src/GameCommands/GameCommands.cpp/.h    WorldSimulationScope, _gameCommandFlags, RNG-Leak-Melder
src/OpenLoco/src/GameCommands/Vehicles/VehicleOrderInsert.cpp
src/OpenLoco/src/GameCommands/Vehicles/VehicleRearrange.cpp
src/OpenLoco/src/GameCommands/Track/CreateTrack.cpp  CREATE-TRACK-FAIL für die fünf stummen Abbruchpfade
src/OpenLoco/src/Map/TileManager.cpp/.h              removeAllGhostElements (inkl. Signal-Seiten-Vorschauen), countUsedElements
src/OpenLoco/src/Map/TreeElement.cpp                 Baumausbreitung als CompanyId::neutral
src/OpenLoco/src/Network/Network.cpp/.h              Version 3, Stats, Resync-Fassade, Startguthaben beim Serverstart, Chat an Selbsttest
src/OpenLoco/src/Network/NetworkClient.cpp/.h        Szenen-Flag, Resync, CMD-MISMATCH, Diagnose
src/OpenLoco/src/Network/NetworkServer.cpp/.h        Ergebnis im Paket, Join-Index, Diagnose
src/OpenLoco/src/Network/Packet.h                    PongPacket, result im GameCommandPacket, chatText (Nullterminator)
src/OpenLoco/src/Network/MultiplayerVersion.h        Mehrspieler-Version, geschrieben von gitlab/release.ps1
src/OpenLoco/src/Ui/Windows/TitleVersion.cpp         Mehrspieler-Version im Titelbildschirm
src/OpenLoco/src/Network/NetworkBase.cpp             MEM-DEBUG-Zähler in der Empfangsschleife
src/OpenLoco/src/Network/SelfTest.cpp/.h             Selbsttest (--selftest), siehe Abschnitt Selbsttest
src/OpenLoco/src/CommandLine.cpp/.h                  Option --selftest
src/OpenLoco/CMakeLists.txt                          SelfTest.cpp/.h, MultiplayerVersion.h eingetragen
src/OpenLoco/src/Vehicles/OrderManager.cpp/.h        insertOrder-Schutz, clearNumDisplayFrames
src/OpenLoco/src/Vehicles/VehicleManager.cpp         removeGhostPlacements, Zustandsprüfsumme
src/OpenLoco/src/Viewport.cpp                        drawRoutingNumbers abgesichert
src/OpenLoco/src/World/CompanyManager.cpp/.h         KI auf beiden Seiten, Startguthaben
src/OpenLoco/src/Ui/Windows/TimePanel.cpp            Ping/DESYNC, Resync, Vorspulen
src/OpenLoco/src/Ui/Windows/TitleMenu.cpp            Point-Argumente, Menütext
src/OpenLoco/src/Ui/Windows/VehicleList.cpp          Sortierung abgesichert
src/OpenLoco/src/Ui/Windows/StationWindow.cpp        Sortierung abgesichert
src/OpenLoco/src/Ui/Windows/Vehicle.cpp              convertGhost im Netzwerk deaktiviert
src/OpenLoco/src/Ui/Windows/BuildVehicle.cpp         lastCreatedVehicleId abgesichert
src/OpenLoco/src/Config.cpp/.h                       networkDesyncTrace, network.enabled ab Werk an
src/OpenLoco/src/Localisation/StringIds.h            2438 multiplayer_mode, 2439 multiplayer_resync
data/language/en-GB.yml, de-DE.yml                   Texte 2438 und 2439
```

---

## Bauen und testen

Visual Studio 2022, Konfiguration **Release / x64**, Build Solution. Ergebnis
landet in `build\windows\Release`. CMake kopiert `data` bei jedem Build dorthin
— wer die exe woandershin kopiert, muss `data` mitnehmen, sonst fehlen
Sprachtexte.

Zum Testen zwei Instanzen auf einem Rechner: `allow_multiple_instances: true`
in `%AppData%\Roaming\OpenLoco\openloco.yml`.

```
openloco.exe host "C:\Pfad\zum\Szenario.SC5"
openloco.exe join 127.0.0.1
```

Diese beiden Werte müssen auf allen Rechnern gleich stehen, weil sie die
Simulation verändern: `companyAIDisabled`, `breakdowns_disabled`.
Netzwerkversion ist **3** — ältere Builds werden beim Verbinden abgelehnt.

Das Auslieferungspaket liegt in `build\windows\Release` (LIESMICH.txt,
LICENSE.txt, CONTRIBUTORS.md, SETUP\openloco.yml). Zweitkopien der
Textdateien, die ein Clean überleben, in `distribution\multiplayer\`.

---

## Versionen und Releases

Versionen heißen `v<Netzwerkversion>.<n>`, z.B. `v3.1`. Die erste Zahl ist
immer `kNetworkVersion` — gleiche erste Zahl heißt: kann zusammen spielen.
Die Nummer steht in `Network/MultiplayerVersion.h`, erscheint unten links im
Titelbildschirm und als `MP-VERSION` im Log. Zwischen zwei Releases heißt der
lokale Stand `vX.Y-dev`.

Veröffentlicht wird ausschließlich mit `gitlab\release.ps1` (siehe
`README.md`): bauen, Selbsttest, Commit, Tag, Push nach
`github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-` (privat) und
GitHub-Release mit Spiel-Zip und pdb-Zip. Release-Notizen sind der Abschnitt
`## Unveröffentlicht` aus `CHANGELOG.md`.

---

## Offen

1. **Dauerlauf mit KI** noch nicht gelaufen. Bisher nur der kurze Selbsttest
   auf der Einsteigerkarte (ohne KI-Firmen). Nächster Schritt:
   `selbsttest.ps1` mit einem Szenario mit KI und `-Dauerlauf 20000` oder
   mehr. Dabei zeigt sich auch, ob die Geister-Runden im Extra-Vorspulen
   bestehen — dort ist die gerade aktive Firma (`_updatingCompanyId`) am
   wenigsten vorhersehbar, und `RemoveSignal` prüft den Gleisbesitzer gegen
   sie (`sub_431E6A`). Schlägt eine Runde fehl, steht `GHOST-SWEEP: giving
   up on` im Log.
2. **Haltestellen-Geister** werden weiterhin nur gemeldet. Dafür muss der
   passende Entfernen-Befehl aus dem Element rekonstruiert werden —
   Bahnhof, Straßenhaltestelle, Flughafen und Hafen jeweils eigener Fall.
   Vorbild: `Ui/Windows/Construction/StationTab.cpp::removeStationGhost`.
   Ein Selbsttest-Fall dafür fehlt ebenfalls noch.
3. **Ursache des Geisterverlusts** im Bauwerkzeug selbst beheben, statt nur
   nachzuräumen.
4. **Schiff platzieren** (`cmd=62`) ist zweimal auf dem Client fehlgeschlagen,
   während der Host es annahm — jeweils nach sauberem Resync, also kein
   Altlast-Desync. Meldung war „Vehicle approaching, or in the way". Seitdem
   loggt `CMD-EXEC` bei Fehlschlag die Fehlertext-Nummer (`FAILED(err=...)`)
   und `GHOST-VEHICLE` meldet hochgehobene Fahrzeugvorschauen. Noch nicht
   wieder aufgetreten.
5. **Falscher Fehlertitel** „Can't rename this company" bei Baufehlern.
   Kosmetisch.
6. **Internet-Spiel ungetestet.** Bisher ausschließlich localhost, also ohne
   echte Latenz und ohne Paketverlust. Host braucht UDP 11754.
   Vorher ansehen: `NetworkBase.cpp::receivePacketLoop` prüft
   `dataSize <= packetSize - sizeof(PacketHeader)` vorzeichenlos — ein
   UDP-Paket kürzer als der Header lässt die Subtraktion überlaufen und geht
   als gültig durch. Steht so auch im Original-OpenLoco (gehört zu Punkt 8);
   auf localhost folgenlos, offen im Internet nicht.
7. **Automatischer Resync** bei `CMD-MISMATCH` wäre möglich, wurde bewusst
   zurückgestellt, bis der Knopf von Hand länger stabil läuft.
8. **Fehlerberichte an OpenLoco**: die drei fehlenden Null-Prüfungen, die
   Offset-Prüfung im Fahrplan und der Kommandozeilen-Start (Abschnitt 7)
   sind echte Fehler im Original und treffen auch den Einzelspieler.
