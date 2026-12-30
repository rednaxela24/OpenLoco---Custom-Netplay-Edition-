# OpenLoco Mehrspieler — Arbeitsstand

Dieses Dokument ist der Arbeitsstand: es beschreibt, was gebaut wurde, warum,
und was offen ist. Es liegt seit dem 04.12.2026 im Monorepo
`C:\OL\OpenLoco-Workspace` unter `docs\`; daneben stehen `..\README.md`,
`..\CHANGELOG.md` (was wann geändert wurde) und `..\CLAUDE.md` (Pflegeregeln,
Ordner-Karte). Pfade wie `gitlab\…`, `quellcode\` oder `C:\OL\OpenLoco-master` in
älteren Abschnitten beschreiben den Stand ihrer Zeit; heute: Quellcode unter
`engine\`, Skripte unter `scripts\`, Bau unter `C:\OL\_lokal\build`.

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
ist unverändert, die Netzwerkversion blieb damals bei 3 (heute 7).

### 9. Desync-Erkennung griff praktisch nie

Der Client verglich seinen Zufallszustand mit dem des Servers nur, wenn er
**genau** auf dem Tick stand, den der Ping meldete. Ein Client läuft aber fast
immer 2–4 Ticks hinterher. Im ersten Internet-Spiel lagen zwischen Beginn des
Desyncs (Tick ~73195, an `els=` ablesbar) und der Meldung (Tick 76351) über
eine Minute. Jetzt merken sich beide Seiten ihren Zufallszustand am Ende jedes
der letzten 2048 Ticks (`Network/DesyncGuard.cpp`). Der Host prüft jeden Pong,
der Client jeden Ping gegen diese Historie — sofort oder sobald er den Tick
erreicht. Kein Protokollwechsel: der Pong trug Tick und Zufallszustand schon.

Auf einen Desync folgt automatisch: der Host legt einen Tick 300 Ticks in der
Zukunft fest und teilt ihn per Chat-Steuernachricht `SYS SNAPSHOT <tick>` mit;
beide speichern genau dort (`DESYNC-SNAPSHOT`), danach holt sich der Client
eine frische Welt (`AUTO-RESYNC`, abschaltbar mit `mpAutoResync: false`). Ein
`CMD-MISMATCH` löst dasselbe aus. Erkennt nur der Client etwas, meldet er es
mit `SYS DESYNC <tick>`.

**Wichtige Grenze des Zufallsvergleichs** (gefunden mit dem absichtlichen
Desync im Selbsttest): Der Zufallsgenerator ist *eine* feste Zahlenfolge, ein
Desync verschiebt nur die Position darin. Ziehen die beiden Welten danach in
einem Tick unterschiedlich viele Zahlen, können die Positionen wieder
übereinanderfallen — der Zufall stimmt dann wieder, die Welten bleiben
verschieden. Im Test geschah das sechs Ticks nach der Einschleusung. Darum
gilt ein Client nach einem erkannten Desync bis zu seinem Resync als desynchron,
auch wenn spätere Pongs wieder passen. Und darum ist eine Weltprüfsumme für
die nächste Protokolländerung eingeplant; vermutlich erklärt das auch, warum im ersten Internet-Spiel
`els=` 3000 Ticks vor dem Zufall abwich.

Beim Einbau aufgefallen und behoben: `NetworkServer::sendChatMessages` hielt die
Sperre der Chat-Warteschlange, während es die Nachrichten verarbeitete. Die
Antwort auf `SYS DESYNC` sendet selbst eine Nachricht und nimmt dieselbe Sperre
→ `resource deadlock would occur`, der Host blieb stehen. Jetzt wird die
Warteschlange unter der Sperre nur ausgetauscht.

### 10. Ein einzelnes Fenster beendete das ganze Spiel

Wirft das Aktualisieren oder Zeichnen eines Fensters eine Ausnahme, wird jetzt
nur dieses Fenster geschlossen (`WINDOW-CRASH`, `Ui/WindowManager.cpp`). Vorher
lief die Ausnahme bis `main`, der Host zeigte ein Fehlerfenster und stand still,
der Client verlor die Verbindung. Der eigentliche Fehler bleibt damit
sichtbar — im Log und im Selbsttest (`sellcar-host-windows-survived`).

Ebenfalls: Rückfragen (Ja/Nein-Dialoge) liefen in einer eigenen Schleife ohne
Netzwerk. Wer länger als 15 s überlegte, flog raus. `promptTickLoop` hält das
Netzwerk jetzt am Leben.

### 11. Beenden, Speichern, Laden — der tote Original-Pfad (20.11.2026)

Beobachtet im zweiten Internet-Spiel (v3.3): Der Host bekam beim Verlassen eine
endlose Ladeanimation (nur Alt+F4 half), der Client kam über „Beenden" nicht
mehr heraus. Beide Logs zeigen dutzende `cmd=72 name=multiplayerSave` und
`cmd=69`, jeweils mit `Unimplemented game command called`.

Ursache: Für vernetzte Spiele ging `Game.cpp` (Speichern-Rückfrage, Laden,
Beenden) und `ToolbarTop.cpp::prepareSaveGame` in den Ablauf des
Original-Locomotion — Befehl 72 „Mehrspieler-Speichern", danach über
`MultiPlayer::flag_2/3/4` in `Ui.cpp` Befehle 69/70. Keiner davon ist in OpenLoco
umgesetzt: Es passierte nichts, außer dass `flag_2` einen Frame später alle
Fenster schloss. Dazu wurde `loadSaveQuitGame` (21) wie jeder andere Befehl
repliziert: Das „Beenden" des Hosts schickte den Client in den Titelbildschirm,
ohne die Verbindung zu trennen (Client-Log: `scenarioTick=103723` = Titelkarte,
`tickLag=-9966`). Der Host im Titelbildschirm mit offenem Server erzeugte die
`Tick interrupted`-Schleife.

Behoben:
- `doCommand` (GameCommands.cpp) repliziert 21, 69, 70 und 72 nie — Laden,
  Speichern, Beenden entscheidet jeder Spieler für sich.
- Speichern ist im Mehrspieler ein ganz normales lokales Speichern (Rückfrage
  und Menüleiste).
- `Game::returnToTitle`, `Game::quitGame` und `Game::loadGame` (nach Wahl der
  Datei) rufen `Network::leave()`: sendet die Chat-Steuernachricht `SYS BYE`,
  leert beim Host die Chat-Warteschlange einmal, schließt die Verbindung und
  löscht die Netzwerk-Flags. Der Server entfernt einen Client mit `SYS BYE`
  sofort (sonst bremst er 15 s lang auf ihn); der Client schließt bei `SYS BYE`
  vom Host die Verbindung (verzögert in `Network::update`, nie im
  Paket-Handler) und zeigt „Der andere Spieler hat das Spiel verlassen". Die
  Welt bleibt beim Client als Einzelspielerstand offen. Kein Protokollwechsel —
  ein Chattext, die Netzwerkversion blieb damals bei 3. Geht `SYS BYE` verloren, greift wie
  bisher der 15-s-Timeout.
- Nebenbei (Fehler im Original): nach „Speichern" in der Rückfrage ging es
  immer mit „Laden" weiter statt mit dem, wofür die Rückfrage geöffnet war.

Getestet: Der Selbsttest beendet beide Seiten jetzt über `Network::leave`. Der
Host verlässt zuerst; der Client loggt `NET-BYE: the host left the game`. Die
Gegenrichtung (Client verlässt, Host entfernt ihn) ist gebaut, aber noch in
keinem Lauf vorgekommen.

### 12. Absturz nach „Auftrag nach oben" — zwei Fehler zusammen (20.11.2026)

Client-Log: nach `vehicleOrderUp` fünf `THROW-STACK` gleichzeitig aus
`drawRoutingNumbers` (Viewport.cpp) in Threadpool-Threads (paralleles
Zeichnen), danach endete das Log — Prozess tot. Eine Minute später, nach
`vehicleOrderDown`, dieselbe Ausnahme, aber das Spiel überlebte.

- Die Ausnahme („Invalid order type") ist die aus Abschnitt 5: Hoch/Runter/
  Umkehren tauschen Aufträge **unterschiedlicher Größe**, die Tabellenlänge
  bleibt gleich, also wurden die gemerkten Beschriftungs-Offsets nicht
  verworfen. Jetzt auch bei Befehl 75, 76 und 83 (`clearNumDisplayFrames`).
  `drawRoutingNumbers` fing die Ausnahme ohnehin schon ab.
- Tödlich war `logStackTrace` (OpenLoco.cpp): jeder Aufruf macht
  `SymInitialize` … `SymCleanup`, und DbgHelp ist nicht threadsicher. Mehrere
  Threads gleichzeitig → einer räumt DbgHelp unter dem `StackWalk64` des
  anderen ab (Spur im Log: `SymInitialize failed`). Jetzt hinter einer Sperre,
  mit Schutz gegen Wiedereintritt im selben Thread.

### 13. Ordner aus `PathId::save` abgeleitet (20.11.2026)

`PathId::save` ist nicht `%AppData%\OpenLoco\save`, sondern der Ordner, in den
der Spieler zuletzt gespeichert hat (`lastSavePath`). Musik-, Desync- und
Selbsttest-Ordner hingen daran; beim Mitspieler wurde daraus `C:\Users\music`
(Zugriff verweigert) und `C:\Users\Default\desync`. Jetzt fest
`Platform::getUserDirectory()` (= `%AppData%\OpenLoco`) + `music`,
`save\desync`, `save\selftest`.

### 14. Befehle außerhalb eines Ticks liefen beim Client einen Tick zu früh (20.11.2026, Netzwerkversion 4)

Drittes Internet-Spiel, 02:54: Der Client kauft eine Lok für 30 855, die
Ausgaben-Warnung fragt nach. Während der Dialog offen ist, tickt der Client
nicht (der Dialog hat seine eigene Schleife), der Host läuft weiter. Nach 241
Ticks Vorsprung greift die Bremse des Hosts (`kMaxHostLeadTicks = 240`): Er
hält die Simulation an und pumpt nur noch die Befehlswarteschlange
(`OpenLoco.cpp`, Zweig mit `getHostLeadTicks()`). Der Kaufbefehl kommt an und
läuft beim Host **nach** Tick 107486, gestempelt mit 107486. Der Client stand
noch bei 107245, holte auf und führte den Befehl am **Anfang** von Tick
107486 aus (`processGameCommands` direkt nach dem Hochzählen). Das ist ein
ganzer Tick Simulation früher, und `NET-DESYNC` meldet es sofort im selben
Tick. Beide Logs zeigen denselben Befehl, dasselbe Ergebnis und dieselbe
Tick-Nummer. Der Unterschied liegt allein darin, *wann innerhalb* des Ticks
er lief.

Dasselbe gilt für Befehle, die der Host im Pausenzustand ausführt (Pumpe im
Pausen-Zweig), sobald der Client dabei hinterherhinkt.

Neue, einheitliche Bedeutung: **Ein Befehl mit Stempel T läuft auf jeder
Instanz nach dem Ende von Tick T und vor der Simulation von T+1.**
`processGameCommands()` bekommt deshalb immer den zuletzt *fertigen* Tick: im
Tick selbst `getScenarioTicks() - 1`, aus den Pumpen (Pause, Bremse,
`shouldProcessTick` = falsch) `getScenarioTicks()`. Der Host stempelt mit
genau diesem Wert (`NetworkServer::runGameCommands(completedTick)`), der
Client führt Befehle mit Stempel == übergebener Tick aus, wie bisher.

Dazu gehört eine zweite Korrektur: Ping (Host) und Pong (Client) melden den
Zufallszustand **am Tick-Ende** aus der Historie (`DesyncGuard::lookup`),
nicht den aktuellen. Ein nach dem Tick ausgeführter Befehl hat den aktuellen
Zustand schon verändert und hätte sonst einen falschen Alarm ausgelöst.

Die Bedeutung des Stempels hat sich geändert, deshalb ist
**`kNetworkVersion` jetzt 4**. Ein Client mit Netzwerkversion 3 (v3.4 und
älter) würde an einem Host mit Netzwerkversion 4 (ab v3.5) beim ersten Befehl
auseinanderlaufen und wird darum abgelehnt.

Ob die beiden früheren Desyncs „ohne Befehl in der Nähe" (Offen 0 und 0b)
denselben Ursprung haben, ist nicht belegt. Möglich wäre es, wenn der Host
dabei pausiert war oder gebremst hat.

### 15. Nach rund 55 Minuten verschwanden 50 Sekunden Pakete (20.11.2026)

Drittes Internet-Spiel, 03:05:03, 53 Minuten nach dem Beitritt: Der Client
verarbeitet 50 Sekunden lang kein einziges Paket vom Host. Es gibt kein
`NET-DIAG` (das wird nur beim Ping geschrieben) und keine Pongs an den Host,
dessen `clientTick` bleibt bei 132181 stehen. Danach fehlen die Befehle
1138–1147 für immer (`gcLag=10`, Warteschlange leer). Erst der manuelle Resync
holt den Client zurück. Der Host lief normal weiter und empfing sogar noch
Befehle vom Client.

Ursache in `NetworkConnection::checkOrRecordReceivedSequence`
(Original-OpenLoco): Die Duplikat-Erkennung soll sich die letzten 1024
Paketnummern merken. Sie entfernte bei vollem Fenster aber mit `pop_back()`
die eben erst *neueste* Nummer und behielt damit für immer die ersten 1023
Nummern der Verbindung. `sequence_t` ist 16 Bit. Nach 65 536 Paketen, bei
rund 20 Datenpaketen pro Sekunde und Richtung nach etwa 55 Minuten, fangen die
Nummern wieder bei 0 an. Jedes Paket mit der Nummer 0–1022 galt dann als
Duplikat: Der Empfangsfaden **bestätigte** es (der Absender wiederholt es also
nie) und warf es weg. 1023 Pakete zu je 1/20 s ergeben die beobachteten 50
Sekunden. Das trifft beide Richtungen, auch Befehle vom Client zum Host.

Behoben mit `pop_front()`. Neu ist der Zähler `NET-DUP` (verworfene Duplikate
pro Minute; ein paar sind normal, Hunderte nicht). Der Selbsttest setzt
`OPENLOCO_NET_SEQ_START=65000`, beide Seiten beginnen dann knapp unter dem
Überlauf und laufen in den ersten Sekunden darüber. Der alte Fehler hätte dort
die Weltübertragung zerlegt.

Der zweite Hänger im Client-Log um 03:06:41 hat eine andere Ursache: Der Host
hat das Spiel beendet (`Server closed` um 03:06:43), und der Client lief
danach in den Timeout.

### 16. „Songs importieren" warf auf den Desktop und hing (20.11.2026)

Beobachtung des Spielers (Vollbild, `mode: fullscreen` in der openloco.yml):
Nach dem Klick auf „Songs importieren…" landete er auf dem Desktop, ein
Auswahlfenster war nirgends zu sehen, und das Spiel reagierte nicht mehr. Im
Log dieses Laufs (`openloco_2026-11-20_14_22_43.log`) steht nach dem Start
nichts mehr, keine `MUSIC-IMPORT`-Zeile, der Dialog wurde also nie
geschlossen.

Ursache: `GetOpenFileNameW` bekam das Spielfenster als Besitzer
(`GetActiveWindow()`). Im exklusiven Vollbild minimiert SDL das Spielfenster,
sobald es den Fokus verliert, und das passiert, wenn der Dialog erscheint.
Windows blendet aber Fenster aus, deren Besitzer minimiert ist. Der Dialog
verschwand also mit dem Spiel, während der Hauptthread in ihm wartete. Der
Städtelisten-Import (`TownNameLists.cpp`) hatte denselben Fehler.

Behoben:
- Beide Dialoge haben keinen Besitzer mehr (`hwndOwner = nullptr`) und
  erscheinen als eigenes Fenster auf dem Desktop. Danach holt
  `Ui::bringToFront()` (neu in `Ui.cpp`) das Spiel zurück und stellt es wieder
  her, falls es minimiert war.
- Der Musikimport läuft auf einem eigenen Thread
  (`MusicImport::startImport`). Vorher blockierte der offene Dialog den
  Hauptthread, im Netzwerkspiel standen damit beide still. Ein Import zur Zeit:
  Solange einer läuft, sind beide Knöpfe ausgegraut (Jukebox und Optionen →
  Audio). Das ist die Sperre, die der Spieler sich gewünscht hat. Das Ergebnis
  holt `MusicJukebox::pollImport()` einmal pro Bild im Hauptthread ab
  (`OpenLoco.cpp`, nach `WindowManager::update`): Musik neu laden, Fenster
  auffrischen, Meldung zeigen. Die `MUSIC-IMPORT`-Zeilen sammelt der Thread
  und erst der Hauptthread schreibt sie ins Log, denn der Logger ist nicht für
  zwei Threads gebaut. Der Thread ist abgelöst (`detach`): Beendet jemand das
  Spiel bei offenem Dialog, endet der Prozess einfach.
- Der Städtelisten-Import blockiert weiterhin. Er läuft nur im
  Szenario-Editor, nie im Netzwerkspiel.

Noch nicht von einem Menschen im Vollbild angeklickt (Stand des Builds).

---

### 17. Schiffe drehten Kreise statt zum Hafen zu fahren (20.11.2026, Netzwerkversion 5)

Im dritten Internet-Spiel „buggten die Schiffe rum". Mit dem Autosave
headless simuliert und die Schiffe mitgeschrieben (Befund in Offen 0c): Alle
drei pendelten endlos zwischen zwei Nachbarfeldern. Ursache ist die
Original-Wegsuche `waterPathfindToTarget`: gierig, höchstens 7 Felder tief,
bewertet nur die Luftlinie zum Ziel. Führt der Weg erst vom Ziel weg (um eine
Landzunge, durch eine Engstelle), landet das Schiff in einem lokalen Minimum.
Kein Mehrspielerfehler, beide Seiten pendelten gleich.

Neu in `VehicleHead.cpp`:
- `findWaterRoute` sucht über das ganze zusammenhängende Wasser der
  Schiffshöhe. Zuerst eine kleine Breitensuche vom Schiff (bis 4096 Felder):
  ist das Gewässer damit erschöpft, ohne das Ziel zu treffen, ist es
  unerreichbar, ohne das Meer am Ziel abzusuchen. Sonst A* vom Ziel zurück zum
  Schiff (bis 65536 Felder); der Vorgänger des Schiffsfelds ist der nächste
  Schritt. Gleiche Befahrbarkeit wie im Original (gleiche Wasserhöhe, nichts
  darauf gebaut). Felder mit anderen Schiffen werden zuerst gemieden, im
  zweiten Durchgang zugelassen, damit sich zwei Schiffe in einem schmalen
  Kanal nicht für immer blockieren.
- `waterPathfind` nimmt diesen Schritt; ist das Nachbarfeld das Hafenfeld,
  kommt wie im Original der Anlegepunkt. Die Original-Suche bleibt als
  Rückfall, wenn das Ziel an Land liegt (Hafen gerade belegt, dann zielt das
  Original auf das Stationsschild; Wegpunkt am Ufer), wenn eine Grenze
  erreicht ist oder das Schiff schon auf dem Zielfeld steht.
- Wasser einer anderen Höhe am Ziel gilt sofort als unerreichbar, Schiffe
  wechseln die Höhe nie.
- Unerreichbar: neue Meldung `MessageType::shipNoWaterRoute` (32, Text 2474,
  „… findet keinen Wasserweg nach …"), dedupliziert pro Schiff und Hafen, und
  einmalig `SHIP-PATH` im Log. Gepostet für alle Spielerfirmen
  (`isPlayerCompany`), nicht nur für die steuernde wie bei
  `unableToLandAtAirport`. Die steuernde Firma kann auf Host und Client
  verschieden sein, eine nur einseitig gepostete Meldung würde die
  Meldungslisten auseinanderlaufen lassen. Das Schiff kreist in dem Fall
  weiter wie bisher, der Spieler muss den Fahrplan oder das Wasser ändern.

Geprüft mit dem Autosave vom 20.11.2026 19:04: Die beiden Schiffe auf Höhe 4
fahren westlich um die Landzunge, legen an Hafen 41 an und fahren weiter zu
Hafen 42. Schiff 113 im Teich auf Höhe 2 meldet Hafen 41 als unerreichbar.
8000 simulierte Ticks dauerten 3,4 s, also kein spürbarer Mehraufwand.

Im Mehrspieler geprüft mit `selbsttest.ps1 -Spielstand
%AppData%\OpenLoco\save\selftest-input\schiffe_2026-11-20.SV5 -Dauerlauf 6000`
(Kopie dieses Autosaves): 198 Befehle auf beiden Seiten gleich, Weltvergleich
Zwischen- und Endstand gleich, `SHIP-PATH` für Schiff 113 auf beiden Seiten im
selben Wortlaut. Der Test meldet trotzdem „nicht bestanden": Die Gleis-Fälle
(`signals-built-c1`, `sideghost-*`) bauen an festen Koordinaten der
Einsteigerkarte und scheitern auf jeder anderen Karte, auf beiden Seiten
gleich. Für diesen Spielstand sind nur Befehlsströme und Weltvergleich
aussagekräftig. Beim ersten Lauf fiel dabei `activeMessageIndex` auf, jetzt
in der Liste der lokalen Felder (siehe Selbsttest).

Die Wegsuche ist Simulation: v4- und v5-Instanzen würden Schiffe
verschieden steuern. Darum **`kNetworkVersion` jetzt 5**. In dieselbe
Version kamen die neuen Spielbefehle 85 und 86 (Fahrplan übernehmen,
Fahrzeug ersetzen, siehe Funktionen), die eine v4-Instanz nicht kennt. v3.6 (Netz 4) und
der nächste Build spielen nicht zusammen.

---

### 18. „Nachricht senden" brachte den Host zum Absturz (20.11.2026)

Im vierten Internet-Spiel (v3.7) klickte der Host im Zeitleisten-Menü auf
„Nachricht senden", das Spiel stürzte sofort ab. Host-Log
`openloco_2026-11-20_20_48_56.log`, 21:52:04 UTC:

```
CRASH: unhandled exception 0xc0000005
CRASH-STACK [0] TimePanel::beginSendChatMessage (TimePanel.cpp:296)
CRASH-STACK [1] Input::dropdownRegisterSelection
```

Zeile 296 las `CompanyManager::getOpponent()->name`. `getOpponent()` liefert
die Firma im zweiten Spieler-Platz (`rawPlayerCompanies()[1]`), und die ist in
unserem Netzwerkspiel oft leer: Der Host-Log meldet beim Gehen des Mitspielers
selbst „no second player company". Im Original-Locomotion hatte jeder Spieler
von Anfang an eine Firma, darum fehlt die Prüfung (wie bei den Null-Prüfungen
in Abschnitt 4). Jetzt steht dort bei leerem Platz „der andere Spieler"
(`StringIds::the_other_player`, wie im Titelmenü-Chat).

Folgeschaden im selben Spiel: Der Client steckte gerade in einem Auto-Resync,
der Host stürzte mitten in der Übertragung ab, darum beim Client
`CLIENT-STATE: resync timed out, 305 of 347 chunks arrived` und
„Connection with server timed out". Das war keine Paketverlust-Frage.

**Noch offen:** Empfangene Chatnachrichten werden nur ins Log geschrieben
(`Network::receiveChatMessage`), nicht angezeigt. Der Absturz ist weg, der
Mitspieler sieht die Nachricht aber nicht. Siehe „Offen".

---

### 19. Viertes Internet-Spiel: Auswertung der Desync-Schnappschüsse (20.11.2026)

Beide Schnappschüsse von Tick 159434 liegen jetzt vor (Host
`save\desync\desync_159434_host.SV5`, Client vom Mitspieler) und wurden mit
`openloco compare -a` verglichen.

- **Hauptbefund:** Auf dem Host stehen 40 Gleiselemente mehr. Alle tragen das
  Flag `aiAllocated` (Flags-Byte `0xA1`) und gehören Firma 4, einer KI. Sie
  bilden eine Trasse von Feld (68,312) bis (61,333). Die KI hat also auf beiden
  Rechnern verschieden geplant.
- **Zeitpunkt:** Die Elementzahl in den `CMD-EXEC`-Zeilen beider Logs ist bis
  Befehl 1412 (Tick 158698) gleich und ab Befehl 1413 (Tick 158740) verschieden
  (Host 176371, Client 176356), danach wächst die Differenz auf 40. Die
  Abweichung begann also gut 400 Ticks, bevor der Zufallsvergleich sie bei
  Tick 159132 meldete, und ohne Befehl dazwischen. Ursache noch offen.
- Nebenbefunde: bei sechs Bäumen das „stirbt"-Bit (`0x80` in Byte 6, Folge
  des auseinandergelaufenen Zufalls), bei neun Stadtstraßen Bit `0x80` in
  Byte 7, und der Firmenstatus (Abschnitt 21).
- **Der vermeintlich doppelte Befehl nach dem Resync war keiner.** Der Client
  importierte die Welt von Tick 159441 (`scenarioTick` nach dem Import) mit
  Befehlsindex 1430, Befehl 1431 kam bei Tick 159495 also zu Recht. Er
  scheiterte beim Client ohne Fehlertext (`err=65535`, `createSignal` fand
  sein Gleisstück nicht), beim Host ging er durch. Entweder fehlte dem
  importierten Spielstand etwas, oder die Welten trennten sich in den 54 Ticks
  bis zum Befehl erneut.

Damit das nächste Mal Daten statt Vermutungen da sind:

- `AI-ACTION`: Im Netzwerkspiel schreibt `CompanyAi.cpp::logAiAction` jede
  KI-Entscheidung mit Tick und Firma ins Log (bisher nur mit
  `DEBUG_AI_CODE`). Das sind wenige Zeilen pro Minute; „Advance to next
  thought id" bleibt draußen, es kommt bei jedem Durchlauf. Der erste
  Unterschied in diesen Zeilen beider Logs zeigt die erste abweichende
  Entscheidung.
- `RESYNC-EXPORT` (Host) und `RESYNC-IMPORTED` (Client) schreiben Tick,
  Befehlsindex, Elementzahl ohne Vorschauen (`countRealElements`) und Geld der
  Firma 0. Gleicher Tick mit verschiedenen Zahlen heißt: die Übertragung war
  nicht treu. Im Selbsttest stimmen beide überein.

---

### 20. Lange Ladezeiten beim Beitreten und beim Resync (20.11.2026, Netzwerkversion 6)

Im vierten Internet-Spiel dauerte ein Beitritt mit Mods über zwei Minuten,
ein Resync von 347 Paketen (1,4 MB) bei 25 ms Ping 17 Sekunden. Zwei
Ursachen, beide behoben:

- **Die Übertragung verlor die meisten Pakete.** `NetworkServer::sendStateToClient`
  legt alle Teilstücke (je 4 KB) in einem Rutsch auf die Leitung. Windows gibt
  einem UDP-Socket ab Werk etwa 64 KB Empfangspuffer, also Platz für rund 16
  Stücke; der Rest fiel beim Empfänger weg und kam erst nach
  `kRedeliverTimeout` (1 s) wieder, erneut alle auf einmal. Das ergibt
  ziemlich genau die gemessenen rund 20 Stücke pro Sekunde. Jetzt:
  `NetworkConnection` lässt höchstens `kMaxPacketsInFlight` = 32 unbestätigte
  Pakete gleichzeitig unterwegs sein, der Rest wartet in `_pendingPackets`
  und geht los, sobald eine Bestätigung einen Platz frei macht (direkt aus
  `receiveAcknowledgePacket`, also im Takt der Rundreise). Zusätzlich setzt
  `Socket.cpp` Sende- und Empfangspuffer auf 4 MB. Im Selbsttest (localhost)
  kamen 747 KB in 69 ms an (`NET-XFER`). Die Reihenfolge bleibt erhalten:
  Wartet ein Paket, wartet alles dahinter auch.
- **Alle Mods gingen jedes Mal komplett mit**, obwohl der Mitspieler 66 der
  71 schon hatte. Neuer Ablauf: Der Client fragt wie bisher mit
  `RequestStatePacket` (Phase 0). Nutzt die Welt eigene Objekte, antwortet der
  Host mit einem `ModListPacket` (neue Paketart `modList`, bis 240 Einträge).
  Der Client prüft jedes mit `ObjectManager::isObjectInstalled` und schickt
  `RequestStatePacket` Phase 1 mit einer Bitmaske der fehlenden zurück. Erst
  dann exportiert der Host; `S5::setObjectsNotToPack` lässt die vorhandenen
  aus dem Paket. Eine beim Client defekte Mod steht nicht im Objektindex,
  zählt also als fehlend und wird durch die Kopie des Hosts ersetzt. Welten
  ohne Mods oder mit mehr als 240 schicken wie bisher sofort alles. Auch ein
  Resync wird dadurch klein, der Client hat die Mods ja schon.

Weil v5 die neue Antwort nicht kennt, ist **`kNetworkVersion` jetzt 6**.
Log: `NET-MODS`, `NET-XFER`, `NET-PACE`.

---

### 21. Bauvorschauen veränderten den Firmenstatus (20.11.2026)

Der Selbsttest nach den Änderungen dieses Abends meldete am Ende genau ein
abweichendes Byte: `companies[0]` Offset 35780 = `0x8BC4`, das ist
`observationTimeout` der Spielerfirma. Derselbe Block (`0x8BB3`–`0x8BC4`,
`observation…`) wich auch im Desync-Schnappschuss des vierten Internet-Spiels
ab. Ursache: `CreateTrack`, `CreateRoad`, `CreateAirport` und `CreatePort`
setzen mit `companySetObservation` die Anzeige „Firma baut gerade bei …" samt
5-Tage-Zähler, sobald sie mit `Flags::apply` laufen. Ausgenommen war nur
`aiAllocated`, nicht `ghost`. Bauvorschauen laufen aber genau so, und sie gibt
es nur auf dem Rechner, auf dem gerade jemand mit dem Bauwerkzeug zielt. Jetzt
setzen Vorschauen den Status nicht mehr. Das Feld ist Anzeige (Firmenliste,
Firmenfenster) und zieht keinen Zufall, hat also den Desync nicht ausgelöst,
verfälschte aber jeden Weltvergleich.

Selbsttest danach (Einsteigerkarte, 20.11.2026 23:13): bestanden, alle 22
Fälle, Welten im Zwischen- und Endstand gleich, `RESYNC-EXPORT` und
`RESYNC-IMPORTED` mit denselben Zahlen. Ein Lauf davor scheiterte an
`signals-built-c1`: Im Client-Fenster kamen nach dem Bau vier echte
`removeSignal` in unregelmäßigen Abständen an, ohne `SELFTEST: … issued`
davor, also nicht aus dem Testplan, sondern von außen (vermutlich Klicks ins
offene Testfenster). In der Wiederholung ohne Eingriff kamen sie nicht.

---

### 22. Weitergabe ohne Spuren zum Code (v3.9, 23.11.2026)

Der Nutzer will das Spiel an jemanden weitergeben, der den Code und die
Arbeitsunterlagen nicht kennen soll. Am echten Stand gemessen, was die
Weitergabe bisher mitschickte:

- **Die pdb** lag seit v3.3 in jeder Spiel-Zip, mit Funktionsnamen und
  Quellzeilen der ganzen exe. Seit v3.9 nicht mehr: `release.ps1` archiviert
  sie lokal unter `C:\OL\pdb-archiv\vX.Y` (mit der passenden exe) und lässt
  sie aus der Zip, ebenso `BUILD-INFO.txt`. `CRASH-STACK`-Zeilen von
  Mitspielern tragen weiter `[exe+0x…]` und lassen sich mit der archivierten
  pdb nachträglich auflösen.
- **Pfade in der exe:** 26 vollständige Quellpfade (`C:\OL\OpenLoco-master\src\…`,
  aus Assert-Texten) und der pdb-Pfad. Jetzt `/d1trimfile:C:\OL\OpenLoco-master`
  für alle Projekte (direkt in `build/windows/src/*/*.vcxproj`, für ein neues
  CMake-Erzeugen in `cmake/OpenLocoCommon.cmake`) und `/PDBALTPATH:OpenLoco.pdb`
  beim Linken (`OpenLoco.vcxproj`, `src/OpenLoco/CMakeLists.txt`). Übrig sind
  relative Dateinamen des öffentlichen OpenLoco und 7 Pfade, die die fertig
  gebaute SDL-Bibliothek aus vcpkg mitbringt (`…\_deps\vcpkg-src\buildtrees\sdl3\…`).
  Die verraten nur den Ordnernamen, nicht den Code; ein eigener SDL-Bau wäre
  unverhältnismäßig. Die Log-Texte bleiben drin, sie sind die Grundlage jeder
  Fehlersuche.
- **Lizenz:** Bisher MIT (rednaxela24) im Repository-Stamm. Jetzt „Alle Rechte
  vorbehalten" für die eigenen Änderungen (`LICENSE`, in der Zip
  `RECHTE.txt`). OpenLocos MIT-Lizenz (`build/LICENSE.txt`) und
  `CONTRIBUTORS.md` bleiben unverändert dabei, wie die MIT-Lizenz es verlangt;
  sie erlaubt die Weitergabe als exe ohne Quellcode.
  **Seit dem 06.12.2026 wieder MIT, und zwar für das ganze Projekt** (Entscheidung
  des Nutzers): `LICENSE` ist der MIT-Text mit beiden Copyright-Zeilen (OpenLoco
  developers, rednaxela24), `RECHTE.txt` in der Zip erklärt das nur noch kurz.
- **Repository:** Das bisherige Repository bleibt das private
  Arbeits-Repository (Doku, Skripte, Historie, Releases v3.3–v3.8 mit pdb).
  Geteilt wird ein **neues** Verteilungs-Repository ohne Historie, das nur
  README, `LICENSE.txt`, `CONTRIBUTORS.md`, `RECHTE.txt` und die Releases
  enthält (Vorlage unter `C:\OL\verteilung`). `release.ps1` legt das
  GitHub-Release dort an; der Name steht in `gitlab\verteilung-repo.txt`.
  Ohne diese Datei bricht das Skript vor dem Veröffentlichen ab. Die Historie
  des alten Repositorys umzuschreiben war damit nicht nötig.
- **Alte Versionen im Verteilungs-Repository:** v3.1–v3.8 wurden am
  23.11.2026 dort zusätzlich als Releases angelegt (Tag auf `main`, Notizen
  = der jeweilige CHANGELOG-Abschnitt, v3.9 bleibt „Latest"). Die Zips sind
  die getesteten Original-Zips aus dem Arbeits-Repository, nur ohne
  `OpenLoco.pdb` und `BUILD-INFO.txt` und mit `RECHTE.txt`. Die exe-Dateien
  sind unverändert und tragen darum noch die Quellpfade, die erst v3.9 kürzt.
- **Nur-Lese-Zugriff für Mitspieler:** Ein Collaborator bei einem persönlichen
  Repository hat immer Schreibrechte, und Rulesets wirken bei privaten
  Repositories nur mit bezahltem Konto; Releases schützen sie gar nicht.
  Darum liegt das Verteilungs-Repository seit 23.11.2026 in der kostenlosen
  Organisation `Rednaxela2402` (`Rednaxela2402/OpenLoco-Netplay`, Base
  permissions „No permission", Forken privater Repositories aus). Mitspieler
  bekommen dort die Rolle **Read** als Outside collaborator. Der `gh`-Token ist
  ein Fine-grained Token mit Resource owner `Rednaxela2402`, nur für dieses
  Repository, *Contents: Read and write*. Das Arbeits-Repository pusht
  weiterhin über den SSH-Deploy-Key und braucht den Token nicht.

---

### 23. Zwei Härtungen ohne Protokollwechsel (v3.9, 23.11.2026)

- **Zu kurze UDP-Pakete** (Offen 6, Fehler auch im Original):
  `NetworkBase.cpp::receivePacketLoop` prüfte `dataSize <= packetSize -
  sizeof(PacketHeader)` vorzeichenlos. Ein Datagramm kürzer als der Kopf ließ
  die Subtraktion überlaufen, jedes `dataSize` bis 65535 ging durch und wurde
  aus dem 4-KB-Puffer gelesen. Jetzt: Mindestlänge des Kopfes und `dataSize <=
  kMaxPacketDataSize`.
- **Selbsttest und `simulate` löschten echte Autosaves** (Offen 4b, zweimal
  passiert): `OpenLoco.cpp::autosave` speichert nicht mehr, wenn
  `--selftest` läuft oder `simulateGame` aktiv ist (`AUTOSAVE-SKIP: not
  autosaving in …`).

---

### 24. Netzwerkversion 7: Weltprüfsumme, Kamera, Absender (v3.9, 23.11.2026)

- **Weltprüfsumme** (`DesyncGuard`): Am Ende jedes 32. Ticks merken sich beide
  Seiten Elementzahl ohne Vorschauen (`countRealElements`), Geld der Firma 0
  und die Zahl der Fahrzeuge. Der Client schickt seine neueste im Pong mit,
  der Host vergleicht mit seinem Verlauf und meldet eine Abweichung als
  `NET-WORLDSUM` mit beiden Werten; danach wie beim Zufalls-Desync
  Schnappschuss und Auto-Resync. Grund: im ersten und vierten Internet-Spiel
  trennten sich die Elementzahlen hunderte bis tausende Ticks, bevor der
  Zufall es zeigte.
- **Kamera:** Ping (Host) und Pong (Client) tragen die Mitte der eigenen
  Hauptansicht in Weltkoordinaten. Damit springt „Zum Mitspieler springen"
  dorthin (`CAMERA-JUMP`).
- **Absender je Befehl:** `GameCommandPacket::sender` (0 = Host). Der Client
  schreibt ihn in `CMD-EXEC … by=`. Grundlage für einen späteren
  Aktivitäts-Ticker.
- **Karten-Ping** braucht kein eigenes Paket: Er geht als Steuerzeile
  `SYS MAPPING x y` über den Chat wie die Desync-Meldungen (`MAP-PING`).

---

### 25. Fünftes Internet-Spiel: Bauvorschauen ließen die KI ausweichen (v4.0, 23.11.2026, Netzwerkversion 8)

Gespielt mit v3.9 über Radmin VPN auf „Oil Oasis", Host-Log
`openloco_2026-11-23_20_19_12.log`, Client-Log vom Mitspieler
(`openloco_2026-11-23_20_19_01.log`). Die Spieler vermuteten die
Internetverbindung hinter den Desyncs. Die Logs sagen etwas anderes: RTT
unauffällig, keine verlorenen Befehle, alle Befehlsergebnisse gleich. Sieben
Desyncs, alle vom Auto-Resync aufgefangen, und vor **jedem** steht auf genau
einer Seite die KI-Zeile `AI-ACTION … Undo partial action: due to clearance`:

| Desync (Tick, Art) | einseitiges „due to clearance" |
|---|---|
| 77644, Zufall | Client, Tick 77169, Firma 1 |
| 91584, Weltprüfsumme | Host, Tick 91572, Firma 4 |
| 127424, Weltprüfsumme | Client, Tick 127409, Firma 1 |
| 224800, Weltprüfsumme | Client, Tick 224771, Firma 3 |
| 231232, Weltprüfsumme | Host, Tick 231218, Firma 2 |
| 234496, Weltprüfsumme | Client, Tick 234465, Firma 1 |
| 236968, Zufall | Client, Tick 236499, Firma 3 |

Bei den Weltprüfsummen liegen 12 bis 31 Ticks dazwischen, beim Zufall rund
470 (er merkt es erst, wenn die Abweichung einen Würfelwurf erreicht). Zu
diesen Zeiten hat der jeweilige Spieler gebaut: Gleise gezogen, das
Hauptquartier gesetzt (die 32 `GHOST-STRAY`-Zeilen im Client-Log sind
liegen gebliebene 2×2-Vorschauen des Hauptquartiers).

**Ursache:** `TileClearance.cpp::aiCompanyAboutToBuildCheck`. Prüft ein
Spieler beim Bauen eine Kachel, die eine KI-Firma für ihren Plan reserviert
hat (`aiAllocated`), setzt OpenLoco bei dieser KI `CompanyFlags::unk1`
(„Modification from vanilla"), und die KI bricht ihren Plan ab. Das passiert
auch bei **Bauvorschauen**, und die gibt es nur auf dem Rechner, auf dem
jemand mit dem Werkzeug über die geplante Strecke fährt. Also brach die KI
nur dort ab, und ab da liefen die Welten auseinander.

**Fix:** Während eines Vorschau-Befehls (`GameCommands::isGhostCommandRunning()`,
liest `Flags::ghost` des gerade laufenden, auch verschachtelten Befehls) wird
das Flag nicht gesetzt. Ein echter Bau setzt es weiter, auf beiden Seiten
gleich. Neue Logzeile `AI-CLEARANCE: tick=… company=… plan crossed by company
…`, nur im Netzwerkspiel und nur beim ersten Setzen.

Das ist sehr wahrscheinlich auch die Ursache der KI-Divergenz aus
Abschnitt 19 (viertes Spiel, Offen 0d: „ohne Befehl in der Nähe") und
plausibel für die übrigen Desyncs ohne Befehl in der Nähe (Offen 0, 0b,
0c). Der KI-Dauerlauf aus Offen 1 konnte es nicht zeigen: ohne Spieler gibt
es keine Vorschauen. Da sich das Verhalten der KI ändert, ist das eine
Simulationsänderung: **Netzwerkversion 8**.

---

### 26. Flugzeug- und Schiffsvorschauen hielten ihren Platz besetzt (v4.0, 24.11.2026)

Gefunden im Selbsttest auf der Oil-Oasis-Welt, durch Zufall: Im
Client-Testfenster wurde von Hand ein Flughafen gebaut, ein Flugzeug gekauft
und platziert (`by=client#1` ohne `SELFTEST: … issued` davor). Ergebnis
`CMD-MISMATCH idx=11 cmd=58` (`vehiclePlaceAir`): Host 0, Client
`FAILED(err=1162)` = „Vehicle approaching, or in the way"; direkt davor beim
Client `GHOST-VEHICLE: lifting preview vehicle 1995`.

**Ursache:** Die Platzier-Vorschau eines Flugzeugs setzt in
`VehiclePlaceAir` die Kante am Flughafen als belegt
(`station->airportMovementOccupiedEdges`), die eines Schiffs in
`VehiclePlaceWater` das Hafen-Element (`setFlag6(true)`). Das ist
Stationszustand, gesetzt nur auf dem Rechner mit der Vorschau. Freigegeben
wird er von `VehiclePickupAir`/`VehiclePickupWater`. Der Aufräumer vor jedem
replizierten Befehl (`VehicleManager::removeGhostPlacements`, Abschnitt 6)
hob die Vorschau aber mit `liftUpVehicle()` hoch, und das gibt nichts davon
frei. Folge: die echte Platzierung scheiterte nur dort, und andere
Flugzeuge/Schiffe an dieser Station fuhren dort anders als beim Mitspieler.

**Fix:** `removeGhostPlacements` gibt vor dem Hochheben Kante bzw.
Hafen-Element frei wie die Pickup-Befehle. `GHOST-VEHICLE` nennt jetzt, was
freigegeben wurde (`airport edge E of station S released` / `dock of station
S released`). Das erklärt auch **Offen 4** (zweimal „Schiff platzieren"
nur beim Client gescheitert) und passt zum Verdacht aus Offen 0b
(Desyncs einige hundert Ticks nach Platzieren). Ein Selbsttest-Fall dafür
fehlt noch (Offen).

---

### 27. Liegen gebliebene Vorschauen: jetzt auch Haltestellen und Gebäude (v4.0, 24.11.2026)

Bisher räumte `TileManager::removeAllGhostElements` nur Gleis, Straße und
Signal weg; alles andere meldete es als `GHOST-STRAY` und ließ es liegen
(Offen 2). Im fünften Spiel waren das 32 Teile von Hauptquartier-Vorschauen
(Elementtyp 4).

- **Gebäude, Bäume, Mauern** sind als Vorschau in sich geschlossen:
  `CreateBuilding`, `CreateTree` und `CreateWall` überspringen im
  Ghost-Modus jede Nebenwirkung, `RemoveBuilding` löscht bei einem Ghost nur
  die Elemente. Sie werden jetzt direkt entfernt.
- **Haltestellen:** Die Vorschau setzt `hasStationElement` am Gleisstück
  bzw. an den Straßenelementen davor und erhöht deren `clearZ`. Neu
  `releaseStationPreviewBase()`: nimmt genau das zurück wie
  `RemoveTrainStation`/`RemoveRoadStation`, dann geht das Element.
  Flughäfen und Häfen stehen auf blankem Boden und markieren nichts.
- **Industrien** bleiben gemeldet: hinter ihrer Vorschau steht ein
  `Industry`-Eintrag.

Dabei aufgefallen: `CreateTrainStation`/`CreateRoadStation` erhöhen die
`clearZ` des Gleises um `height / kSmallZStep`, `RemoveTrainStation`/
`RemoveRoadStation` zogen die volle `height` ab. Jede Vorschau senkte so die
`clearZ` auf dem Rechner mit der Vorschau, unsichtbar für die Weltprüfsumme.
Jetzt wird derselbe Betrag abgezogen. **Latent:** alle Original-Stationen
(`TRSTAT1–5`, `RDSTAT*`, `BUSSTOP`) haben Höhe 0, die Mods der Spieler sind
nur Fahrzeuge; es trifft erst eine eigene Station mit Höhe ≥ 4. Der neue
Selbsttest-Fall `stationghost-clearz` setzt und entfernt eine Vorschau für
jeden passenden Bahnhofstyp und vergleicht die `clearZ`;
`stationghost-swept` lässt eine Vorschau liegen und prüft, ob der Aufräumer
das Gleisstück unverändert zurückgibt.

---

### 28. Falscher Fehlertitel und Fehlerfenster des Mitspielers (v4.0, 23.11.2026)

Offen 5: Bei Baufehlern stand „Can't rename this company" über der Meldung.
Der Fehlertitel ist eine globale Variable, die nur die Oberfläche vor ihrem
Befehl setzt. Ein replizierter Befehl läuft aber erst Ticks später und
erbte den Titel der letzten Oberflächenaktion. Außerdem öffnete ein
scheiternder Befehl des **Mitspielers** das Fehlerfenster auch beim
anderen, denn beide steuern Firma 0. Jetzt (`NetworkClient.cpp`,
`NetworkServer.cpp`): Befehle des Mitspielers laufen mit
`Flags::noErrorWindow`, eigene setzen vorher den allgemeinen Titel „Aktion
nicht möglich…" (`StringIds::cannot_carry_out_action`).

### 29. Sechstes Internet-Spiel: Host fror ein, KI las über den Kartenrand (v4.7, 27.11.2026, Netzwerkversion 11)

**Der Hänger.** Mitten im Spiel blieb das Fenster des Hosts stehen. Im
Host-Log (`openloco_2026-11-27_21_01_53.log`) steht danach nichts mehr außer
einer `MEM-DEBUG`-Zeile des Empfangs-Threads um 22:44:18 – der Hauptthread
stand, der Netzwerk-Thread lief weiter. Letzter Befehl: idx 966,
`vehicleChangeRunningMode` von gm20 bei Tick 40846, Sekunden nachdem er
einen neuen Zug aufs Gleis gesetzt hatte (idx 965). Das Log des Mitspielers
(`openloco_2026-11-27_21_02_15.log`, Uhr rund 3 s hinter dem Host) zeigt:
sein Spiel lief weiter, bekam aber keine Ticks mehr; um 22:44:19 drückte er
von Hand „Neu synchronisieren" (kein `AUTO-RESYNC` davor), die Welt kam
nie an, 15 s später Timeout. Kein Absturz also, sondern ein Hänger – und
dafür gab es keine Diagnose: `CRASH-STACK` und `THROW-STACK` schreiben nur,
wenn eine Ausnahme fliegt.

Nachstellen ging nicht: Der Zug entstand erst nach dem letzten Autosave
(22:41), und ohne die Befehle läuft die Simulation anders. Darum jetzt ein
**Hänger-Wächter** (`HangWatchdog.h`, umgesetzt in `OpenLoco.cpp` neben dem
Crash-Code): ein eigener Thread, dem die Hauptschleife jeden Durchlauf ein
Lebenszeichen gibt (auch in Dialog-Schleifen und im `simulate`-Modus).
Bleibt es 10 s aus, hält er den Hauptthread für Mikrosekunden an, kopiert
Register und Stack in einen vorher angelegten Puffer (währenddessen keine
Speicheranforderung – der Hauptthread könnte die Heap-Sperre halten), lässt
ihn weiterlaufen und schreibt den Stack als `HANG-STACK` mit Funktion und
Quellzeile, wieder nach 30 s und 120 s (bewegt er sich?). `HANG-END`, wenn
es weitergeht. Dazu die Phase (`tick`, `render`, `messages`, `simulate`), in
der er hing. Beim nächsten Hänger steht damit die Stelle im Log.

**Alle Threads (09.12.2026, Zweig `experimentell`).** Ein Hänger beim Testen der
HD-Grafik zeigte nur, dass der Hauptthread in `Viewport::paint` auf die parallel
malenden Spalten wartet (`TpWaitForWork`) – wer hing, stand nicht im Log. Seitdem
schreibt der Wächter beim ersten Bericht auch jeden anderen Thread (`HANG-THREAD`,
danach dessen `HANG-STACK`; gleiche Technik: anhalten, Register und Stack kopieren,
weiterlaufen lassen, die Kopie auswerten). Damit war es sofort klar: zwei Malthreads
drehten sich endlos in einer `unordered_map`-Suche in `VehicleLamps.cpp` `find()`.
Der erste Aufruf lud `vehicle-lights.yml` auf jedem Thread, der gleichzeitig ankam,
alle schrieben ungeschützt in dieselbe Tabelle – sie ging kaputt. Etwa jeder zehnte
Start hing so im ersten Bild. Jetzt laufen Laden und Neu-Laden unter einer Sperre und
veröffentlichen eine fertige Tabelle; ersetzte Tabellen bleiben stehen, weil ein
anderer Thread noch einen Zeiger hineinhalten kann (neu geladen wird nur beim
Einstellen von Hand). 15 Testläufe danach ohne Hänger, vorher 2 von 23.

**Kartenrand.** Alle paar Minuten schrieben **beide** Seiten im selben
Moment 5–15 Zeilen `Attempted to get tile out of bounds!` (Zeilen 384/385
einer 384er-Karte, Spalte -1) – also Simulation. Mit einem neuen
`TILE-OOB-STACK` (Stack beim ersten Mal je Schub, höchstens fünf pro Lauf)
und dem Autosave von 22:41 im `simulate`-Modus war der Verursacher nach
Sekunden da: `CompanyAi.cpp`, `isSuitableForStation` (aus
`setupIntraCityBasicStations`). Die KI zählt Gebäude in einem 5×5-Quadrat
um einen möglichen Bahnhofsplatz, bei Städten am Kartenrand reichte das
Quadrat über den Rand. Jetzt `getClampedRange`. Für Kacheln jenseits der
letzten Zeile und vor Spalte 0 ändert sich nichts (die zählten leer), für
Kacheln jenseits der letzten **Spalte** las das Original Speicher der
nächsten Zeile – darum vorsichtshalber **Netzwerkversion 11**.

### 30. „Kredit automatisch tilgen" galt nur auf einem Rechner (v4.8, 27.11.2026, Netzwerkversion 12)

Gefunden beim Umbau des Finanzfensters, nicht im Spiel beobachtet: Der
Haken „Kredit automatisch tilgen" schrieb `CompanyFlags::autopayLoan`
direkt aus dem Fenster in die Firma (`CompanyWindow.cpp`, Finances
`onMouseUp`) – nur auf dem Rechner, auf dem geklickt wurde. Die monatliche
Tilgung liest das Flag in der Simulation, also hätte von da an nur dieser
Rechner jeden Monat zurückgezahlt: Geld und Kredit laufen auseinander, ein
Desync ohne Befehl in der Nähe. Jetzt reist das Flag mit `changeLoan`
(`ChangeLoanArgs::autopay` in `ecx`: 0 unverändert, 1 aus, 2 an; jeder
andere Wert, auch `kDefaultRegValue` älterer Aufrufer, heißt unverändert),
der Kredit bleibt dabei gleich. Darum **Netzwerkversion 12**: ein v11-Build
würde `ecx` ignorieren.

### 31. Auftragsbefehle mit veralteter Position: zerschnittene Aufträge, Endlosschleife (v4.10, 29.11.2026, Netzwerkversion 14)

Rückmeldung der Spieler: Routen ließen sich teils nicht richtig löschen, der
Mitspieler hatte „Chemikalien laden" in einer Busroute, das nicht wegging
(nur das Fahrzeug zu löschen half). Im Client-Log vom 27.11. stehen Serien
von `vehicleOrderDelete` mit `FAILED(err=65535)`.

Ursache: Löschen, Hoch und Runter tragen den **Byte-Offset** des Auftrags in
der Tabelle des Fahrzeugs, den das Fenster beim Klick berechnet. Ausgeführt
wird der Befehl im Netzwerk erst Ticks später. Wer schnell hintereinander
löscht (oder wenn der andere Spieler dieselbe Route bearbeitet), dessen
spätere Befehle tragen Offsets einer Tabelle, die sich inzwischen verschoben
hat. Geprüft wurde nur `offset > sizeOfOrderTable`:
- **Löschen** an einem Offset mitten in einem Auftrag nahm die Bytes dort
  als Auftragsart und schnitt so viele heraus – die Reste lasen sich danach
  als neue, unsinnige Aufträge, etwa eine Ladeanweisung mit fremder Fracht
  beim Bus. Auch die Endmarke ließ sich so löschen.
- **Hoch** suchte den Offset mit `do … while (offset != gesucht)` – trifft
  er keinen Auftragsanfang, **läuft die Schleife für immer**: das Spiel
  friert ein. Das passt zum Hänger des Hosts am 27.11. (Abschnitt 29: der
  Befehl, der hängt, wird nie als `CMD-EXEC` geloggt). Belegt ist es nicht.
- `kOrderSizes` hatte 6 Einträge, die Auftragsart hat aber 3 Bit: ein
  zerschnittener Rest mit Art 6 oder 7 las die Größe hinter dem Array.

Jetzt (`Vehicles/OrderManager.cpp/.h`, `VehicleOrderDelete/Up/Down.cpp`):
`OrderManager::rawOrderAt` gilt nur für einen echten Auftragsanfang (nicht
die Endmarke), sonst lehnen Löschen/Hoch/Runter ab (`ORDER-OFFSET`). Löschen
trägt zusätzlich den Inhalt des gemeinten Auftrags (`expectedRaw` in
`eax`/`ecx`, markiert durch `ebp` = „ORD1"); passt der Offset nicht mehr,
wird derselbe Auftrag per `findRawOrder` in der Nähe gesucht und gelöscht.
`kOrderSizes` hat 8 Einträge (6 und 7 mit Größe 1), damit kaputte Tabellen
durchlaufen und gelöscht werden können; im Fahrplanfenster heißen sie
„beschädigter Auftrag – bitte löschen" (String 2584). **Netzwerkversion 14.**
Selbsttest-Fall `orderoffset`: Löschen mitten in einem Auftrag muss
scheitern, Löschen am alten Offset mit dem Inhalt des zweiten Auftrags muss
genau diesen löschen – auf beiden Seiten gleich.

### 32. Siebtes Internet-Spiel: drei Desyncs beim Gleisbau, Speichern beim Mitspieler (v4.9, 29.11.2026)

Karte Aerophobia, Host-Log `openloco_2026-11-29_19_22_36.log`, Client-Log
`openloco_2026-11-29_19_22_33.log` (gm20). Drei `NET-WORLDSUM`-Meldungen
(Tick 4576, 15456, 89856), jeweils **ein** echtes Kartenelement Unterschied
bei gleichem Geld – zweimal hatte der Client eins mehr, einmal der Host. Jedes
Mal zog der Host gerade Gleise (mit Bauvorschau), beim dritten baute der
Client mit. Die Gleisbau-Vorschau ist an allen geprüften Stellen gegen echte
Änderungen gesperrt (Bäume, Mauern, Gebäude, Bahnübergang, Firmenstatus,
Entfernen nur passender Geister). Ursache **offen**: Die Desync-Spielstände
beider Seiten liegen vor (`desync_<tick>_host.SV5` hier, `…_client.SV5`
beim Mitspieler) – mit `compare` zeigt sich das abweichende Element (Offen
0g). Der Knopf „Alle Logs exportieren" sammelt sie künftig ein.

Beim Mitspieler scheiterte zudem „Speichern": der Dialog startete in `C:\`,
weil der Pfad der vom Host übernommenen Welt keinen Ordner dieses Rechners
hat (`SAVE-FAILED: Failed to open 'C:\Aerophobia.SV5'`). `Game.cpp`
`saveSaveGameOpen` beginnt jetzt im eigenen Spielstand-Ordner, wenn der
bisherige Pfad keinen vorhandenen Ordner hat (oder nur ein Laufwerk ist).

### 33. Achtes Internet-Spiel: Vorschauen veränderten Straßen und Zäune (v4.11, 30.11.2026, Netzwerkversion 15)

Spiel am 30.11. mit v4.10: vier `NET-WORLDSUM`, wieder je **ein** Element
Unterschied. Diesmal schickte der Mitspieler seine Zip über „Alle Logs
exportieren" – damit lagen zum ersten Mal die Desync-Spielstände **beider**
Seiten vor (`desync_4243/5394/44947_host.SV5` hier,
`…_client.SV5` aus seiner Zip). `openloco compare -a <host> <client>`
zeigte bei jedem Paar genau ein abweichendes Kartenelement (der Rest der
Liste sind lokale Anzeigefelder und Effekte):

- **4243 und 44947 – Straßen, Byte 7.** Bei 4243 hatte der Client auf einer
  Straße (319, 262) `unk7_40` gesetzt, der Host nicht; bei 44947 hatte der
  Host auf vier Straßenstücken (314–317, 274) `unk7_80` gesetzt, der Client
  nicht. `unk7_40` heißt „dieses Jahr von einem Fahrzeug befahren"
  (`Vehicle.cpp updateRoadTileOccupancy`), einmal im Jahr wandert es nach
  `unk7_80` (`TileManager::updateYearly`) – derselbe Fehler, einmal vor und
  einmal nach dem Jahreswechsel. Ursache: Der Platzierungsbefehl
  (`VehiclePlace.cpp`) setzte die Geister-Markierung erst **nach**
  `placeDownVehicle`. Beim Aufsetzen einer Fahrzeug-Vorschau – die es nur
  auf dem Rechner des Platzierenden gibt – wurden darum echte Fahrspuren
  belegt und das Befahren-Bit gesetzt. Beim Hochheben der Vorschau wurde die
  Belegung zurückgenommen, das Bit blieb.
- **5394 – ein Zaun.** Beim Client ein zusätzliches Element auf (138, 168):
  Typbyte 0x1b = Mauer/Zaun. Zäune um Bauernhof-Felder baut die
  **Simulation** über den Befehl `createWall` (`SurfaceElement.cpp`), auf
  beiden Rechnern. Dessen eigene Platzprüfung `canConstructWall` zählte
  Geister-Elemente als Hindernis – eine Gleis-Vorschau des Hosts auf dem Feld
  verhinderte den Zaun nur bei ihm. Die allgemeine Prüfung
  (`TileClearance::applyClearAtAllHeights`) übergeht Geister schon immer.

Behoben: `canConstructWall` und die Kollisionsprüfung verunglückter Wagen
(`VehicleBogie.cpp checkForTileCollision`, gleicher Fehler) übergehen
Geister; `VehiclePlace` markiert eine Vorschau **vor** dem Aufsetzen, und
`updateRoadTileOccupancy` lässt im Netzwerkspiel für Geister-Fahrzeuge
Fahrspuren und Befahren-Bit unangetastet (im Einzelspiel kann eine Vorschau
an Ort und Stelle zum echten Fahrzeug werden, dort bleibt das Original).
**Netzwerkversion 15.** Die drei Desyncs des Spiels vom 29.11. (Abschnitt
32) passen ins Bild – dort fehlen die Client-Spielstände, belegt ist es
nicht.

### 34. Review und Härtung (v4.12, 03.12.2026, Netzwerkversion 17)

Review der Netplay Edition nach dem v1.0-Umbau, dazu eine vom Nutzer eingebrachte
Härtungsliste („Phase 1"). Jede Angabe gegen den Code geprüft, nicht übernommen:

- **Spielerliste zwischen zwei Threads.** `NetworkBase::receivePacketLoop` läuft in einem
  eigenen Thread und ruft `NetworkServer::onReceivePacket` → `findClient` auf, also eine
  Schleife über `_clients`. Der Haupt-Thread fügt dort Spieler an (`createNewClient`, aus
  `processIncomingConnections`) und löscht sie (Zeitüberschreitung, `SYS BYE`). Ein Paket
  genau in diesem Moment las einen umkopierten Vektor oder einen gerade zerstörten `Client`.
  Selten (nur beim Kommen und Gehen), aber ein echter Absturz. **Lösung:** `_clientsSync`;
  der Empfangs-Thread hält ihn beim Nachschlagen und beim Übergeben an die Verbindung, der
  Haupt-Thread bei jeder Änderung der Liste. Schleifen im Haupt-Thread brauchen ihn nicht,
  weil nur er die Liste ändert. Der Empfangs-Thread gibt die Sperre frei, bevor er die von
  `_incomingConnectionsSync` nimmt, denn der Haupt-Thread nimmt beide in umgekehrter
  Reihenfolge (`processIncomingConnections` → `createNewClient`). **Bewusst nicht
  umgesetzt** wurde der Vorschlag, die ganze Verarbeitung samt Bestätigungen (ACK) in den
  Haupt-Thread zu legen: ACKs gingen dann nur noch einmal pro Bild hinaus und stünden bei
  jedem langen Bild (Speichern, Laden, Weltexport) still. Genau sofortige ACKs haben die
  Ladezeiten aus Abschnitt 20 gerettet. Dazu: `_endReceivePacketLoop` und
  `_timeOfLastReceivedPacket` sind `std::atomic`, beide werden über Threads hinweg gelesen.
- **Mindestgröße je Paket** (`Packet.h` `minimumPayload`/`payloadOf`). Der Client las sieben
  Paketarten ungeprüft. Die Liste schlug `sizeof(T)` als Grenze vor; das hätte Chat,
  Mod-Liste und Weltdaten verworfen, denn die gehen nur so lang über die Leitung wie ihr
  Inhalt. Jetzt zählen für sie nur die festen Felder vor dem variablen Teil.
- **Weltdaten-Paket:** `dataSize` kam ungeprüft aus dem Netz, `assign` las damit bis zu 4 GB
  hinter das Paket. Jetzt auf den Puffer begrenzt, Log `NET-BAD-PACKET`. Stand nicht in der
  Liste.
- **Doppelte Befehle:** Die zwei `assert` in `receiveGameCommandPacket` sind im Release-Bau
  abgeschaltet; ein verspäteter Befehl landete dann ein zweites Mal in der Warteschlange.
  Jetzt verworfen mit `CMD-DROP`.
- **Chat-Länge** beim Senden (Client) und Weiterleiten (Host) auf 2047 Zeichen begrenzt; die
  Weiterleitung las bei voller Länge ein Byte über den Puffer.
- **Startwerte** der vier Zähler in `NetworkClient.h`, doppeltes `remove_if` in
  `removedTimedOutClients` entfernt.
- **`vehicleReplace`** prüft den Verkauf jetzt vor dem Kauf. Vorher: Kauf, Fahrplan, dann
  Verkauf; scheiterte der Verkauf erst bei der Ausführung (Fahrzeug wieder losgefahren),
  blieben beide Fahrzeuge, beide bezahlt.
- **`vehicleOrdersCopy`** (auch „Route löschen") prüft mit `sub_431E6A` den Eigentümer, wie
  jeder Original-Fahrzeugbefehl. Die Oberfläche bot nur eigene Fahrzeuge an, der Befehl
  selbst hätte aber auch KI-Fahrzeuge genommen.
- **Ausgaben-Hinweis** zählt den Monatsbetrag erst, wenn der eigene Befehl wirklich gelaufen
  ist (`ExpenseGuard::recordExecuted`, aus beiden Ausführungsstellen neben
  `Activity::onCommandExecuted`). Vorher zählte schon die Abfrage beim Klick, auch für
  Befehle, die dann scheiterten.

**Netzwerkversion 17** (nicht 16: die hat die öffentliche V1.0, die anders rechnet), weil
`vehicleReplace` und `vehicleOrdersCopy` in Randfällen anders entscheiden als v4.11.
Phase 2 und 3 der Liste (gemeinsame Befehlsausführung, Steuerkanal statt `SYS`-Chat,
Spieler-Verwaltung, anpassbares Wiedersenden, Cursor des Mitspielers, Rechte, rollierende
Weltprüfsumme, Passwort, eigene Firmen) sind Protokolländerungen für eine spätere 4.x.

### 35. Gemeinsame Befehlsausführung für Host und Client (05.12.2026, ohne Protokolländerung)

Aufräumen vor neuen Funktionen, Punkt 1 aus Phase 2 der Härtungsliste – der einzige ohne
Protokolländerung. `NetworkServer::runGameCommands` und `NetworkClient::runGameCommandsForTick`
trugen je eine eigene Kopie desselben Blocks (Vorschauen wegräumen, Geld und Auftragstabelle
vorher, Fehlerfenster nur für eigene Befehle, ausführen, veraltete Auftrags-Beschriftungen
verwerfen, `CMD-EXEC`, Bilanz und Ausgaben-Hinweis). Jede Korrektur musste zweimal gemacht
werden, und die Liste der Befehle, die Aufträge umsortieren, war im Client schon einmal
nachgezogen worden. Jetzt `Network/CommandExecution.cpp/.h`: `executeReplicatedCommand`
mit einem `ReplicatedCommand` (Index, Tick, Firma, Register, `ownCommand`, Rolle für das
Log, Absender). Verschieden bleiben nur die Ränder: Der Host nimmt den Absender aus
`_gameCommandOrigins` und verschickt danach den Befehl mit Ergebnis; der Client zählt den
Index hoch und vergleicht danach mit dem Ergebnis des Hosts (`CMD-MISMATCH`, Text über
`describeCommandResult`). Die `CMD-EXEC`-Zeile ist Zeichen für Zeichen gleich geblieben –
`selbsttest.ps1` und die Log-Vergleiche lesen sie. Selbsttest bestanden (Host 22/22,
Client 21/21, Befehlsströme 20/20 ohne Unterschied, beide Welten gleich).

Geprüft und bewusst **nicht** angefasst: die Lichter. Die Rechnung je Lampe ist klein
(höchstens 4096 Lampen mal ein paar hundert Pixel); teuer ist, dass `Main.cpp` nachts jedes
Bild die ganze Ansicht neu zeichnen lässt. Das ist nötig, sonst fehlen Lichtkegel in den
Streifen, die nicht neu gezeichnet werden. Ob es auf schwächeren Rechnern bremst, ist nie
gemessen worden – erst messen, dann umbauen.

### 36. Fahrzeuglichter neu (Betas auf `experimentell` ab 05.12.2026, seit v4.14 auf `main`, ohne Protokolländerung)

Rückmeldung der Spieler nach v4.12: „Bei den Trucks existiert ein Lichtkegel statt 2",
„moderne Züge haben 2 Lichter und 2 Rückleuchten", „die Lichter gehen durch einen ganzen
Berg", „die Lichter bewegen sich komisch mit, wie ein Geist". Nachtaufnahmen mit dem
Werkzeug `--lightshot` (`OPENLOCO_FORCE_NIGHT`, neu `OPENLOCO_LIGHTSHOT_TYPE=road`, und es
wählt jetzt nur Fahrzeuge an der Oberfläche – der schnellste Zug fuhr oft im Tunnel) auf
Aerophobia und einem Spielstand der Spieler. Befunde und Änderungen:

- **Ein Fleck pro Fahrzeug:** bis v4.12 genau ein `Kind::headlight` (Radius 12, Stärke 5)
  auf dem vorderen Drehgestell, ohne Rückleuchten. Jetzt `addVehicleLamps` in
  `PaintVehicle.cpp`: Lampen (`headBulb`, 2×2 Pixel bei Zoom 0) links und rechts an der Nase,
  „links/rechts" aus vorderem minus hinterem Drehgestell des Wagens, ein kleinerer Kegel
  (`headBeam`, Radius 8, Stärke 3) **vor** dem Fahrzeug, zwei rote `tailLight` am letzten
  Wagen. Lichtbild je Lok über `layoutOf` (Tabelle nach Objektname, Entwurf in
  `docs\entwuerfe\fahrzeuglichter-v5.md`): Paar, Dreieck, eine große Lampe
  (`headBulbLarge`, 3×3) oder zwei Paare. Straßenfahrzeuge immer ein Paar.
- **Nur eine von zwei Lampen sichtbar:** Der Verdeckungspuffer bekam für jedes Teil eines
  Fahrzeugs (Drehgestelle, Karosserie-Abschnitte) eine eigene Kennung, eine Lampe durfte nur
  auf ihrem eigenen Teil leuchten. Jetzt taggt `Paint.cpp::drawTag` alle Teile eines Zugs mit
  der Kennung des Zugkopfs, und die Lampen tragen dieselbe. Andere Züge und Häuser verdecken
  weiterhin.
- **„Wie ein Geist":** Im ersten Beta-Stand saßen die Lampen 4 Einheiten vor bzw. hinter den
  Drehgestellen und 4 hoch – auf dem Bild schwebten sie vor der Nase und auf der Straße hinter
  dem Heck. Jetzt 1,5 Einheiten, auf Pufferhöhe (6), obere Lampe 12 (`kNoseAhead`,
  `kLampHeight`, `kTopLampHeight`). In den Einzelbildern folgten die Lampen dem Fahrzeug
  Bild für Bild; ein Nachziehen über mehrere Bilder war nicht zu sehen.
- **Beta 2 – Lampen kleben am Bild (05.12.2026, Zweig `experimentell`):** Die Spieler sahen
  im Video die Lampen trotzdem ständig über Dach, Seitenwand und Fenster rutschen („wie
  Objekt-Tracking im Videoschnitt"). Ursache: Die Lampen kamen aus der stufenlosen Lage der
  Drehgestelle, das Karosseriebild dreht aber in 64 Stufen (`spriteYaw`) und 13 Neigungen
  (`spritePitch`) und wird an `body.position` gezeichnet. Jetzt rechnet `frameOf` wie die
  Rauchwolken des Spiels (`VehicleBody.cpp`): Bezugspunkt `body.position`, Richtung aus
  `spriteYaw` (welches Ende vorne ist, sagen nur noch die Drehgestelle), Länge aus
  `bodySprites[].halfLength`. **`halfLength` zählt in Viertel-Welteinheiten** (die
  Kollisionsbox in `paintBody` rechnet so) – der erste Versuch mit Welteinheiten setzte die
  Lampen drei Lokhälften vor die Lok aufs Gleis. `addLamp` addiert den Versatz in
  Bildschirmpixeln zum Bildpunkt der Karosserie, so ist er für jedes Bild derselben Stufe
  gleich (kein Pixelwackeln durch Runden der Summe). Werte: `kNoseInset` 3, `kLampHeight` 7,
  `kTopLampHeight` 12, Abstand ±3,5 (Straße ±3). Geprüft mit `--lightshot` auf Aerophobia
  (Diesellok mit Kesselwagen, Bus): in allen Einzelbildern beide Lampen an den unteren Ecken
  der Nase, beim Bus vorne weiß, hinten rot. `--lightshot` sucht sich jetzt einen anderen Zug,
  wenn der verfolgte in einen Tunnel fährt.
- **Beta 2, Nachtrag Bus:** Die Spieler sahen beim Bus „krasse Probleme": die Rückleuchten
  schwebten hinter und über dem Heck. `body.position` ist die Mitte zwischen den Achsen
  (`VehicleBody::sub_4AC255`), nicht die Mitte der Karosserie – bei ungleichen Überhängen
  reicht die Karosserie an einem Ende weiter hinaus. `frameOf` verschiebt die Mitte jetzt wie
  die Kollisionsbox in `paintBody` um `(frontBogiePosition - backBogiePosition) / 8` (Vorzeichen
  gedreht bei `Flags38::isReversed` und `SpriteIndex::isReversed`). Danach saßen beim Bus alle
  vier Lampen in allen Bildern an Front und Heck; die Lok blieb unverändert.
- **Beta 2, Lampen auf dem Bahnhofsdach:** Bahnhöfe zählten im Verdeckungspuffer als Boden.
  Fuhr ein Zug durch eine Bahnhofshalle, lagen seine Scheinwerfer und sein Lichtkegel oben auf
  dem Dach (Bildschirmfoto der Spieler). Neue Kennung `kTagStation` (2) für Bahnhof,
  Haltestelle, Flughafen und Hafen (`Paint.cpp::drawTag`); Besitzer-Kennungen jetzt 3..255.
  Straßen-, Bahnsteig- und Flughafenlichter beleuchten Bahnhöfe weiter wie Boden,
  Fahrzeuglichter (`Lights::isVehicleLight`) werden von ihnen verdeckt und beleuchten sie nicht.
- **Licht durch Berge:** Fahrzeuge im Tunnel meldeten ihre Lampen wie andere, der Kegel lag
  dann auf dem Hang darüber (der zählt als Boden). Jetzt `isUnderground` (Höhe unter der
  Geländeoberfläche): keine Lampen, kein Kegel, keine Fensterlichter.
- **Grenze 4096 Lichter pro Bild** auf 16384 angehoben, Überlauf meldet `LIGHTS-CAP`
  (einmal pro Minute). In den Aufnahmen kam die neue Grenze nicht vor.
- **Beta 3 – welche Lampen man sieht, und wo (07.12.2026):** Die Spieler sahen beim Bus von
  vorne die Rückleuchten. Ursache: Lampen werden vom eigenen Fahrzeug nicht verdeckt (alle
  Teile tragen dieselbe Besitzer-Kennung), also schienen die Rückleuchten am hinteren Ende
  durch den ganzen Bus. Neu `facingViewer(frame)`: die Fahrtrichtung durch dieselbe
  Ansichtsdrehung wie `gameToScreen`; ihr Anteil an x+y sagt, ob die Front (> 0) oder das
  Heck (< 0) zur Kamera zeigt. Scheinwerfer nur bei `> -kSideOn`, Rückleuchten nur bei
  `< kSideOn` (0,1, etwa ein Gierschritt); von der Seite sind beide zu sehen. Der Lichtkegel
  auf dem Boden bleibt immer. Außerdem nach den Referenzbildern der Spieler: Straßenfahrzeuge
  tragen die Lampen auf Stoßstangenhöhe 3 (vorher 7, das war die Windschutzscheibe) und in den
  äußeren Ecken (halbe Breite 3,5 statt 3); bei Zügen sitzen die Lampen 1,5 statt 3 hinter
  dem Ende (bei der Diesellok rutschte die rechte Lampe sonst unter die Seitenwand statt auf
  die Stirnfläche). Geprüft mit `--lightshot` (Bus von vorn, Bus von hinten mit
  `OPENLOCO_LIGHTSHOT_ROTATE=2`, die Diesellok aus dem Spielerbild). Nicht geprüft:
  Dreilicht-Loks, Steigungen, LKW, Trams.
- **Beta 4 – ein Eintrag pro Modell (07.12.2026):** Die Spieler fanden die Lampen der
  Diesellok immer noch an einer Ecke. Statt die Formel weiter zu drehen, hat jetzt jedes
  Modell einen Eintrag in `engine\data\vehicle-lights.yml` (im Spiel `data\`, wird bei
  Änderung alle 2 s neu gelesen): pro Karosseriebild `nose`/`back` = `[reach, side, low, top]`
  plus `layout` (single, pair, triangle, quad, none). Code in `Graphics/VehicleLamps.cpp`;
  `PaintVehicle` nimmt den Eintrag, wenn es einen gibt, sonst die alte Formel.
  Die Werte misst `--lampcalibrate` aus den Bildern der Modelle: Seitenbild (Fahrtrichtung
  waagerecht) für Länge und Höhe, Bild von vorn/hinten für die Breite. Zwei Fallen dabei: Im
  Seitenbild erscheint die Breite als Höhe (die nahe Ecke liegt um halbe Breite/√2 tiefer, die
  ferne höher) – ohne Abzug saßen die Lampen auf Pufferhöhe. Und Puffer/Kupplungen ragen über
  die Stirn hinaus: die Stirn ist die äußerste Spalte, die mindestens ein Drittel so hoch ist
  wie die höchste (eine Bus-Motorhaube zählt, ein Puffer nicht). `--lampcheck` zeichnet nur
  die Prüfbögen (4 Ansichten je Modell, weiß = Scheinwerfer, rot = Rückleuchten) nach
  `%AppData%\OpenLoco\lampcheck`; `OPENLOCO_LAMPDUMP=<Modellname>` legt dort zusätzlich die
  Messbilder ab. Geprüft mit `--lightshot`: Doppeldecker von vorn (Lampen unten an der Front)
  und von hinten (nur Rückleuchten), Triebwagen mit gelber Nase (Lampen auf der Stirn). Nicht
  einzeln geprüft: die übrigen Modelle – Korrekturen von Hand in der yml.
- **Beta 5 – Prototyp „sieht gut aus" (07.12.2026):** Fahrzeuglampen (`headBulb`,
  `headBulbLarge`, `tailLight`) heben im Lichtplan auch Pixel ihres eigenen Fahrzeugs an
  (Tag == Besitzer), Radius 5/6/4 – die Nase glüht um die Lampe. Kerne weiß Stufe 9 (Stufe 8
  wirkte grau; Stufen über 9 gibt es nicht, `getShade` liest dann fremde Einträge – schwarz),
  Rot Stufe 6 (8 und 9 wirken rosa). Züge: Kegel aus `headBeamNear` (r 10, Stärke 6) bei
  halfLength+8 und `headBeamFar` (r 14, Stärke 4) bei +20; Straßenfahrzeuge nur `headBeam`
  (r 8, Stärke 3) bei +10 – ein größerer Fleck lag neben der Fahrbahn im Gras.
  Prüfwerkzeug: `OPENLOCO_LIGHTSHOT_MODEL=<Name>` folgt einem Fahrzeug dieses Modells; gibt
  es keins, wird der Führungswagen eines Zuges mit gleich vielen Teilen als dieses Modell
  gezeichnet (Objekt wird nachgeladen; nur zum Ansehen, der Lauf wird nie gespeichert).
  Mit `OPENLOCO_LIGHTSHOT_TYPE=road` (14.12.2026) gilt das auch für Busse, Lkw und
  Straßenbahnen: ein Bus wird als das gewünschte Busmodell gezeichnet (LEOP1 und CLASSIC fahren
  in keinem Spielstand). Vorher nahm der Rückfall nur Züge, Lightshot meldete „no moving train".
  Nur Testcode in `Showcase.cpp`.
  `OPENLOCO_LIGHTSHOT_TOUR=1`: folgt 60 Bilder lang, hält an, sobald beide Drehgestelle frei
  stehen (kein Bahnhof, keine Brücke, kein Gebäude), und schießt das Fahrzeug von allen vier
  Seiten. `OPENLOCO_LIGHTSHOT_TOUR=2`: dieselbe Wartezeit, dann läuft das Spiel weiter und
  jedes zweite Bild wird gespeichert (Clip für GIFs). `OPENLOCO_LIGHTSHOT_TRAIN=<id>` nimmt
  zum Umzeichnen diesen Zug statt des schnellsten (in Aerophobia fährt 1088 gleich unter eine
  Fachwerkbrücke, 104 kommt mit `OPENLOCO_LIGHTSHOT_ROTATE=2` frei auf die Kamera zu).
  Geprüft (Übersichten und GIFs im Ordner unten): 508, APT1, CL86, 2EPB, CL47 (fahren dort)
  und umgezeichnet CL37, 4MT, JINTY, E8, DASH7, HST, CL20 – Lampen sitzen überall auf der
  Stirn bzw. bei Dampfloks über der Pufferbohle. Nicht gelungen: A4, V2, BALDWIN1 – passen
  nur auf den APT-Zug, und dort greift das Umzeichnen nicht (Ursache offen). Hinweis: mit `scale_factor` ≠ 1 liegen die Bilder nur oben links im Puffer –
  für Aufnahmen 1 einstellen. Vergleichsbild: `C:\OL\_lokal\testbilder\lichter-prototyp`.

- **Lichter-Teststrecke (08.12.2026):** `OpenLoco.exe "<Spielstand>" --lamptrack` (Code
  `LampTrack.cpp`) lädt alle Fahrzeugmodelle mit eigenem Antrieb (Loks, Triebwagen, Busse,
  Trams, LKW – 116 Stück) samt Gleis/Straße/Oberleitung nach, legt für jedes einen eigenen
  Rundkurs (2 Geraden + enge Kurve je Seite, 7×7 Felder; zu lange Fahrzeuge – E8, HGE442 –
  bekommen 6 Geraden je Seite) und lässt es ohne Fahrplan im Kreis fahren. Gesucht wird vom
  Kartenmittelpunkt aus; reicht der Boden nicht, wird ein Feld mit nur Wiese/Bäumen
  eingeebnet (Städte, Gleise, Industrie, Wasser bleiben). Gespeichert als
  `%AppData%\OpenLoco\save\Lichter-Teststrecke.SV5`, der geladene Spielstand bleibt
  unverändert. Aus Aerophobia: 116 von 116. Start bei Dauer-Nacht:
  `C:\OL\_lokal\Lichter-Teststrecke-Nacht.bat`. Log-Präfix `LAMPTRACK:`.
  `OPENLOCO_LAMPTRACK_NAME=<Name>` (12.12.2026) speichert unter `<Name>.SV5` statt
  `Lichter-Teststrecke.SV5`, damit eine zweite Karte die Lichter-Teststrecke nicht
  überschreibt. Damit gebaut: `HD-Teststrecke.SV5` aus dem Szenario `Test-Claude.SC5` des
  Nutzers (flache Karte, viel Geld; Start mit dem Szenario als Argument geht wie mit einem
  Spielstand). 111 von 116: 36R, CLASSIC, TDH5301 und OGESTAR1 „not loaded", weil der
  Bildspeicher für Objekte voll war (`ObjectManager::load` lehnt ab, wenn
  `getTotalNumImages()` die G1-Grenze erreicht - das Szenario hat viele Mod-Objekte), CL20
  ohne Platz. RTMASTER dort Zug 792, AILSA1 645, WMCBUS 878, VULCAN 871, LEOP1 764.
  `OPENLOCO_LAMPTRACK_ONLY=<Name>[,<Name>...]` (13.12.2026) baut nur diese Modelle. Damit
  passt eine kleine Vergleichskarte unter die Bildgrenze der Objekte, die eine Karte mit allen
  Modellen erreicht. Gedacht für ein HD-Modell neben einer umbenannten Kopie seines
  Originalobjekts (`mods/hd-grafik/tools/originalkopie.py`, nur im Testordner `objects\`).
  Die Kopie hat keine HD-Bilder und erscheint deshalb im Original. Die Ausgabe von HD-Bildern
  hängt am Objektnamen (`HdSprites.cpp`), anders kann dasselbe Modell nicht zugleich alt und
  neu gezeigt werden.
  Nachbesserung (08.12.2026 abends): Die Höhe für den Rundkurs wurde *vor* dem Einebnen
  gelesen – eingeebnet wurde aber auf die Höhe der Eckkachel, so lagen manche Kurse in
  Gruben oder halb unter der Erde (Busse unsichtbar, Lightshot meldete „went underground").
  Jetzt: Höhe nach dem Einebnen neu lesen, auf die *mittlere* Höhe des Felds einebnen und
  Felder mit mehr als 4 Höhenstufen Unterschied auslassen. Dritte Kursgröße (10 Geraden je
  Seite) als letzte Rückfallstufe, das HST fand sonst keinen Platz. Das Log nennt je Modell
  die Zug-ID und Kachel (`LAMPTRACK: <Modell> runs as train <id> at tile x,y`).
  Für Aufnahmen: `OPENLOCO_USER_DIR=<Ordner>` (Platform.Windows.cpp) lässt das Spiel einen
  eigenen Benutzerordner benutzen – Testläufe berühren so weder Einstellungen noch
  Spielstände des Spielers (Test-Ordner `C:\OL\_lokal\testdaten\user`, Fenster 1012×720,
  `scale_factor: 1`). `OPENLOCO_LIGHTSHOT_STATIC=1` (Clip-Modus): Kamera zielt 20 Bilder
  lang auf das Fahrzeug und bleibt dann stehen; sie wird trotzdem jedes Bild auf denselben
  Punkt gesetzt, weil das Fenster außerhalb des Bildschirms liegt und das Spiel sonst
  randscrollt. `OPENLOCO_LIGHTSHOT_ZOOM=n` zoomt heraus (ab 1 sind die Lampen kaum noch zu
  sehen). `OPENLOCO_LIGHTSHOT_TRAIN=<id>` gilt jetzt immer (auch Straße, auch stehend) und
  überspringt Tunnel- und Freistreckenprüfung. Gute Gruppe in Aerophobia: Zug 1824 (CL47),
  daneben 5 weitere Kurse. GIFs `teststrecke-*.gif` im Ordner `lichter-prototyp`.
  HD-Grafik (11.12.2026): `OPENLOCO_LIGHTSHOT_COLOUR=<Colour-Index>` lackiert den verfolgten
  Zug nach der Auswahl um (Hauptfarbe aller Karosserie- und Drehgestellteile; 27 rot, 1 grau
  für Silber), damit ein neues HD-Sprite in mehreren Firmenfarben geprüft werden kann. Nur
  Lightshot-Läufe, die nie gespeichert werden und nie im Netzspiel laufen. Log:
  `LIGHTSHOT: train <id> repainted in colour <n>`. Bewährt für Straßenfahrzeuge in der
  Lichter-Teststrecke: AILSA1 Zug 2356 (eigener Rundkurs, alle vier Seiten frei).
  HD-Grafik (14.12.2026), Rand um Fahrzeuge: Die Bildgrenzen eines Fahrzeugs
  (`spriteWidth`, `spriteHeightNegative/Positive`, daraus `spriteLeft` … `spriteBottom`)
  stammen aus den Originalbildern (`Gfx::getImagesMaxExtent` beim Laden des Objekts). Sie
  sind Spielzustand: Sie stehen in den Fahrzeug-Entities, im Spielstand und damit auch im
  Weltabgleich mit dem Mitspieler. HD-Bilder reichen teils 1-2 Pixel darüber hinaus
  (RTMASTER +2 breit, VULCAN +2 hoch). Diesen Rand malte das Spiel beim Weiterfahren nicht
  sauber neu, und in der Nachbarspalte (die Welt wird in 32-Pixel-Spalten gemalt) fehlte er
  ganz. Die Busse flackerten deshalb vorne (Nutzer). Darum ändern sich nicht die Grenzen,
  sondern nur lokal das Malen: `Gfx::Hd::entityMargin()` liefert bei eingeschalteter
  HD-Welt 4 Pixel, sonst 0. `Paint/PaintEntity.cpp` nimmt Entities um diesen Rand früher
  in eine Spalte auf, `ViewportManager::invalidate(EntityBase*)` erneuert den Rand mit.
  Keine Simulation, keine Netzwerkänderung.
  Fahrzeugliste (14.12.2026): `drawTrainInline` (Fahrzeug- und Stationsliste) legt die
  Wagen nach ihrer Objektlänge aus. Busse sind im Bild länger, das Heck lag links vor dem
  Zeilenrand und wurde abgeschnitten. `inlineLeftOverhang` in `VehicleDraw.cpp` misst,
  wie weit die Bilder des ersten Wagens nach links ragen, und rückt den ganzen Zug um so
  viel ein. Die Oberfläche zeigt weiter die Originalbilder, HD gilt nur für die Welt.
  Füllstand der LKWs (26.12.2026): Ein Bild je Tonne aus dem HD-Pack (`Gfx::Hd::loadImage`,
  Aufruf in `Paint/PaintVehicle.cpp`, `imageOfLoad`). `cargoFrame` ist Spielzustand (gespeichert, im
  Weltabgleich) und bleibt unverändert; gewählt wird erst beim Zeichnen aus `primaryCargo.qty/maxQty`.
  Die Stufen haben Bildnummern hinter dem letzten Objektbild, `getG1Element` liefert dafür das
  Originalbild der vollen Ladung (Grenzen, Sichtbarkeit). `VehicleBody::updateCargoSprite` malt das
  Fahrzeug mit HD-Welt bei jeder Mengenänderung neu. Keine Netzwerkänderung. Selbsttest mit
  HD-Pack bestanden (27.12.2026, `-Dauerlauf 10000`; ohne Dauerlauf reichen die 600 s Zeitgrenze
  nicht, wenn der Rechner nebenbei rendert).
  Volle HD-Schärfe (27.12.2026): `WindowManager.cpp` (`drawSingle`) meldete beim Nachzeichnen
  durchscheinender Fenster die Zeichenfläche der ganzen Ansicht an `noteWindowDrawn`; die Maske
  `_hdMask` nahm dort das verdoppelte 1x-Bild. Die Fläche ist jetzt auf das Fenster begrenzt, leere
  Flächen kehren in `noteWindowDrawn` sofort zurück. Geprüft bei Tag, Nacht und in Zoom 1
  (`_lokal\werkzeuge\hd-test\paar.py`: Wechsel innerhalb der 2er-Paare vorher 0, jetzt überall
  darüber). Keine Netzwerkänderung. Selbsttest mit HD-Pack bestanden (27.12.2026, `-Dauerlauf 10000`,
  Befehlsströme 24/24, Weltvergleich gleich).
  Blinklichter der Flugzeuge (27.12.2026): `addAircraftLamps` in `PaintVehicle.cpp` ersetzt das eine
  weiße Licht am vorderen Drehgestell. Dieses „Drehgestell“ ist bei Flugzeugen der Schatten, der
  Punkt lief deshalb im Flug über den Boden. Lampenpunkte je Modell stehen als `air:` in
  `data\vehicle-lights.yml` (Flügelspitzen, Heck, Rumpfoberseite, Bug, Kabine), gemessen an den
  HD-Modellen und gegen die Originalbilder aller Richtungen geprüft; unbekannte Flugzeuge haben nur
  das Rundumlicht. Takt: `getScenarioTicks` modulo 48, je Fahrzeug versetzt, beim Vorspulen durch 3
  bzw. 9 geteilt (`Lights::displayTicks`), steht in der Pause. Rundumlicht außer beim Halt am Terminal, Blitze nicht beim
  Rollen. Neu in `Lights`: `navRed`, `navGreen`, `navWhite`, `beacon`, `strobe`, `cabin`, dazu
  `glow` (Schein wächst mit der Spannweite); `DayNight` hat Farbtafeln für rotes und grünes Licht
  (`kLightTints`). Nur Darstellung, keine Netzwerkänderung. Selbsttest
  27.12.2026 BESTANDEN (`-Dauerlauf 10000 -Zeitlimit 2400`, Nacht erzwungen, HD-Paket; Host 25/25,
  Client 24/24, Welten gleich). Mit dem festen Zeitlimit von 800 s waren zwei Läufe vorher bei
  laufendem Rendern nicht fertig geworden, ohne Fehler.
  Städte bei Nacht (27.12.2026): `LitWindows.cpp`. Die Originalzeichner haben die Fenster aller
  Gebäude in einer einzigen Palettenfarbe gemalt (58, dunkelrot). Zusammenhängende Flecken dieser
  Farbe sind Fenster; Bänder und Glasfronten werden in Scheiben geteilt, Flecken mit überwiegend
  rotem Rand (rote Kräne) ausgelassen. Die Maske wird je Bild einmal berechnet und nach dem Laden von
  Objekten verworfen (`Hd::imagesGeneration`). Beleuchtete Fenster stehen als Werte 240..255 im
  Kennungspuffer (`drawTag`), Besitzer nur noch 3..239; davor Gezeichnetes verdeckt sie von selbst.
  Welche leuchten, folgt aus Haus, Bildlage und Fensternummer, dazu wechselt je Fenster etwa alle
  8192 Ticks der Zustand. `houseWindow` und `building` (Fleck an der Hausecke) sind entfallen.
  Lichtkarte: Lichter wurden je Zeichenspalte (32 Pixel) neu gemeldet und aufaddiert, jetzt werden
  doppelte vor dem Aufbau entfernt. 16 statt 8 Stufen, vier Farbtöne (warm, rot, grün, weiß); Grün
  ist bei warmem Licht nur noch auf Flächen erlaubt, die auch bei Tag grün sind. Zeichenzeit nachts
  mit HD 1728 x 1216: 190 statt 187 ms je zwei Bilder samt PNG-Ausgabe.
  Laternen und Startbahn (27.12.2026):
  Laternenschein mit Radius 9 statt 26, Kopf und Fußpunkt je Laternenbild aus `kStreetlightHeads`
  (`PaintRoad.cpp`), Abstand zum Boden als `drop` in `addAtViewport`. Fest stehende Lampen
  (`isFixedLamp`) addieren sich nicht mehr, die stärkere zählt. Laternen beleuchten keine
  Stationsdächer mehr. `airfield` (zwei Lampen je Flughafenkachel) ist ersetzt durch `runwayEdge`,
  `runwayStart`, `runwayEnd` (`addRunwayLights` in `PaintStation.cpp`): Lage aus dem Aufsetzpunkt
  der Bewegungsknoten, 30 Einheiten neben der Bahnmitte, alle 16 Einheiten, passend zu den
  Lampen, die AIRPORT1 im Originalbild hat. Bei allen drei Originalflughäfen liegt die Bahn längs x.
  Ein Kegel in der Luft unter der Lampe wurde ausprobiert und verworfen (die Palette macht
  daraus graugrüne Streifen).
  Lichter sauber (28.12.2026). Nur Darstellung, keine Netzwerkänderung.
  - Kennungspuffer: Häuser, Bäume und Fahrzeuge teilten sich die Werte 3..239 per Hash; ab und zu
    hatte ein Haus die Nummer eines Zuges und wurde von dessen Lampen beleuchtet. Jede Art hat jetzt
    einen eigenen Bereich, Boden zählt nach Höhe (Tabelle in `Lights.h`). `Detail::groundZ` sagt, welche
    Höhe ein Licht erreicht (±1 Stufe).
  - `Walls` (`Lights.cpp`): Hausfußflächen im Kennungspuffer unterbrechen die Sichtlinie Lampe → Boden.
  - `layBeam`: Der Scheinwerferkegel wird je Bildpunkt auf den Boden zurückgerechnet (Richtung,
    Steigung, Länge in `Detail`); eigene Farbtafel (Tint 4) in `DayNight`.
  - Fenster der Fahrzeuge: Der runde Fleck je Wagen (`vehicleWindow`, bei Flugzeugen `cabin`) ist
    entfallen. `<OBJ>.hdl` neben `<OBJ>.hdp` nennt die Scheiben und Lampen jedes Bildes
    (`Hd::lightMaskOf`, `LitWindows::tagVehicle`), gebaut von `mods\hd-grafik\tools\lichtmaske.py` aus
    `modelle\lichtdaten.py` (Züge), `modelle\lichtdaten_flug.py` (Flugzeuge) und dem Materialbild
    (Busse, LKW, Trams). Ohne `.hdl` bleiben die Fenster dunkel; `WMCBUS` hat noch keine.
  - Schlusslichter am letzten Bauteil des letzten Wagens statt an dessen erstem.
  - Lichter wurden nur aus dem Streifen gemeldet, der gerade gezeichnet wurde; Kegel und Scheine endeten
    an dessen Rand in einer geraden Kante. `InvalidationGrid::traverseDirtyCells` fasst nebeneinander
    liegende Spalten zusammen, `gatherLights` merkt sich Lichter neben offenen Fenstern (400 ms).
    Zeit je Bild bei 1920x1080 HD, Nacht, Großstadt, mit Render im Hintergrund: 7,3 statt 11,8 ms.
  - Namen, Geldbeträge und Auftragsnummern: `Viewport::renderNightLabels` zeichnet sie nach der
    Abdunklung (`Main.cpp`), Bahnhofsschrift nachts weiß.
  - Prüfen: `OPENLOCO_LIGHT_TAGS=1` zeigt den Kennungspuffer, `OPENLOCO_LIGHTSHOT_TOWN=<n>` (mit
    `OPENLOCO_LIGHTSHOT_STATIC=1`) blickt auf die n-t größte Stadt, `OPENLOCO_LIGHTSHOT_TYPE=air` bzw.
    `=water` folgt Flugzeugen und Schiffen. Durch entfallene Lichtarten haben sich die Bits von
    `OPENLOCO_LIGHT_KINDS` verschoben (Reihenfolge von `Kind` in `Lights.h`).
  Stimmung (28.12.2026, sechs Ideen). Nur Darstellung, keine
  Netzwerkänderung; alles folgt aus Spielstand und Datum, nichts davon wird gespeichert.
  - Feuer: Industriebilder mit zusammenhängenden Flammenfarben (`LitWindows::tagFlames`) behalten nachts
    ihre Farbe und melden ein Licht (`Kind::fire`, `Reach::works`: Anlagen ganz, Boden zu einem Viertel).
    Eigene Farbtafel (Tint 5), denn mit dem Laternenlicht wurde Gras olivgrün. Industrien
    haben im Kennungspuffer den Bereich 26..45.
  - Spiegelungen: Wasser hat die Kennung 223 (`kTagWater`; `drawTag` lässt dafür das eine
    durchscheinende Bild zu). `drawReflections` spiegelt je Bildspalte an der Uferlinie nur Leuchtendes:
    Fenster über ihre Kennung, Lampen als Streifen. Licht wird addiert (`DayNight::shineOn`), gemischt
    wurde Gelb auf Blau grün.
  - Abend- und Morgenrot: `DayNight` kennt statt einer Dunkelstufe ein `Look` (Dunkelheit, Glut, Morgen,
    Wolken). Tabellen entstehen beim Wechsel. `isPlainDay()` statt „Stufe 0“ fragt, ob gefärbt wird.
  - Wetter: `Graphics/Weather.*`, je zehn Spieltage ein Würfel aus Datum und Jahreszeit. Die Bühne wird bei
    Regen wie bei Nacht jedes Bild neu gezeichnet. Titelbild und Editor haben kein Wetter.
  - Liegender Schnee (28.12., Wunsch des Nutzers): `Weather::lyingSnow()` rechnet die Höhe (0..6) aus dem
    Wetter der letzten 60 Spieltage, also ohne Speichern und auf beiden Rechnern gleich.
    `SurfaceElement::snowCoverage` bleibt unberührt, denn das ist Simulation. Je Feldecke liegt
    etwas anderes (`fallenAt`), `Hd::snowedLandImage` mischt daraus Flecken. Eigene Flecken, weil die
    Übergangsbilder des Originals bei dünnem Schnee fast leer sind; das Muster läuft über vier Felder,
    sonst wiederholt es sich sichtbar. Nur in der nächsten Zoomstufe mit `smoothLand` fleckig.
  - Schnee auf Häusern (28.12.):
    Ein Haus besteht aus gestapelten Bildern, das erste ist das Grundstück, das letzte das Dach.
    `Hd::snowedHouseImage` weißt nur diese beiden. Was am letzten Bild Dach ist, schätzt `roofOf` aus den
    Farben (oben häufig, unten nicht); Flachdächer haben die Farbe ihrer Wände, für sie steht die Wandhöhe
    je Haus in `kRoofHints`. An allen 49 Häusern der Testwelt angesehen, unbekannte laufen über die
    Schätzung. Fabriken, Häfen, Flughäfen und Bahnhöfe (`snowOnBuildingsHere`, `SnowOn::works/port`) nutzen
    dieselbe Tabelle; unbekannte bekommen nur eine dünne Kappe. Kühltürme, Schornsteine, Glasdächer und
    Landeplätze bleiben frei. Bei Häfen und Flughäfen ist das erste Objektbild das für das Menü, die
    Nummern in der Tabelle zählen ohne dieses.
  - Regen hören (28.12.): `Audio/WeatherAudio.cpp` errechnet den Klang beim ersten Bedarf, ohne Datei und
    fremde Aufnahme. Schleife ohne Naht, Kanal `ambient`, folgt `Weather::current()`. Anhören ohne Spiel:
    `OPENLOCO_DUMP_SOUNDS=<Ordner>` schreibt ihn als WAV. Grillen in Sommernächten waren kurz drin und sind
    auf Wunsch des Nutzers wieder entfernt: nicht wieder einbauen.
  - Kinomodus (28.12.): `Ui/Cinema.*`. Die Fenster bleiben offen und werden nur nicht gezeichnet und nicht
    getroffen (`isHidden` in `WindowManager.cpp`), danach ist alles wie vorher. Eigener Zufall für die
    Fahrzeugwahl, nie der des Spiels (der gehört zur gemeinsamen Welt). Beendet sich selbst, wenn ein
    Fehler- oder Abfragefenster aufgeht. Chat und Meldungen sieht man erst danach. Test:
    `OPENLOCO_LIGHTSHOT_WINDOW=cinema`.
  - Liniennummer (28.12.): `Vehicles/LineNumbers.*` fasst Busse bzw. Straßenbahnen mit gleicher Haltefolge
    zusammen (derselbe Schlüssel wie im Routen-Manager) und nimmt die kleinste Fahrzeugnummer
    (`ordinalNumber`) als Liniennummer. So bleibt sie gleich, wenn andere Linien kommen und gehen, und beide
    Rechner zeigen dieselbe, ohne etwas zu speichern oder zu senden. `paintLineNumber` (`PaintVehicle.cpp`)
    hängt das Schild als Bild an das Fahrzeug, darum verdecken Häuser es von selbst. Ort je Modell:
    `sign` in `data/vehicle-lights.yml` (vorn, oben, Breite, Höhe; Breite 0 = das Busbild hat schon eine dunkle Tafel) nur für die vier Busse mit
    echter Zieltafel (`RTMASTER`, `AILSA1`, `CLASSIC`, `36R`); alle anderen und alle Straßenbahnen ohne
    (Spielerwunsch: klein in der Tafel, aber als Zahl zu erkennen; ohne Haltefolge schwarz). `Hd::signImage`
    zeichnet Tafel und Ziffern in der Ebene der Busfront: dünne Linienzüge, knapp 4 Bildpunkte hoch,
    weiche Ränder (`kSignShades`), von 16 Teilpixel-Lagen die klarste. Gerade, ganze Bildpunkte wirkten
    aufgeklebt. Nachts behalten die Ziffern über die Kennung 239 (`kSignTag`) ihre Farbe. Test: `OPENLOCO_LINE_NUMBER=<n>`.
  - Nasse Straßen (28.12.): `Weather::wetRoads()` (0..3) folgt der Stärke des Schauers, der langsam
    anfängt und aufhört, ist also auf beiden Rechnern gleich. `Hd::wetRoadImage` rechnet aus dem Straßenbild ein dunkleres mit Pfützen;
    das Muster hängt am Ort in der Welt, läuft also über Feldgrenzen weiter. Nur in der nächsten Zoomstufe.
    Nasse Straße hat im Kennungspuffer den Bereich 199..222 (je Höhe), Fahrzeuge deshalb nur noch
    121..198. `drawOnWetRoads` zeichnet die Lichtstreifen nur auf diese Kennung, also nie auf Autos.
  - Dampf (28.12.): `Graphics/SoftSmoke.*` rechnet aus jedem Rauchbild des Spiels eine weiche, durchsichtige
    Wolke gleicher Größe (nur HD). Dieselabgas ist im Original ein durchsichtiger Schatten (`isBlended`) und
    bleibt dunkel. Weißer Dampf hat im Kennungspuffer eine gemeinsame Kennung (`Lights::tagOfSteam`) und fängt
    immer etwas Licht, sonst wäre er nachts kaum zu sehen; am Schornstein leuchtet `Kind::steamGlow`, nur
    auf Dampf. Vergleich: `OPENLOCO_SOFTSMOKE=0`, Test: `OPENLOCO_LIGHTSHOT_STEAM=<Nummer>` (4 = Dampf).
  - Nachtfarben (28.12.): `DayNight::buildMap` meidet für Grau und Weiß die violetten Farben der Palette,
    ebenso für Blaugrün (Wasser der HD-Brunnen).
  - HD-Szenerie (28.12., nur Darstellung): `Hd::snowedHouseImage` legt Schnee in doppelter Auflösung auf
    Häuser. Was unter freiem Himmel liegt, steht in `<OBJEKT>.hds` neben dem Paket (ohne Datei gilt das alte
    Verfahren). `LitWindows` nimmt die Scheiben eines Hauses aus `<OBJEKT>.hdl` (gleiches Format wie bei
    Fahrzeugen, je Bild Läufe mit Fensternummer) und zündet auch graues Glas (`kGlassColours`) und Gardinen
    (`kCurtainColours`) an. `wetted` rechnet Straßen in doppelter Auflösung. Bilder ohne Paket werden wie
    bisher verdoppelt. Test: `OPENLOCO_LIGHTSHOT_FIND=<Art>:<n>`, für Häuser `house:<OBJEKTNAME>:<n>`, für Flughäfen und Häfen `airport:` bzw. `dock:<OBJEKTNAME>:<n>`; steht keiner auf der Karte, lädt `buildStation` (Showcase.cpp) das Objekt und baut ihn auf den ersten baumfreien Platz. Hafenlampen: `addDockLights` (PaintStation.cpp), drei feste Punkte je Hafen, verdeckte werden je Ansicht weggelassen.
  - Scharfer Boden (28.12., nur Darstellung): `smoothLandImage`, `snowedLandImage` und `landSlopes` in `HdSprites.cpp`
    rechnen zusätzlich auf den Paketbildern (`sharpGround`, Maßstab 2). `landGrid` teilt die Kachel in zwei ebene
    Dreiecke (Knick waagerecht, wenn linke und rechte Ecke gleich hoch sind); ein Dreieck, das genau von der Kante
    gesehen wird, übernimmt in `landSlopes` den Ton des anderen. `LandImage::sharp` ist ein `shared_ptr`, weil dasselbe
    Bild mehrmals gebraucht wird. Varianten je Kachel über `fieldImage` in `PaintSurface.cpp`.
  - Herausgezoomt (28.12., nur Darstellung): `Hd::smallElement(Bild, Zoomstufe)` halbiert das Paketbild je Stufe
    (`halved`), `drawImagePaletteSet` in `SoftwareDrawingContext.cpp` nimmt es statt des Originals. Bodenobjekte (land, snow,
    water, cliffEdge, gemerkt in `noteObjectImages`) bleiben beim Original, sonst ginge die Körnung verloren. `houseImage`,
    `snowedHouseImage` und `wetRoadImage` rechnen ebenfalls auf der verkleinerten Fassung. `LitWindows::tag` nutzt die
    Fensterlisten (`.hdl`) jetzt in jeder Zoomstufe. Grenzen und Spielzustand kommen weiter vom Original.
  - Durchsichtige Fenster (28.12., nur Darstellung): `noteWindowDrawn(…, seeThrough)` lässt Stellen scharf, an denen ein
    Fenster mit `WindowFlags::transparent` nichts gezeichnet hat (Stücke ab 8 Bildpunkten; einzelne gleiche Farben sind Zufall).
  - Feldvarianten (28.12., nur Darstellung): `fieldImage` in `PaintSurface.cpp` wählt bei Zoom 0 über `Hd::houseImage`
    je Kachel ein Bild (Nummer + 1000·n) für Industriefelder und deren Bäume (Bild 19/20). Die Wahl folgt nur aus der
    Kachelposition, kein Spielzustand. Für Aufnahmen ohne Zug: `OPENLOCO_LIGHTSHOT_TRAIN=none`.
  - Hausentwürfe (28.12., nur Darstellung): `Hd::houseImage(Bild, Entwurf, Stockwerk)` ersetzt `storeyImage`,
    `Hd::houseDesigns` zählt die Entwürfe im Paket (Bildnummer + 10000·n, Blickfänge ab n = 50, die nur auf
    etwa jedem 29. Bauplatz stehen). Hat ein Objekt Entwürfe, zeigt das Spiel auch Entwurf 0 herausgezoomt aus dem Paket. `houseDesignHere` in
    `PaintBuilding.cpp` wählt nach der nächsten Stadt und dem Bauplatz (kein Zufall, kein Zustand, nichts im
    Spielstand oder im Netz). Mehrspieler: Jeder sieht, was sein eigenes HD-Paket hergibt, die Welt ist gleich.
  - Suche (28.12.): `Ui/Windows/SearchWindow.cpp`, Fensterart 69, Kürzel `openSearch`. Vergleicht die
    fertig formatierten Namen, Umlaute eingeschlossen. Prüft beim Klick, ob das Ziel noch existiert.
  - Gewinn je Linie (28.12.): `Ui/Windows/RouteManager.cpp`. Gleiche Linie heißt gleiche Haltefolge,
    egal bei welchem Halt sie beginnt (kleinste Drehung als Schlüssel), und gleiche Fahrzeugart. Gewinn
    wie in der Fahrzeugliste (`totalRecentProfit() / 4`). Suche und Linien sind nur Anzeige; Auswahl und
    Löschen laufen über die bisherigen Befehle.
  - Stationsnamen: `World/StationLabels.*` wählt je Zoomstufe unabhängig vom Bildausschnitt, damit beim
    Verschieben nichts kommt und geht. Trefferprüfung (`getStationNameInteractionInfo`) und Zeichnen fragen
    dieselbe Funktion. Mit aktivem Werkzeug sind alle Namen da.
  - Haltestellen je Stadt (28.12., Rückmeldung des Nutzers: ausgeblendete Haltestellen waren nicht mehr zu
    finden, etwa zum Abreißen): vierte Seite in `Ui/Windows/TownWindow.cpp` (`Stations`,
    `Town::openStations`). `StationLabels::readTownWindows` sieht vor jedem Zeichnen nach, welche
    Stadtfenster diese Seite zeigen (statt sich melden zu lassen, damit nach dem Schließen nichts hängen
    bleibt), und zeigt deren Namen in jeder Zoomstufe; die Zeile unter der Maus hebt ihr Schild hervor.
    Der Knopf ruft nur `StationPicker::build`, abgerissen wird weiter über den üblichen Befehl der Karte.
    Nur Anzeige, keine Netzwerkänderung. Test: `OPENLOCO_LIGHTSHOT_STOPS=<Zeile>[b|c|v|V]` mit
    `OPENLOCO_LIGHTSHOT_TOWN` (b Knopf, c schließen, v Auge-Menü, V Haken setzen, m die ersten vier
    eigenen markieren, M zusätzlich über Knopf und Rückfrage abreißen; bei m/M nimmt der Test die Stadt
    mit den meisten eigenen Haltestellen, die Rückfrage liegt als `question.png` neben `lightshot`).
  - Mehrere Haltestellen auf einmal abreißen (28.12.): Kästchen nur bei eigenen Stationen mit Straßenteil
    (`canBeMarked`); Gleise, Häfen und Flughäfen bewusst nicht, weil ein Fehlklick dort viel zerstört.
    `partsOf` sucht je Feld das Straßenstück unter dem Haltestellenelement und baut denselben Befehl, den
    ein Rechtsklick auf der Karte auslöst (`RoadStationRemovalArgs`). `Town::removeStops` schickt je Teil
    einen eigenen Befehl mit `Flags::apply` über den üblichen Weg: Der Host führt aus und verteilt, es gibt
    also **keinen neuen Befehl und keine neue Netzwerkversion**. Die Markierungen sind reine Anzeige
    (`_marked`) und verlassen den Rechner nicht. Nach der Rückfrage werden die Teile neu gesucht.
    Stationen ohne jede Verkehrsart (gerade abgerissen, Name noch reserviert) stehen nicht in der Liste.
    Selbsttest: Schritte `stops-remove`/`stops-check`, Ergebnis `stops-removed`.
  - Weiche Hügel: `Hd::smoothLandImage` erzeugt je Bodenbild und Eckfarben ein Bild mit eigener Nummer
    (hinter den Füllstufen, ab 12288 wird zwischen zwei Bildern aufgeräumt). Je Hangbild zählen die Dreiecke einzeln (`LandSlope`), sonst
    wurden flache Hälften zu hell. Schnee und Felder bleiben, wie sie sind; nur Zoomstufen mit voller
    Bildgröße.
  - Prüfen: `OPENLOCO_FORCE_PHASE=<0..1>` (0,45 Abend, 0,97 Morgen), `OPENLOCO_FORCE_WEATHER=rain|snow<0-9>`
    (Ziffer = Schneehöhe), `OPENLOCO_LIGHTSHOT_WINDOW=routes|lines|search:<Text>|jump:<Text>` (mit
    `OPENLOCO_LIGHTSHOT_TOWN`), `OPENLOCO_LIGHTSHOT_INDUSTRY=<Objektname>`, `OPENLOCO_LIGHTSHOT_SHORE=<n>` (n-t bestes Ufer mit Häusern),
    `OPENLOCO_DRAW_TIME=1` (Zeit je Bild im Log, Marker `DRAW-TIME`).
  Kurven-Abschneiden (14.12.2026): Auch mit dem HD-Rand flackerte die Busfront in Kurven
  weiter (Nutzer). Ein Standbild-Clip (RTMASTER, Zug 28 in `HD-Review-Busse.SV5`) zeigte
  in einem Bild die Front schräg abgeschnitten, und zwar genauso ohne HD (`OPENLOCO_HD=0`):
  ein Fehler des Originals. Eine vorübergehende Ausgabe der Sortier-Box je Bild (wieder
  entfernt) ergab: `kBoundingBoxFactorsByYaw` (0x005001B4) ist in der zweiten Hälfte
  (Einträge 17-31, Fahrt auf dem Bildschirm nach unten/oben) viel kleiner als die
  Spiegeleinträge 15-1, bei 22 z. B. 4×16 statt 16×16, bei 24 10×10 statt 18×18 Einheiten
  (Bus, halfLength 54). Die Box endete vor der Front, das Straßenstück der Kachel davor
  wurde nach dem Bus sortiert und übermalte die Nase. Ein Körper belegt bei Gier 16+k
  dieselbe Fläche wie bei 16-k, darum wiederholt die zweite Hälfte jetzt die erste.
  Kontrolle: derselbe Clip mit HD, nur Bild 68 ändert sich (Front jetzt ganz), die
  Tunneleinfahrt bleibt unverändert. Nur Malreihenfolge, kein Spielzustand, keine
  Netzwerkänderung.

Präsentationsbilder und GIFs für die Seite der Spieler liegen außerhalb von Git unter
`C:\OL\_lokal\testbilder\praesentation` (Abendstufe 6 – Stufe 8 ist für Bilder zu dunkel und
körnig). Beta-Paket mit Zip: `C:\OL\_lokal\verteilung\v4.13-beta1`.

**Übernahme nach `main` (10.12.2026, v4.14):** Die Spieler fanden den Stand von Beta 5
releasereif. Dateiweise von `experimentell` übernommen (`git checkout experimentell -- …`):
`VehicleLamps.*`, `LampTrack.*`, `Lights.*`, `Paint.cpp`, `PaintVehicle.cpp`, `Showcase.cpp`,
`CommandLine.*`, `Screenshot.*`, `Platform.Windows.cpp`, `CMakeLists.txt`,
`engine\data\vehicle-lights.yml`. Nicht übernommen: Lizenztexte von `experimentell`
(„Alle Rechte vorbehalten“), die HD-Grafik (`HdSprites.*`, `mods\hd-grafik`, noch nicht
committet) und die älteren Stände von `SelfTest.cpp` und den Sprachdateien (auf `main`
neuer). Ohne Selbsttest veröffentlicht (Wunsch des Nutzers); die Lichter sind reine
Darstellung, jeder Rechner zeichnet sie für sich.

---

### 37. Beitritt auf schlechter Leitung: leere Welt, Absturz (v5.0, 30.12.2026, ohne Protokolländerung)

Gefunden mit einem Selbsttest über eine absichtlich gestörte Leitung (`scripts\netzstoerung.py`:
Pakete verloren, verzögert, vertauscht, doppelt). Client-Log: `NET-XFER: world arrived, 0 chunk(s)`
im Sekundentakt, „Unable to load S5", danach Absturz im Titelmenü; der Host meldete nur einen
Zeitablauf. **Ursache:** Die Welt kommt als Kopf (`RequestStateResponse`, Zahl der Stücke) und
rund 400 Stücke. UDP hält keine Reihenfolge, und ein verlorenes Paket kommt erst nach einer
Sekunde noch einmal. War ein Stück vor dem Kopf da, verglich der Client „1 Stück von 0", hielt die
Welt für vollständig und lud einen leeren Spielstand. Kam der Kopf danach an, setzte er den
Zähler auf 0 zurück, die früheren Stücke zählten nicht mehr mit, und der Beitritt hing für immer.
Der Fehler steckt in allen Versionen seit v1.0 und trifft jede Leitung, auf der genau dieses eine
Paket verloren geht oder überholt wird.

**Behoben in `NetworkClient`:** Die Zähler werden beim *Anfragen* zurückgesetzt, nicht beim Kopf.
`finishStateTransfer()` läuft nach dem Kopf und nach jedem Stück und tut erst etwas, wenn die Zahl
bekannt ist und alle Stücke da sind; danach vergisst es die Übertragung, damit eine Wiederholung
sie nicht noch einmal startet. Passt die Gesamtgröße nicht, fragt es neu an, statt Müll zu laden.
Ein spät wiederholtes Ping setzt außerdem `_localTick` nicht mehr zurück (`std::max`).

**Bewusst nicht gemacht:** alle Pakete in strenge Reihenfolge zwingen. Ein verlorenes Paket kommt
nach 1000 ms (`kRedeliverTimeout`), so lange stünde dann das ganze Spiel. Befehle haben ihren Index
und Tick und vertragen die Unordnung (`CMD-DROP`).

**Zweiter Fund, `NetworkServer::onReceivePacket`:** Ein doppeltes `connect`-Paket (auf dem Weg
verdoppelt oder wiederholt, weil die Bestätigung verloren ging) legte einen zweiten Client für
dieselbe Adresse an, solange der Haupt-Thread den ersten noch nicht übernommen hatte. Jetzt geht
es an die schon wartende Verbindung. Sperren in der Reihenfolge des Haupt-Threads: erst
`_incomingConnectionsSync`, dann `_clientsSync`.

Kleinere Funde derselben Durchsicht: Regengeräusch lief in der Pause weiter (`WeatherAudio.cpp`),
Host und Client auf demselben Rechner schrieben dieselbe Hilfsdatei `autosave.tmp` (`S5.cpp`, jetzt
Name des Spielstands + `.tmp`), „Alle auswählen" in der Linienansicht wählte auch Fahrzeuge, die
dort nicht stehen (`RouteManager.cpp`), ein abgeschnittenes HD-Paket zeigte leere statt alter
Bilder (`HdSprites.cpp`).

**HD-Grafik an und aus:** `hd_world` war in v5.0 von Anfang an eingeschaltet. Danach ist es aus (Wunsch vom
30.12.2026: Der Mehrspieler ist die Hauptsache, die Grafik ein Angebot); gespeicherte Einstellungen bleiben. Es wirkt nur, wenn im
Ordner `hd` neben der exe Pakete liegen (`Hd::packsInstalled`). Auswahl „Original / HD“ in den
Optionen, Reiter „Rendering“ (`Options.cpp`); in v5.0 noch ein Häkchen, seit 30.12.2026 eine Liste, damit beide
Möglichkeiten einen Namen haben. Foto davon: `OPENLOCO_LIGHTSHOT_WINDOW=options:1,14=` (`14=0` wählt „Original“). Die Pakete sind Teil der Spiel-Zip, kein Extra-Download.
`dayNight` ist bei neuen Installationen ebenfalls an; vorhandene Einstellungen bleiben.

**Dass v5.0 mit Netz 17 weiterspielt,** ist geprüft: v4.14, v5.0 mit und v5.0 ohne HD-Pakete rechnen
8.000 und 40.000 Ticks auf zwei Karten zu Byte für Byte gleichen Spielständen (`simulate`).

### 38. Verschiedene Einstellungen, verschiedene Welten: die Regeln des Hosts gelten (v5.0, 30.12.2026, ohne Protokolländerung)

Acht Einstellungen verändern die *Berechnung* der Welt, wurden aber auf jedem Rechner aus der eigenen
`openloco.yml` gelesen: Pannen aus, KI-Firmen aus, Zeitstrafe beim Laden aus, Stadtwachstum aus, Züge
wenden am Signal, Stationsgröße unbegrenzt, Ladung beim Umbau behalten, gesperrte Fahrzeuge baubar.
Abgeglichen wurde nichts, die Anleitung nannte nur zwei davon als „muss gleich sein“. Ein Häkchen
Unterschied genügte für einen Desync, und die automatische Reparatur half nicht: Sie überträgt
die Welt, nicht die Einstellung, also lief es gleich danach wieder auseinander. Dazu kam ein
versteckter Fall ohne jedes Zutun: `trainsReverseAtSignals` war bei neuen Installationen an, in einer
älteren `openloco.yml` ohne diesen Eintrag aber aus (`Config.cpp`, jetzt überall an).

**Behoben mit `Network/WorldRules`:** Der Host hält seine Werte beim Öffnen des Servers fest
(`freezeWorldRules`) und schickt sie im Kopf der Weltübertragung mit (`RequestStateResponse::worldRules`,
ein Bit je Regel, höchstes Bit = „bekannt“). Der Client übernimmt sie beim Laden der Welt, auch bei jeder
Reparatur; seine eigenen Einstellungen bleiben unberührt und gelten nach dem Spiel wieder. Simulation und
Spielbefehle fragen nur noch `Network::isWorldRule()`, **nie `Config::get()`**. In den Optionen und im
Cheat-Fenster zeigen die Häkchen während des Spiels die Werte des Hosts und sind grau: Ein Wechsel
mitten im Spiel müsste auf beiden Seiten im selben Tick geschehen.

**Netz bleibt 17:** Das Feld hängt hinten am Paket. Ein älterer Client liest nur den vorderen Teil, ein
älterer Host schickt es nicht, dann steht dort 0 und der Client nimmt wie bisher seine eigenen Werte
(`NET-RULES: the host is older than v5.0`).

**Testen:** `OPENLOCO_RULES_FLIP=<Zahl>` dreht auf einer Seite die Regeln um (0xFF = alle acht), weil sich beide
Seiten des Selbsttests eine `openloco.yml` teilen: `selbsttest.ps1 -ClientUmgebung 'OPENLOCO_RULES_FLIP=0xFF'`.

---

### 39. Verdecktes Fenster bremst das Spiel (v5.0, 30.12.2026)

Der Selbsttest für das Release brach am Zeitlimit ab: 31 statt 40 Ticks je Sekunde, beim Vorspulen 85 statt
120, Welten gleich. Ursache ist die Windows-Uhr: Ohne besonderen Wunsch weckt Windows ein schlafendes Programm nur
alle 15,6 ms. SDL bittet um 1 ms, aber Windows 11 beachtet das nicht mehr, sobald das Fenster verdeckt,
minimiert oder stumm ist. `fixedUpdate` schläft in Schritten von 1 ms, braucht dann zwei Weckrufe (31 ms) für einen
Tick von 25 ms, und `MaxUpdateTime` wirft den Rest weg. Wechselt der Host in ein anderes Fenster, läuft das Spiel für
beide langsamer. **Behoben:** `Platform::requestPreciseTimer()` setzt `timeBeginPeriod(1)` und schaltet das
Ignorieren für diesen Prozess ab (`SetProcessInformation`, `ProcessPowerThrottling`). Gemessen mit unsichtbarem
Fenster: wieder 40 und 120. `release.ps1` gibt dem Selbsttest außerdem 1200 s statt 660 s.

---

## Funktionen, die dazugekommen sind

- **Erleuchtete Hausfenster** (v4.5, `Paint/PaintBuilding.cpp`, Lichtart
  `houseWindow`). Fertig gebaute Stadtgebäude (keine Sonderbauten) leuchten
  nachts warm, etwa zwei von drei; welche, legt die Kachelposition fest,
  damit nichts flackert. Das Spiel weiß nicht, wo ein Gebäude Fenster hat;
  seit v4.7 sitzt der Schein unten an der Ecke zum Betrachter (Erdgeschoss),
  bei 2×2-Gebäuden nur an der vordersten Kachel. Licht-Masken für eigene
  Häuser (genaue Fensterlage) wären der nächste Schritt.

- **Klonen ohne Route** (v4.11, `GameCommands/Vehicles/CloneVehicle.cpp/.h`,
  Fahrzeugfenster-Menü am Bau-Knopf, String 2585). Wunsch der Spieler: eine
  neue Linie mit demselben Fahrzeug aufziehen, ohne erst die Route zu
  löschen. `VehicleCloneArgs::withoutOrders` reist in `edx` (Marke „NORD",
  sonst wie bisher mit Route). Menü jetzt: Ändern, Klonen, Klonen (ohne
  Route), Ersetzen. Selbsttest-Fall `clone-without-route`.

- **W A S D zum Bewegen der Karte** (v4.11, `Input/Keyboard.cpp`, Optionen →
  Steuerung, Config `wasdScrolling`, Standard aus, Strings 2586/2587). Wie die
  Pfeiltasten, nur ohne Umschalt/Strg gedrückt. W/A/S/D sind ab Werk mit
  Wasser, Flughäfen, Stationsliste, Häfen belegt: Mit eingeschalteter Option
  gehen diese Kürzel mit Umschalt (oder man belegt sie in der Tastenliste um).

- **Eigene Songs verwalten** (v4.11, `Ui/Windows/OwnSongs.cpp`, Knopf in der
  Jukebox, `WindowType::ownSongs` = 68, Strings 2588–2598). Liste aller
  importierten Songs (Jukebox' eigene Titel aus `%AppData%\OpenLoco\music`),
  Abspielen, Löschen mit Rückfrage (Datei wird entfernt, Liste neu geladen;
  läuft gerade ein eigener Song, wird die Musik solange angehalten, weil
  sich die Song-Nummern verschieben und die Datei offen ist), „Im Ordner
  zeigen". Log `MUSIC: deleted own song …`.

- **Kein Terminal-Fenster mehr** (v4.10, `src/OpenLoco/CMakeLists.txt`,
  `cmake/make-console-exe.ps1`). `OpenLoco.exe` ist ein Windows-Programm
  (`/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup`, `main()` bleibt) – Wunsch der
  Spieler, das aufspringende Fenster voller Logzeilen wirkte beängstigend.
  Beim Bauen entsteht daneben `OpenLoco-Konsole.exe`: **dieselbe Datei** mit
  dem PE-Feld „Subsystem" auf Konsole gestellt (Byte bei e_lfanew+24+68),
  also gleiche pdb, `CRASH-STACK` löst für beide auf. Ohne Konsole ist
  `stdout` ungültig und `fmt::print` warf beim ersten Log
  („bad file descriptor") – das beendete das Spiel, im ersten Selbsttest
  sofort zu sehen. `Diagnostics/src/LogTerminal.cpp` prüft darum vorab
  (`_get_osfhandle`) und schweigt ohne Konsole; die Logdatei hat ihren
  eigenen Ausgang. `build-auffrischen.cmd` kopiert die Konsolen-exe mit.

- **Ausgaben-Hinweis statt Rückfrage** (v4.10, `Network/ExpenseGuard.cpp`).
  Auf großen Karten sind 50.000 im Monat nichts, und die OK/Abbrechen-Box
  kam ständig. Jetzt ein Hinweis (Fehlerfenster ohne Ton, verschwindet
  selbst), je Art höchstens einmal pro Spielmonat; der Befehl läuft immer.
  Grenzen weiter in `openloco.yml`. Log `EXPENSE-WARNING … notice shown`.

- **Alle Logs exportieren** (v4.10, `Network/DesyncReport.cpp`, früher
  „Desync-Bericht erstellen"). Packt die sechs neuesten Logs und jeden
  Desync-Spielstand der letzten 24 Stunden (bis zu zehn) in die Zip, auch
  außerhalb eines Netzwerkspiels im Karten-Menü erreichbar.

- **Werkzeug `--lightshot N`** (v4.10, `Showcase.cpp`). Mit Spielstand und
  `OPENLOCO_FORCE_NIGHT=8`: folgt dem schnellsten Zug bei Zoom 0 und schreibt
  N Bilder (jeden vierten Tick) als `%AppData%\OpenLoco\lightshot\frame_NNN.png`
  – direkt aus dem Bild des Spiels, unabhängig vom Desktop (Fenster darf
  minimiert sein). So wurden die Lichtfehler am fahrenden Zug gefunden. Log
  `LIGHTSHOT:`.

- **Routen-Manager als Dropdown** (v4.12, `ToolbarTop.cpp` `routeMenuMouseDown`/
  `routeMenuDropdown`, `RouteManager::open(filter)`, Texte 2599/2600, 2553/2554
  umbenannt in „Routen-Manager"). Wunsch der Spieler: Alle Leistenknöpfe klappen ein Menü
  auf, nur dieser öffnete per Einzelklick ein Fenster. Eintrag 0 = alle Fahrzeuge (mit
  Logo über `Dropdown::setItemPainter`), danach je kaufbarer oder noch vorhandener
  Fahrzeugart ein Eintrag mit eigenem Piktogramm und der Anzahl; `_routeMenuFilters` merkt
  sich den Filter je Zeile (0 = alle, sonst `VehicleType` + 1, wie der Filterknopf im
  Fenster). Die Hover-Ausnahme in `onMouseHover` ist entfallen. Neues Logo
  `kRouteManagerIcon`: Streckennetzplan (rote, blaue, grüne Linie, weißer Umsteigeknoten,
  dunkler Grund), von den Spielern aus drei Entwürfen gewählt. Die Fahrzeugarten zeichnet
  `drawRouteTypeIcon` aus `kRouteTypeIcons` (Reihenfolge wie `VehicleType`): weiße
  Piktogramme im Stil von Bahnhofsschildern auf einem Schild in der Linienfarbe, Fahrzeuge
  von vorne, Flugzeug von oben. Bewusst nicht die Seitenansichten aus dem Spiel, die in
  jedem Fahrzeugmenü stehen („immer die gleichen Bilder"). Entwürfe und Vorschau entstehen
  mit einem kleinen Python-Generator; das Raster ist 26×23 wie alle `PixelIcons`. Der
  Knopf sinkt bei offenem
  Menü einen Pixel ein wie die Spielknöpfe. Reine Oberfläche, keine Netzwerkänderung.
  Dabei (Review 03.12.2026) behoben: Die Auswahl `_selected`/`_template` liegt in
  statischen Variablen. `refreshRows` warf nur IDs weg, die gar kein eigenes Fahrzeug mehr
  sind; nach dem Laden eines anderen Spielstands konnte eine ID aber ein *anderes* eigenes
  Fahrzeug bezeichnen, und ein Typwechsel über das neue Menü ließ die alte Auswahl
  unsichtbar stehen. Jetzt leert `open()` die Auswahl bei neuem Fenster und bei
  Typwechsel, wie es der Filterknopf schon tat.

- **Routen verwalten** (v4.9, `Ui/Windows/RouteManager.cpp`, Knopf in der
  oberen Leiste links neben „Fahrzeuge" mit Pixel-Symbol `kRouteManagerIcon`
  in `ToolbarTop.cpp`, Strings 2553–2576, `WindowType::routeManager` = 67).
  Wunsch nach dem sechsten Internet-Spiel: Routen wurden Auftrag für Auftrag
  gelöscht (im Client-Log 40 `vehicleOrderDelete` am Stück) und Fahrzeug für
  Fahrzeug kopiert. Das Fenster listet alle eigenen Fahrzeuge (Filter per
  Klick: alle, Züge, Busse, LKW, Straßenbahnen, Flugzeuge, Schiffe) mit Zahl
  der Aufträge und den Haltestellen. Klick wählt eine Zeile, Strg+Klick macht
  sie zur Vorlage (Sternchen). Knöpfe: alle/keine wählen, „Routen der Auswahl
  löschen", „Alle Routen löschen" (beide mit Rückfrage, Fahrzeuge fahren ohne
  Fahrplan weiter), „Vorlage auf Auswahl übertragen" (nur an Fahrzeuge
  gleicher Art und gleichen Modus, sonst käme je ein Fehlerfenster).
  Alles läuft über den replizierten `vehicleOrdersCopy`, ein Befehl pro
  Fahrzeug; **ohne Quelle (`EntityId::null`) löscht er die Route** – darum
  **Netzwerkversion 13** (ein v12-Build lehnte das ab). Auswahl und Vorlage
  sind reine Fensterzustände, verkaufte Fahrzeuge fallen von selbst heraus.
  Selbsttest: Fall `ordersclear` (der Client löscht die Route, die der
  Kopier-Fall gerade übertragen hat; der Host hat dabei das Fenster offen).

- **Kredit aufnehmen / tilgen** (v4.10, `Ui/Windows/CompanyWindow.cpp`,
  Strings 2547–2549, 2552, 2577–2583). Rückmeldung zu v4.8: das Feld mit dem
  ganzen Kredit, den man ausrechnen und überschreiben musste, verwirrte.
  Jetzt zwei Knöpfe mit **leerem** Feld: „Kredit aufnehmen…" leiht den
  Betrag zusätzlich (oder „max"), „Kredit tilgen…" zahlt ihn zurück (oder
  „alles", so viel das Geld erlaubt). Zu viel → Fehlerfenster mit dem
  möglichen Betrag („Zu viel – deine Bank leiht dir höchstens noch …", „So
  viel Kredit hast du nicht …", „Dafür reicht dein Geld nicht …"), über
  `FormatArguments::common()` an `Error::open`, nichts wird gesendet.

- **Kredit eintippen, Höchstkredit sehen** (v4.8, `Ui/Windows/CompanyWindow.cpp`,
  Strings 2547–2552). Im sechsten Internet-Spiel kostete ein einziger
  Kredit rund 370 `changeLoan`-Befehle (einer je 1.000 beim Gedrückthalten
  von „+"). Jetzt gibt es im Finanzfenster den Knopf „Kredit eingeben…": ein
  Textfeld, vorbelegt mit dem aktuellen Kredit; eine Zahl (Punkte, Kommas,
  Währungszeichen werden übergangen) oder „max" setzt den Kredit mit einem
  einzigen Befehl. Die Zahl gilt in der angezeigten Währung (intern geteilt
  durch 2^`factor` des Währungsobjekts, wie `formatCurrency` multipliziert),
  über dem Höchstkredit kommt seit v4.10 die Fehlermeldung der Bank (vorher
  wurde still gekappt, Rückmeldung des Spielers: „da muss eine Fehlermeldung
  kommen"), lokal ohne Befehl. Daneben stehen „Höchstkredit" (dieselbe
  Grenze wie `ChangeLoan.cpp`: `getInflationAdjustedCost(getMaxLoanSize(),
  0, 8)`) und „Noch möglich". Rückzahlung über das vorhandene Geld hinaus
  lehnt der Befehl ab wie bisher („nicht genug Geld").

- **Licht wie Licht statt Scheiben** (v4.7, `Graphics/Lights.cpp`,
  `Graphics/DayNight.cpp`, `Paint/Paint.cpp`, `Viewport.cpp`). Rückmeldung
  der Spieler: die Lichter sähen aus wie UFOs, gingen durch Häuser und die
  Tram, die Lok sei dunkel. Vier Ursachen, vier Änderungen:
  - **Aufhellen → Nacht zurücknehmen.** Bis v4.6 malte jedes Licht nach der
    Abdunklung eine aufgehellte Scheibe mit weißem Kern – heller als am Tag.
    Jetzt baut `Lights::buildLightMap` vor `DayNight::apply` eine Lichtkarte
    (0..8 je Bildpunkt, weicher Abfall `(1-d)²`, sich überlagernde Lichter
    addieren sich), und `apply` nimmt dort mit eigenen Tabellen die Nacht
    teilweise zurück: Tagesfarbe, warm getönt wie Glühlicht (R×1,05, G×0,88,
    B×0,62), höchstens 85 % – nie heller als der Tag. Die Tabellen
    (`buildLitMaps`) werden nur beim Wechsel der Dunkelstufe neu gerechnet.
    Danach zeichnet `Lights::drawSources` nur die Quelle selbst: ein bis
    zwei Bildpunkte (Glühbirne, Scheinwerfer, Signal).
  - **Verdeckung.** Jedes Sprite des Hauptfensters wird beim Zeichnen ein
    zweites Mal als einfarbige Silhouette in einen Markierungspuffer gemalt
    (gleiches Layout wie der Bildschirm, `Lights::tagTarget`, eine zweite
    `SoftwareDrawingContext` je Zeichenspalte in `Viewport::paint`): 1 =
    Boden (Gelände, Straße, Gleis, Station), 2..255 = ein bestimmtes Objekt
    (Gebäudekachel, Baum, Fahrzeug; Wert aus Kachelposition bzw.
    Entity-Nummer). Laternen, Bahnsteige, Häfen, Signale und Scheinwerfer
    erhellen nur Boden-Bildpunkte – das Haus oder die Tram davor bleibt
    dunkel, und ihre Glühbirne ist dahinter verdeckt. Fenster- und
    Wagenlicht erhellt nur sein eigenes Objekt (vorher fiel das Fensterlicht
    eines Hauses auf das Hochhaus davor). Läuft nur, wenn Lichter an sind
    (ab Dunkelstufe 3), tagsüber kostet es nichts.
  - **Falsche Position.** Haus-, HQ-, Stations- und Bahnübergangslichter
    nahmen ihre Kachel aus `session.getSpritePosition()` – das wird aber nur
    für Fahrzeuge gesetzt, bei Kacheln steht dort das zuletzt gezeichnete
    Fahrzeug. Darum saßen Fensterlichter als runde Flecken auf fremden
    Dächern und Wänden, und welches Haus leuchtet, wechselte mit dem
    Verkehr. Jetzt `getUnkPosition()`, die Kachel, die gerade gezeichnet
    wird. Gefunden, indem die Fensterlicht-Punkte testweise rot markiert
    wurden (`OPENLOCO_LIGHT_KINDS`, s. u.).
  - **Lok ohne Licht.** Der Scheinwerfer saß an der Position des
    Zugkopf-Entities, die nicht dort liegt, wo die Lok gezeichnet wird. Jetzt
    am vorderen Drehgestell des ersten Wagens.

  v4.10, gefunden mit `--lightshot` auf Aerophobia: Brückenträger zählen als
  Objekt (ein Scheinwerfer hellte das Fachwerk vor dem Zug auf), die
  Glühbirne von Laternen und Scheinwerfern ist verdeckt, wo etwas davor
  steht (der Scheinwerfer darf auf seinem eigenen Wagen leuchten), und bei
  eingeschaltetem Licht zeichnet das Hauptfenster jede Runde die ganze
  Ansicht neu (`Main.cpp onUpdate`) – sonst fehlte im neu gezeichneten
  Streifen um einen fahrenden Zug der Schein von Laternen knapp außerhalb.

  Diagnose: `OPENLOCO_LIGHT_KINDS=<Bitmaske>` zeigt nur die Lichtarten mit
  gesetztem Bit (Bit n = n-ter Eintrag von `Lights::Kind` in `Lights.h`, Laterne = 1). Zusammen mit
  `OPENLOCO_FORCE_NIGHT=8` und einem Screenshot lässt sich jede Lichtart
  einzeln ansehen.

- **Signale und Bahnübergänge leuchten** (v4.4, `Paint/PaintSignal.cpp`,
  `Paint/PaintRoad.cpp::paintLevelCrossing`). Der Signalkopf (oberes Ende
  des Signal-Sprites) bekommt nachts einen kleinen roten oder grünen
  Lichtpunkt, nach demselben Zustand, nach dem das Spiel seine Licht-Sprites
  setzt (`hasGreenLight`/`hasRedLight`). Ein schließender oder geschlossener
  Bahnübergang (`unk6l() != 0`) blinkt rot an den vier Pfosten, je zwei im
  Wechsel (alle 16 Ticks). Lichtarten `signalRed`, `signalGreen`,
  `crossingRed` mit farbigem Kern (`Colour::red`/`green`, Stufe 9).

- **Fahrzeuglichter** (v4.3, `Paint/PaintVehicle.cpp::paintBody`,
  Lichtarten `headlight`, `vehicleWindow` in `Lights.h`). Wagen mit
  Fahrgästen oder Post (`CargoCategory::passengers/mail` der Hauptfracht)
  haben nachts erleuchtete Fenster; die Zugspitze (Position des
  `VehicleHead`, gemeldet beim Zeichnen des ersten Wagens) einen
  Scheinwerfer, Flugzeuge ein weißes Licht (seit 27.12.2026 eigene
  Positions- und Blinklichter, `addAircraftLamps`). Der Lichtkern nimmt feste
  Schattierungen (`Colour::white`/`yellow`, Stufe 9): die „nächste
  Palettenfarbe" zu Weiß war ein Blassgrün.

- **Lichter bei Nacht, Teil 1** (v4.2, `Graphics/Lights.cpp/.h`). Während
  das Hauptfenster die Welt zeichnet (`Lights::beginCapture/endCapture` in
  `Main.cpp`), meldet der Zeichencode Lichtquellen: Straßenlaternen
  (`PaintRoad.cpp`, am Kopf des Laternen-Sprites über `PaintStruct::vpPos`
  und das G1-Element), Bahnsteige und Haltestellen, Flugfelder, Häfen
  (`PaintStation.cpp`) und das Hauptquartier (`PaintBuilding.cpp`). Nach dem
  Abdunkeln zeichnet das Hauptfenster um jede einen warmen Lichtschein:
  drei Aufhell-Tabellen aus der Palette, nach innen stärker, Laternen mit
  hellem Kern. Ab Dunkelstufe 3, mit der Nacht stärker. Lichter liegen über
  allem (keine Verdeckung durch Häuser davor), bei dieser Größe unauffällig.
  **Achtung:** `Viewport::paint` zeichnet in mehreren Threads gleichzeitig;
  die erste Fassung stürzte in `vector::push_back` ab, die Liste hat jetzt
  einen Mutex. Geprüft mit `OPENLOCO_FORCE_NIGHT=8` und `--showcase`
  (Screenshot): Bahnsteige waren zuerst zu grell (weiße Scheiben), jetzt
  gedämpft (`maxLevel` je Art).

- **Tag und Nacht** (v4.1, `Graphics/DayNight.cpp/.h`, `Ui/Windows/Main.cpp`,
  Ansichts-Menü in `ToolbarTopCommon.cpp`). Erster Schritt des Lichtplans
  (4.2 Laternen/Bahnhöfe, 4.3 Fahrzeuge, 4.4 Signale/Übergänge, 4.5
  Hausfenster). Die Welt wird über `dayNightCycleDays` (Standard 30)
  Spieltage dunkel und bläulich: Tag, Dämmerung, Nacht, Morgengrauen, 8
  Stufen. Rein Darstellung: Nach dem Zeichnen der Welt im Hauptfenster wird
  jedes Pixel über eine Tabelle je Stufe auf die nächstliegende Palettenfarbe
  seiner abgedunkelten, blaueren Fassung umgesetzt (Palettenindizes 10–245,
  die Palette ändert sich im Spiel nicht). Fenster und Leisten bleiben hell,
  weil sie danach gezeichnet werden. Kein Spielzustand, kein Desync; die
  Tageszeit kommt aus `getCurrentDay`/`getDayProgression`, also im
  Netzwerkspiel auf beiden Seiten gleich. Schalter „Tag und Nacht" im
  Ansichts-Menü (Auge), Config `dayNight` (Standard aus). Zum Testen
  erzwingt die Umgebungsvariable `OPENLOCO_FORCE_NIGHT=0..8` eine Stufe.
  Bekannt: Bahnhofs- und Stadtnamen werden mit abgedunkelt (sie gehören zur
  Weltzeichnung), kräftiges Rot bleibt nachts auffällig.

- **Gebäude-Schaukasten für eigene Häuser** (24.11.2026, `Showcase.cpp/.h`,
  Option `--showcase` in `CommandLine.cpp`). Die Spieler bauen eigene
  Gebäudeobjekte (erstes: `HAUS1900`, „Wohnhaus um 1900", aus einer eigenen
  Python-Pipeline). Aufruf: `openloco.exe "<Spielstand.SV5>" --showcase
  HAUS1900` — das Objekt muss im Objektordner
  (`%AppData%\OpenLoco\objects`) liegen. Nach dem Laden nimmt das Spiel
  das Objekt wie die Objektauswahl ins Szenario auf, baut auf freiem Land
  nahe der Bildmitte ein Raster (eine Zeile je Variante, eine Spalte je
  Drehung, Zeile n in der n-ten erlaubten Farbe der Farbmaske), zoomt heran
  und macht einen Screenshot; das Spiel bleibt offen. Nur Einzelspieler,
  gespeichert wird nichts. Log `SHOWCASE:`. Erster Lauf mit `HAUS1900`:
  Prüfsumme stimmt, alle 32 Stücke (8 Varianten × 4 Drehungen) gebaut.
  Aufgefallen: die Farbmaske `0x0E800003` erlaubt auch Schwarz und Grau, die
  Städte würfeln also auch schwarze und graue Dächer.
- **Lesbarkeit** (24.11.2026, nach Fotos der Spieler): Die Bilanz zeichnete
  Beschriftungen und Zahlen als Text ohne Farbcode mit `Colour::black`, das
  kam auf dem blauen Fenster als blasses, geprägtes Grau an. Jetzt
  Beschriftungen über `wcolour2_stringid`, Zahlen mit `{COLOUR BLACK}`
  (Texte 2532–2534). Ausgegraute Einträge in durchscheinenden Menüs (das
  Netzwerk-Menü) waren als „eingelassener" Text kaum zu sehen; dort jetzt
  einfaches Grau (`Dropdown.cpp`). Ausgegraute Pixel-Symbole behalten ihre
  Helligkeit in Grau mit dunkler Kontur statt zwei flacher Grautöne.

- **Symbole im Netzwerk-Menü** (24.11.2026, Wunsch der Spieler für 4.1,
  `Ui/PixelIcons.cpp/.h`, `TimePanel.cpp`). Nur „Nachricht senden" und
  „Karte" hatten Sprites aus den Spieldaten, der Rest war nackter Text. Jetzt
  hat jeder Eintrag ein handgezeichnetes Symbol im Stil der
  Haltestellen-Symbole (26×23, Palette über `Colours::getShade`, schwarze
  Kontur): Chat-Verlauf (zwei Sprechblasen), Bilanz (Waage mit Münzen und
  Scheinen), Zum Mitspieler springen (Sucher mit Figur), Zum letzten Ping
  (die Stecknadel auf dem Grasfeld wie in der Welt), Desync-Bericht (Blatt mit
  Warnzeichen), Neu synchronisieren (zwei Pfeile im Kreis), UPnP (Router mit
  Antennen und Pfeil). Ausgegraute Einträge zeigen ihr Symbol in Grau
  (`Dropdown::isItemDisabled`). Die Zeichenroutine und die Palette aus
  `ToolbarTop.cpp` liegen jetzt gemeinsam in `PixelIcons`, um `H` (weiß),
  `Z` (Haut) und `r` (rot) erweitert. Entworfen als Zeichenraster mit einer
  vergrößerten Vorschau, im Spiel geprüft auf einem Foto der Spieler.
  Dabei behoben: ein angehakter Eintrag nimmt die Text-ID + 1; der
  UPnP-Eintrag nutzte seinen Text selbst als Format, angehakt stand dort
  „Router-Port geöffnet (UPnP)" statt eines Hakens. Jetzt Textpaar
  `menu_icon_stringid`/`…_selected` (2543/2544).

- **Aktivitäts-Ticker und Bilanz pro Spieler** (v4.0, `Network/Activity.cpp/.h`,
  `Ui/Windows/ActivityWindow.cpp`, `WindowType::activityTicker` = 65,
  `playerBalance` = 66). Beide Spieler steuern Firma 0, Finanzfenster und
  Nachrichten sagen also nie, wer was gekauft hat. Seit Netz 7 trägt jeder
  replizierte Befehl seinen Absender; Client und Server rufen nach jedem
  Befehl `Activity::onCommandExecuted` mit Kosten und Kredit davor/danach.
  Gezählt wird auf jeder Maschine selbst, nichts davon ist Spielzustand,
  nichts wird gesendet, nach einem Beitritt beginnt die Zählung neu.
  Fahrzeugkäufe eines Zuges (ein Befehl je Wagen) werden 1,5 s lang
  zusammengefasst. **Ticker:** unten links ein kleines Feld mit den letzten
  Aktionen des **Mitspielers** (Fahrzeuge gekauft/verkauft/kopiert, Kredit,
  Hauptquartier), 12 s sichtbar; Bauen und Abriss nur in der Bilanz, sonst
  wird der Ticker zum Rauschen. **Bilanz:** neuer Eintrag „Bilanz pro
  Spieler" im Netzwerk-Menü, Tabelle Ich/Mitspieler (Bauen, Zurück aus
  Abriss, Fahrzeuge gekauft/verkauft mit Anzahl, Summe, Aktionen) und die
  letzten 60 Zeilen beider Spieler.
- **Ping-Markierung in der Welt und Ping per Mittelklick** (v4.0,
  `Ui/Windows/Main.cpp::PingMarker`, `Network.cpp::getMapPingMarker`,
  `Input.cpp`, `MouseInput.cpp::middleMouseClick`). Der zuletzt gesendete
  oder empfangene Ping steht 15 s als Stecknadel mit Kachelrahmen in der
  Hauptansicht, die ersten 6 s blinkend; gelb mit „Mitspieler" für den des
  anderen, weiß mit „Ich" für den eigenen. Gezeichnet direkt über der
  Ansicht, kein Entity (das wäre Spielzustand). Ping jetzt auch mit der
  mittleren Maustaste (Wunsch der Spieler), Strg+Klick geht weiter. Im
  Selbsttest per Screenshot angesehen (`SELFTEST-SHOT`, 24.11.2026): Nadel und
  Kachelrahmen sitzen auf dem Gleisstück; dabei fiel auf, dass `drawRect`
  füllt statt umrandet (der Kopf war zuerst schwarz).
- **Hauptquartier mit Vorteilen** (v4.0, `World/Headquarters.cpp/.h`). Wunsch
  der Spieler: Vorteile nur in der Stadt des Hauptquartiers, mit Stufen, aber
  teuer und nicht leicht zu bekommen. Umsetzung, alles nur für
  Spielerfirmen, die KI bleibt beim Original:
  - **Stadt** = nächstgelegene Stadt zur Mitte des HQ (2×2).
  - **Stufe 1–5** = Aussehen des Gebäudes + 1. Verdient wird sie mit der
    Firmenleistung: ab 25 / 45 / 65 / 85 % (bisher 20/40/60/80), und sie
    steigt oder fällt **höchstens eine Stufe pro Monat**. Ein neues (auch
    umgezogenes) HQ beginnt bei Stufe 1.
  - **Preis (seit v4.6, Netz 10):** fester Grundpreis
    `getInflationAdjustedCost(3, 1, 0)` (Kostenindex 1, rund 3.000 im Jahr
    1900, 24.000 1936, 55.000 1950) plus die normalen Platzkosten. Vorher
    falsch gedacht: Im Original hat ein Gebäude **keinen** Kaufpreis, bezahlt
    wird nur Bäume/Häuser räumen und Gelände einebnen. v4.0 nahm das ×4
    (rund 1.000 €), v4.5 ×100 — damit war das HQ auf ebenem freiem Land
    kostenlos und am bewaldeten Hang sehr teuer. Aufgefallen durch die Frage
    des Nutzers, ob der Preis mit den Jahren steigt.
  - **Unterhalt (seit v4.6):** Stufe 3/4/5 kosten jeden Monat 2/4/6 % des
    aktuellen Grundpreises (`Headquarters::chargeMonthlyUpkeep` aus
    `Company::updateMonthlyHeadquarters`, Ausgabenart „Sonstiges“), Stufe 1–2
    nichts. Steht im Firmenfenster unter Details.
  - **Bauen in der Stadt −3 % je Stufe** (bis −15 %): nur positive
    Baukosten (`ExpenditureType::Construction`) eines Befehls der obersten
    Ebene, dessen Position in der Stadt liegt (nächste Stadt und Dichte > 0,
    wie das Spiel selbst „bebaut" misst). Eingehängt in `loc_4313C6` vor
    Finanzierungsprüfung und Abbuchung. Position und Ausgabenart werden im
    Spiel nie zurückgesetzt; darum zählt der Abzug nur, wenn der Befehl sie
    in diesem Lauf selbst gesetzt hat (Schreibzähler in `setPosition`/
    `setExpenditureType`) — sonst stammten sie von einer Vorschau, die nur
    ein Rechner hatte.
  - **Fracht an Stationen der Stadt +3 % je Stufe** (bis +15 %),
    `VehicleHead::updateUnloadCargoComponent`.
  - **Ansehen bei der Stadt +10 je Stufe und Monat**, ab Stufe 4 wächst die
    Stadt eine Stufe schneller (`Town::updateMonthly`).
  - Anzeige im Firmenfenster, Reiter Details (40 Pixel höher): Stufe und
    Stadt, die Vorteile, die nächste Schwelle; ohne HQ ein Hinweis.
  Alles wird aus geteiltem Zustand berechnet (HQ-Gebäude, Leistung,
  Städte), beide Rechner kommen ohne Nachricht auf dieselben Zahlen.
- **Lebensmittel-Marken** (v4.0, `World/FoodBrands.cpp/.h`). Wunsch: die
  Lebensmittelfabrik als „Lidl, Kaufland und Co.", alle mit derselben
  Funktion. Jede Fabrik des Objekts `FOODPROC` wird Filiale einer von sieben
  Ketten mit angelehnten Namen und Hausfarbe: Lidel (blau), Kaufmann (rot),
  Aldo (orange), Rewo (dunkelrot), Edeca (gelb), Netta (dunkelgelb), Pennie
  (gedecktes Rot). Name „Kaufmann Bergstadt" (bei zweien derselben Kette in
  einer Stadt „… 2"). Vergeben wird die Kette, die die wenigsten Fabriken
  hat. Der Name ist ein User-String wie beim Original für die zweite Fabrik
  einer Stadt: er trägt den fertigen Text, alle Fenster, die Karte und die
  Nachrichten zeigen ihn ohne Änderung. Neue Fabriken bekommen Marke und
  Farbe in `createIndustry` (die Zufallsfarbe wird trotzdem gezogen, damit
  die Zufallsfolge der Industrie gleich bleibt; Vorschauen bekommen keinen
  Namen), bestehende einmal beim Laden (`S5.cpp`, `FOOD-BRAND`). Eigene
  Gebäudegrafiken je Kette wären neue Objektdateien mit gezeichneten Sprites;
  das ist hier nicht gemacht.
- **UPnP-Portfreigabe für den Host** (v4.0, `Network/Upnp.cpp/.h`). Eintrag
  „Router-Port öffnen (UPnP)" im Netzwerk-Menü (nur Host, mit Haken), merkt
  sich `mpUpnp` in `openloco.yml`, Standard aus. Über die in Windows
  eingebaute UPnP-Schnittstelle (`IUPnPNAT`, keine neue Bibliothek) in
  einem eigenen Thread, weil die Router-Suche Sekunden dauert; Ergebnis als
  Meldung und `UPNP:`-Logzeile. Über Radmin VPN unnötig, für einen Host im
  offenen Internet (z. B. dedizierter Rechner) gedacht. Beim Schließen wird
  die Weiterleitung wieder entfernt.
- **OpenAL als eigene DLL** (v4.0, Offen 4c). OpenAL Soft steht unter der
  LGPL; statisch gelinkt hätte ein Empfänger die Bibliothek nicht tauschen
  können. Jetzt `OpenAL32.dll` neben der exe, gebaut mit eigenem
  vcpkg-Triplet `x64-windows-openal` (DLL, statische C-Laufzeit, also ohne
  Visual-C++-Redistributable; `cmake/vcpkg-triplets/`), installiert nach
  `build\windows\vcpkg_openal`. Alle anderen Bibliotheken bleiben statisch.
  Die Lizenztexte aller mitgelieferten Bibliotheken liegen in `LIZENZEN\`
  (Quelle `distribution\multiplayer\LIZENZEN`, Übersicht in deren
  `LIESMICH.txt`). `build-auffrischen.cmd` kopiert beides und bricht ab,
  wenn die DLL fehlt.

- **Netzwerk-Menü erweitert** (`TimePanel.cpp`, Kartenknopf unten rechts im
  Netzwerkspiel). Feste Reihenfolge, nicht passende Einträge sind
  ausgegraut: Nachricht senden, Karte, **Chat-Verlauf**, **Bilanz pro
  Spieler** (v4.0), **Zum Mitspieler springen**, **Zum letzten Ping
  springen**, **Desync-Bericht erstellen**, Neu synchronisieren (nur Client),
  **Router-Port öffnen (UPnP)** (v4.0, nur Host, mit Haken).
- **Karten-Ping per Strg+Klick** (seit v4.0 auch per Mittelklick, siehe oben;
  `MouseInput.cpp`, `Network.cpp`). Ohne
  aktives Werkzeug markiert ein Strg+Klick auf die Karte die Stelle für den
  Mitspieler; er bekommt eine Meldung und kann über das Menü hinspringen.
  Strg statt Alt, wie zuerst geplant: Alt kennt das Spiel nicht als
  Modifikator, und unter Windows öffnet es das Fenstermenü.
- **Chat-Fenster mit Verlauf** (`Ui/Windows/ChatWindow.cpp`, `WindowType::chat`
  = 64). Die letzten 100 Zeilen beider Spieler, rein lokal
  (`Network::getChatHistory`), Knopf „Nachricht schreiben…", Enter sendet.
- **Desync-Bericht** (`Network/DesyncReport.cpp`, seit v4.10 „Alle Logs
  exportieren", sechs Logs und alle Schnappschüsse der letzten 24 h).
  Packte bis v4.9 die drei neuesten
  Logs, die zwei neuesten Desync-Schnappschüsse und eine `info.txt` (Version,
  Rolle) in `%AppData%\OpenLoco\desync-reports\desync_report_<Zeit>_<host|client>.zip`
  und zeigt sie im Explorer. Die Zip wird von Hand mit unkomprimierten
  Einträgen und zlibs `crc32` geschrieben, eine Zip-Bibliothek gehört nicht
  zum Build. Log `DESYNC-REPORT`.

- **Chat kommt an** (`Network.cpp::receiveChatMessage`, `Error.cpp::openChatMessage`).
  Bisher landeten empfangene Chatzeilen nur im Log. Jetzt erscheint die Zeile
  des Mitspielers etwa 30 Sekunden lang oben in der Bildschirmmitte, in Blau
  und mit Hinweiston (eine Variante des Fehler-Popups). Eigene Zeilen und
  Maschinen-Verkehr (`SYS …`, `SELFTEST …`) werden nicht angezeigt. „Vom
  Mitspieler" heißt bei zwei Spielern: beim Host alles mit Absender ≠ 0, beim
  Client alles mit Absender 0 (der Server schickt jede Zeile an alle zurück).
  Bewusst kein Zeitungsartikel: Meldungen gehören zum Spielzustand, und der
  Chat kommt auf beiden Seiten zu verschiedenen Ticks an. Log `CHAT-SHOWN`.
- **Mod-Verwaltung** (`Ui/Windows/ModManager.cpp`, `WindowType::modManager` = 63,
  Knopf „Mods verwalten" unter dem Mehrspieler-Balken im Titelbildschirm).
  Listet jede `.DAT`-Datei im Objektordner (`PathId::customObjects`) mit
  Kennung, Name und Zustand: „OK", „lädt nicht" (steht nicht im Objektindex,
  den nur ladbare Objekte erreichen, z. B. bei „Object has too few images"),
  „doppelt" und „beim Beitritt gescheitert" (aus
  `ObjectManager::getInstallFailures`). Probleme stehen oben und rot, unten
  der Dateiname und der Grund. Löschen mit zwei Klicks („Wirklich
  löschen?"), danach baut `loadIndex` den Index neu. Nur im Titelbildschirm,
  damit keiner laufenden Welt ein Objekt unter den Füßen weggezogen wird.
  Log `MOD-MANAGER`, `MOD-DELETE`.
- **Schuldige Mod beim gescheiterten Beitritt benannt.** `tryInstallObject`
  notiert jetzt, warum es eine mitgeschickte Mod nicht installiert
  (`MOD-INSTALL-FAILED`: Prüfsumme, Validierung, kein Platz für Bilder, …),
  und scheitert danach das Laden der Welt, steht je fehlendem Objekt eine
  Zeile `MOD-JOIN-FAILED` mit Grund im Log. Das vorhandene Fenster mit der
  Objektliste nennt die Kennung; in der Mod-Verwaltung steht die Datei als
  „beim Beitritt gescheitert" mit Grund.
- **Eigene Symbole im Haltestellen-Menü** (`ToolbarTop.cpp`, `Dropdown.cpp`).
  Die vier Einträge zeigten bisher die Fahrzeugsymbole aus „Fahrzeuge kaufen"
  und wurden so gelesen. Jetzt hat jeder ein handgezeichnetes Symbol im Stil
  des Knopfs (26x23, Palette über `Colours::getShade`, zwei Pixel breite
  Linien, damit sie bei krummer Skalierung nicht verschwimmen): Bahnhof
  (Empfangsgebäude mit Uhr, Bahnsteig, Gleis), Straßenbahn (Oberleitung,
  Stromabnehmer, H-Schild), Bushaltestelle (das Knopfsymbol), LKW-Ladestelle
  (Laster mit Kisten). Dafür kann ein Dropdown jetzt eine Zeichenfunktion je
  Eintrag bekommen (`Dropdown::setItemPainter`); der Text rückt mit Text 2486
  (`{NEWLINE 31 8}`) ein.
- **Klarere Meldung beim Speichern ohne Schreibrecht** (`S5::lastSaveWasNotWritable`,
  `Game.cpp`, `ToolbarTop.cpp`). Wer z. B. direkt nach `C:\` speichert, liest
  jetzt unter „Spiel konnte nicht gespeichert werden" auch, dass der Ordner
  schreibgeschützt ist und der Ordner `save` gemeint ist.
- **Autosave beim Vorspulen gebremst** (`OpenLoco.cpp::autosaveCheck`). Ein
  Client, dessen Server weg war, spielte allein im Extra-Vorspulen weiter und
  speicherte alle 8 Sekunden, wobei `autosaveClean` jedes Mal einen echten
  Autosave löschte, bis keiner mehr übrig war. Läuft das Spiel schneller als
  normal, gilt jetzt dieselbe Uhrzeit-Regel wie im Netzwerkspiel
  (`mpAutosaveMinutes`, Standard 5 min). Log `AUTOSAVE-SKIP`.
- **Zoom:** Eine Stufe näher als 1:1 gibt es in OpenLoco nicht, das wäre ein
  Umbau der Zeichen-Engine (der Zoomwert steckt an rund 200 Stellen in 45
  Dateien). Mit dem Nutzer vereinbart: erledigt über die Skalierung
  (Optionen → Anzeige), die das ganze Bild vergrößert.

- **Letzte Server-Adresse wird gemerkt** (`TitleMenu.cpp`, `Config.cpp/.h`).
  Wer im Titelmenü über „Mehrspieler" beitritt, findet im Adressfeld die
  Adresse vom letzten Mal vorausgefüllt und muss sie nicht neu tippen. Sie
  steht in `openloco.yml` als `last_join_address` und wird beim Verbinden
  geschrieben (`NET-JOIN-ADDR` im Log). Keine Protokolländerung.

- **Zeitungsmeldung, wenn der Mitspieler geht** (`NetworkServer.cpp`,
  `postPlayerLeftNews`). Wunsch aus dem dritten Spiel: Der Host merkte nicht,
  dass der andere weg war. Neuer Meldungstyp `MessageType::multiplayerPlayerLeft`
  (Nummer 31, `Message.h`/`Message.cpp`/`MessageManager.cpp`) im Stil der
  Zeitungsartikel, mit dem Gesicht der Firma des Mitspielers
  (`getSecondaryPlayerId`). Zwei Texte: 2462 „Mitspieler weg!" bei `SYS BYE`,
  2463 „Verbindung abgerissen!" beim 15-s-Timeout. Die Meldung landet nur beim
  Host im Spielzustand. Das ist unbedenklich, weil der Client, um den es geht,
  in dem Moment schon entfernt ist, und wer neu beitritt, bekommt den ganzen
  Zustand. Bei mehr als einem Client wäre das ein Desync, aber das gibt es im
  Zweispielermodus nicht. Ein Spielstand mit dieser Meldung lässt sich nur mit
  Builds öffnen, die den Typ kennen (Original-Locomotion und ältere Builds
  kennen nur 31 Typen). Der Client zeigt beim Gehen des Hosts weiterhin die
  bisherige rote Meldung (Text 1935).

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
- **Ausgaben-Warnung** (`Network/ExpenseGuard.cpp`). Beide teilen eine Kasse;
  vor einem Befehl, der allein mindestens `mpExpenseWarningSingle` (30 000)
  kostet, oder der die eigenen Ausgaben dieses Spielmonats über
  `mpExpenseWarningMonthly` (50 000) hebt, fragt das Spiel nach. Die
  Monatsgrenze fragt nur einmal pro Monat. Abgelehnte Befehle werden gar nicht
  erst gesendet. Dafür läuft die lokale Kostenabfrage jetzt *vor* dem Senden
  (vorher danach). Beträge in Spielwährung ohne Umrechnung, also bei £ genau
  wie angezeigt. 0 schaltet die jeweilige Grenze ab.
- **Spielernamen.** Der Client meldet sich mit dem „bevorzugten Besitzernamen"
  aus den Optionen an, ist der leer, mit dem Windows-Benutzernamen. Erscheint im
  Host-Log bei `NET-NAME`, `NET-DIAG` und `CMD-EXEC … by=client#1('Name')`.
- **Tastenkürzel** im Gleis-/Straßenbau: `Entf` entfernt das Stück an der
  aktuellen Position, `Einfg` baut es. Bestehende Konfigurationen bekommen die
  Tasten einmalig, wenn diese Kürzel dort noch unbelegt waren
  (`mpShortcutDefaultsApplied`). `X` öffnet wie bisher das Abriss-Werkzeug.
- **Eigene Hintergrundmusik** (`Jukebox.cpp`, `Audio/Audio.cpp`, `Audio/Music.cpp`).
  WAV-Dateien aus `%AppData%\OpenLoco\music` (der Ordner wird beim ersten
  Start angelegt) kommen hinter die 30 Originaltitel, laufen in jeder Epoche
  und sind immer Teil der eigenen Abspielliste. Titel = Dateiname. Format:
  unkomprimiertes PCM, 8 oder 16 Bit, Mono oder Stereo, beliebige Abtastrate;
  der Lader durchläuft die RIFF-Blöcke und verträgt Zusatzblöcke (`LIST`/`INFO`)
  und längere `fmt`-Blöcke — der Original-Lader hätte solche Dateien abgelehnt.
  Höchstens 64 Songs; immer nur einer im Speicher. Titel liegen in Text-IDs ab
  8100 und werden bei jedem Zugriff neu eingehängt (Sprachwechsel lädt die
  Texttabelle neu). Die Auswahlliste im Jukebox-Fenster fasst nur 40 Einträge
  (feste Puffer in `Dropdown.cpp`) und wird darauf gekürzt; im Musik-Auswahl-
  fenster stehen alle. Nebenbei behoben: ein Klick knapp unter die letzte Zeile
  der Musikauswahl las hinter der Liste (`>` statt `>=`, Fehler im Original).
  Rein lokal, beeinflusst die Simulation nicht — jeder hört seine eigene Musik.
  Getestet mit einer erzeugten WAV mit `LIST`-Block: gefunden, abgespielt,
  fünfmal gewechselt.
- **Songs importieren** (`Audio/MusicImport.cpp`). Knöpfe im Jukebox-Fenster
  (`MusicJukebox.cpp`, Lautsprecher-Menü) und seit dem dritten Spiel auch in
  **Optionen → Audio** (`Options.cpp`), weil die Spieler dort zuerst gesucht
  haben, auch im Titelbildschirm. Beide rufen
  `MusicJukebox::importSongs()`. Wunsch aus dem zweiten Spiel: den Ordner von Hand zu
  befüllen und MP3 vorher umzuwandeln war zu umständlich. Windows-Dialog
  `GetOpenFileNameW` mit Mehrfachauswahl; jede Datei läuft durch Windows Media
  Foundation (`IMFSourceReader`, Ausgabe 16-Bit-PCM) und wird als WAV in
  `%AppData%\OpenLoco\music` geschrieben — auch WAVs, damit 24-Bit- oder
  Float-WAVs nicht am eigenen Lader scheitern. Mehr als zwei Kanäle wird
  abgelehnt (Lader kann nur Mono/Stereo). Danach `Jukebox::loadCustomMusic()`.
  Dialog und Umwandlung laufen seit Abschnitt 16 in einem eigenen Thread
  (`MusicImport::startImport`), das Spiel läuft währenddessen weiter; ein
  3-Minuten-MP3 braucht ≈ 1 s und wird 35 MB WAV.
  Getestet mit einem eigenen Testprogramm gegen genau diese Datei: zwei MP3
  (48 kHz Stereo) und eine Windows-WAV umgewandelt, Kopfdaten geprüft, eine
  fehlende Datei sauber als Fehler gemeldet. Den Dialog selbst hat noch kein
  Mensch angeklickt. Nur Windows; anderswo bleibt der Ordner.
- **Bahnhofs-/Haltestellen-Knopf** in der oberen Leiste (`ToolbarTop.cpp`,
  `road_station_menu`). Das Symbol ist seit v3.5 von Hand gezeichnet
  (`kStationButtonIcon`, 26×23 Pixel als Textraster, Farben über
  `Colours::getShade`): ein gelbes Haltestellenschild mit grünem „H" an einem
  Mast und ein grüner Bus, nach einem Referenzbild des Spielers. Die vorher
  halb so groß gezeichnete Spiel-Haltestelle hat niemand als „Haltestelle
  bauen" erkannt. Die Striche des H sind zwei Pixel breit, weil einzelne Pixel
  bei nicht ganzzahliger Bildschirmskalierung verwischen (im Screenshot
  geprüft). Seit v3.7 öffnet er ein **normales Leisten-Menü** wie die
  anderen Knöpfe, mit vier Einträgen: Bahnhof, Tram-Haltestelle,
  Bushaltestelle, LKW-Ladestelle, mit denselben Symbolen und derselben
  Zeilenhöhe wie das Fahrzeug-Kaufmenü. Rückmeldung zu v3.5/v3.6: Die anderen
  Knöpfe klappen ihr Menü auf, sobald man mit offenem Menü über die Leiste
  fährt, der Haltestellen-Knopf öffnete dagegen ein eigenes Fenster und erst
  nach einem Klick. Die Logik steckt weiter in `Ui/Windows/StationPicker.cpp`,
  jetzt ohne Fenster (`StationPicker::isAvailable`/`build`).
  `WindowType::stationPicker` (62) ist unbenutzt und bleibt reserviert, damit
  sich keine Nummern verschieben. Die
  erste Fassung war ein Menü der Gleis- und Straßenarten; Rückmeldung aus dem
  dritten Spiel: „ich klicke auf Haltestelle und bekomme Straßen". Zuordnung:
  Tram = Straßenobjekt ohne `RoadObjectFlags::isRoad`, Bus =
  Straßenhaltestelle mit `RoadStationFlags::passenger`, LKW = mit `freight`.
  Bevorzugt wird die zuletzt gebaute Gleis- bzw. Straßenart
  (`lastRailroadOption`/`lastRoadOption`) und die zuletzt gewählte Haltestelle.
  Ein Klick trägt sie wie der Bahnhofs-Reiter in
  `Scenario::getConstruction().roadStations/trainStations` ein, öffnet das
  Baufenster (`openWithFlags`) und wechselt auf den Bahnhofs-Reiter. Nicht
  verfügbare Arten sind ausgegraut. Texte 2444, 2450–2453 (2454 „noch nicht
  da" ist seit dem Menü unbenutzt).
- **Städtelisten** (`World/TownNameLists.cpp/.h`, Reiter *Städte* im
  Landschaftsgenerator `LandscapeGeneration.cpp`). Statt der Silbenerzeugung
  des Städtenamen-Objekts bekommen die Städte einer neu erzeugten Karte echte
  Namen: eingebaut „Deutschland – Nordrhein-Westfalen" (rund 200 Orte) und
  „Deutschland – Großstädte", dazu eigene Listen über „Städteliste
  importieren…". Die Datei wird nach `%AppData%\OpenLoco\townlists` kopiert
  und ausgewählt. Formate (UTF-8): JSON-Liste `["Köln", "Bonn"]`, JSON-Objekt
  `{"name": "…", "towns": [...]}` (auch `staedte`, `städte`, `cities`), YAML
  oder Text mit einem Namen pro Zeile (`#` = Kommentar). Namen ab 32 Zeichen,
  leere und doppelte werden übersprungen. Auswahl in `openloco.yml`
  `town_name_list`. Eingehakt in `TownManager::generateTownName`: freie Namen
  aus der Liste, Auswahl über den Zufallsgenerator der Stadt; sind alle
  vergeben, geht es mit erzeugten Namen weiter. **Nur ohne Netzwerkspiel**:
  Die Namen landen als normale Benutzertexte im Spielstand, der Mitspieler
  bekommt sie mit der Welt und braucht die Datei nicht. Würde während eines
  Netzwerkspiels eine Stadt aus einer lokalen Datei benannt, wären beide Welten
  verschieden. Texte 2455–2461.
- **Städtenamen und Mods in der Szenario-Auswahl** (`ScenarioSelect.cpp`,
  Fenster 36 px höher). Wunsch: Auch in Karriere und Szenarien sollen die
  Städte z.B. NRW-Namen tragen und eigene Züge vorkommen können. Unter der
  Liste:
  - „Städtenamen": „Wie im Szenario" oder eine der Städtelisten
    (`openloco.yml` `scenario_town_name_list`, getrennt von der Auswahl im
    Landschaftsgenerator). Beim Start bekommen die Städte der Reihe nach freie
    Namen aus der Liste (`TownManager::renameTownsFromList`, Auswahl wieder
    über den Zufallsgenerator der Stadt). Alte Benutzertexte werden
    freigegeben. Ist die Liste aufgebraucht, behalten die übrigen ihren Namen.
    Stationen und Industrien heißen nach ihrer Stadt und ziehen mit.
  - Haken „Eigene Züge (Mods) verwenden" (`scenario_use_mods`): Alle
    installierten Fahrzeug-Objekte, die nicht zum Original gehören
    (`ObjectHeader::isVanilla`), kommen beim Start ins Szenario
    (`ModSupport::addInstalledVehicleMods`, `Objects/ModSupport.cpp`). Es sind
    dieselben Schritte wie beim Schließen der Objektauswahl im Spiel:
    Auswahlliste aus den geladenen Objekten, Mods samt Abhängigkeiten dazu,
    laden. Ohne Haken bleibt das Szenario original. Die Fahrzeuge erscheinen
    in ihrem Baujahr, weil `start()` danach wie immer die verfügbaren
    Fahrzeuge für das Startjahr bestimmt. Was nicht mehr passt
    (Objektgrenzen), wird mit `MOD-LOAD` übersprungen.
  - „Züge importieren…": Windows-Dialog für `.DAT`-Dateien, Kopie nach
    `%AppData%\OpenLoco\objects` (`PathId::customObjects`), danach
    `ObjectManager::loadIndex()`. Daneben steht die Zahl installierter
    Mod-Fahrzeuge.

  Beides läuft in `Scenario::loadAndStart` nach dem Laden und vor `start()`
  (`applyScenarioSelectOptions`), **nie im Netzwerkspiel**: Dort lädt
  Befehl 67 das Szenario auf beiden Rechnern, eine lokale Einstellung würde die
  Welten trennen. In der Auswahl sind die Felder dann ausgegraut. Ablauf im
  Mehrspieler: Der Host startet das Szenario allein, öffnet den Server, der
  Freund tritt bei. Texte 2464–2473.
- **Mods reisen mit der Welt** (`S5.cpp`, `NetworkServer.cpp`). Beim Beitritt
  und Resync exportiert der Host jetzt mit `SaveFlags::packCustomObjects`; der
  Client installiert die mitgeschickten Objekte beim Import (vorhandener Weg
  über `tryInstallObject`). Der Freund braucht die Mod-Dateien also nicht.
  Dafür ist die Bedingung „nicht im Netzwerk" aus `shouldPackObjects` (aus dem
  Original-OpenLoco) entfernt, deshalb packen auch lokale Spielstände während
  eines Netzwerkspiels ihre Mods ein. Protokoll unverändert: Die gepackten
  Objekte sind Teil des S5-Stroms, den beide Seiten schon lesen; dafür allein
  wäre Netzwerkversion 4 geblieben (Netz 5 kam mit der Schiffs-Wegsuche,
  Abschnitt 17). Noch nicht mit echtem Mitspieler und echtem Mod getestet.
- **Fahrplan übernehmen und Fahrzeug ersetzen** (Wunsch aus dem dritten
  Internet-Spiel: ein alter Bus, 20 Jahre später ein neues Modell, und die
  Route musste von Hand neu gesetzt werden). Zwei neue Spielbefehle, darum
  gehören sie zu Netzwerkversion 5:
  - `vehicleOrdersCopy` (85, `GameCommands/Vehicles/VehicleOrdersCopy.cpp`):
    ersetzt den ganzen Fahrplan eines Fahrzeugs durch eine Kopie des
    Fahrplans eines anderen. Nur gleiche Fahrzeugart und gleicher Besitzer.
    Die Aufträge werden zuerst kopiert, weil das Löschen der eigenen die
    globale Auftragstabelle verschiebt. Eingefügt wird über den normalen
    `vehicleOrderInsert`, damit alle Regeln pro Auftrag gelten wie von Hand.
    Vorab wird geprüft, ob die Kopie in die globale Tabelle passt.
    Oberfläche: Knopf „Fahrplan übernehmen…" unter der Auftragsliste
    (`Vehicle.cpp`, Route-Reiter, Fenster dafür 14 px höher), Auswahlliste
    mit allen eigenen Fahrzeugen derselben Art, die einen Fahrplan haben,
    höchstens 40 (Grenze der Dropdowns), nach Nummer sortiert.
  - `vehicleReplace` (86, `VehicleReplace.cpp`): kauft das gewählte Modell,
    übernimmt Fahrplan, Farbe und Eil-/Normalbetrieb, verkauft das alte und
    stellt bei Straßenfahrzeugen das neue genau an die Stelle des alten
    (`getTrackLoc`/`trackAndDirection`/`subPosition` merken, verkaufen,
    `placeDownVehicle`, wie `VehicleSell` beim Einzelwagen). Das neue fährt
    danach immer los, sofern es einen Fahrplan hat: Verkaufen verlangt ein
    stehendes Fahrzeug (`canBeModified`, „Das Fahrzeug muss zuerst gestoppt
    werden!"), also halten Spieler es vorher an, und dieser Halt soll nicht
    am Ersatz hängen bleiben. Fährt das alte noch, scheitert schon die
    Abfrage mit dieser Meldung, und nichts passiert (im Selbsttest gesehen:
    `FAILED(err=1157)`, Geld und Elemente unverändert). Schiffe und Flugzeuge bleiben danach unplatziert, sie
    werden wie nach jedem Kauf an Hafen oder Flughafen gesetzt. Für Züge
    gesperrt: Ein Zug besteht aus vielen Wagen, und beim Tausch einzelner
    Wagen bleibt sein Fahrplan ohnehin. Die Abfrage (ohne `apply`) liefert
    Kaufpreis minus Verkaufserlös, so fragt die Ausgabenwarnung nach dem
    Nettobetrag. Oberfläche: im Details-Reiter im Menü des „Neues
    Fahrzeug"-Knopfs der dritte Eintrag „Ersetzen durch neues Modell…". Er
    öffnet das Kauffenster im Ersetzen-Modus (`BuildVehicle::openForReplace`,
    Titel „Ersetzen durch…"). Ein Klick auf ein Modell ersetzt, statt eines
    zu kaufen. Der Modus endet beim Wechsel der Fahrzeugart, beim Schließen
    und wenn das alte Fahrzeug verschwunden ist.
  - Beide Befehle stehen in der Liste der Befehle, nach denen die
    Auftragsbeschriftungen verworfen werden (`ordersReshuffled` in
    `NetworkServer.cpp`/`NetworkClient.cpp`, siehe Abschnitt 12).
  Texte 2475–2483.
- **Objektauswahl im Netzwerkspiel gesperrt** (Cheat-Menü in
  `ToolbarTop.cpp`). Objekte zu laden oder zu entfernen passiert nur lokal
  und hätte sofort einen Desync ergeben.
- **Fahrzeugliste** (`VehicleList.cpp::onUpdate`) wird jedes Bild neu befüllt
  statt nur umsortiert — sonst erschienen gekaufte Fahrzeuge erst nach
  Reiterwechsel. Fehler im Original-OpenLoco, gehört zu Punkt 8.
- **Autosave im Mehrspieler** alle `mpAutosaveMinutes` (5) Minuten Echtzeit
  statt jeden Spielmonat — beim Vorspulen war das alle paar Sekunden.
- **Leisere Logs.** `NET-DIAG` alle 10 s statt jede Sekunde (bei Auffälligkeiten
  weiter sekündlich), `MEM-DEBUG` einmal pro Minute.
- **Menütext** „Multiplayer Mode" statt „Single Player Mode" unter dem
  Mehrspieler-Knopf. Eigener String 2439 statt Überschreiben des
  Originaltexts; en-GB und de-DE gepflegt, übrige Sprachen fallen auf en-GB
  zurück.

---

## Selbsttest — Host und Client ohne Mitspieler testen

`Network/SelfTest.cpp` spielt die Situationen nach, die bisher Desyncs
verursacht haben, ohne dass jemand am Rechner sitzt. Gestartet wird er mit
`scripts\selbsttest.ps1` (PowerShell):

```
.\selbsttest.ps1 -Spielstand "C:\Pfad\Karte.SV5"
.\selbsttest.ps1 -Spielstand "F:\Locomotion\Scenarios\Szenario.SC5" -Dauerlauf 20000
```

Das Skript startet Host und Client mit `--selftest <Ticks>`, wartet, bis sich
beide selbst beendet haben, vergleicht danach die beiden Spielstände mit dem
eingebauten `openloco compare` und gibt eine Zusammenfassung aus. Rund
17 000 Ticks sind ein Spieljahr.

**Schlechte Leitung und verschiedene Einstellungen** (seit v5.0): `-Stoerung 8,90,60,3` schickt den
Client über `scripts\netzstoerung.py` (8 % verloren, 90 bis 150 ms Verzug, 3 % doppelt, Pakete
überholen sich). `-HostUmgebung` und `-ClientUmgebung` stellen beide Seiten verschieden ein, z. B.
`'OPENLOCO_HD=1'` nur beim Host. Auf `127.0.0.1` allein geht nie ein Paket verloren: Abschnitt 37
blieb deshalb bis v5.0 unentdeckt. Vor jedem Release einmal mit Störung laufen lassen.
Unsichtbar und stumm mit `SDL_VIDEO_DRIVER=dummy`, `SDL_VIDEODRIVER=dummy`, `ALSOFT_DRIVERS=null`.

**Ablauf.** Der Host steuert, der Client folgt. Abgesprochen wird über ganz
normale Chatnachrichten (`SELFTEST <absender> <befehl>`), das
Netzwerkprotokoll bleibt also unverändert. Zwischen zwei Schritten liegen
600 Ticks. Das ist deutlich mehr als die 240 Ticks, die der Host dem Client
höchstens vorauslaufen darf, und garantiert, dass der Client einen replizierten
Befehl ausgeführt hat, bevor das Ergebnis geprüft wird.

1. Client meldet `READY`. Beide suchen bis zu drei gerade, signalfreie
   Gleisstücke der eigenen Firma („Kandidaten"). Ohne eigene Gleise, z.B. in
   einem frischen Szenario, entfallen alle Signalschritte. Seit 24.11.2026
   werden Kacheln mit einem zweiten Gleis (Weiche, Kreuzung) übersprungen
   (`junction=` in der Suchzeile): auf der Schiffe-Karte lagen zwei von drei
   Kandidaten auf solchen Kacheln, und alle Signalfälle dort scheiterten mit
   „Signals cannot be built on a junction" (Fehler 625) — auf beiden Seiten
   gleich, also ein Mangel des Tests, nicht des Spiels.
1a. **Lebensmittel-Marken** (seit v4.0): beide zählen die
   Lebensmittelfabriken und die mit Marke (`foodbrand-all-branded`) und
   schreiben die Namen ins Log. Ohne Fabrik auf der Karte entfällt der Fall
   (Oil Oasis hat keine).
1a'. **Bau-Bild** (`buildshot-*`, seit 06.12.2026, nur ein Bild, nichts wird
   geprüft): noch bei normaler Geschwindigkeit sucht der Host neben Kandidat 0
   eine ebene, freie Linie für zehn gerade Gleisstücke (Probe ohne `apply`,
   also nur lokal), öffnet das Gleisbau-Fenster und baut die Stücke im
   Abstand von 16 Ticks als echte, replizierte Befehle. Der Client bekommt
   `BUILDSHOT x y z` und richtet seine Kamera auf dieselbe Stelle. So zeigt
   eine Aufnahme beider Fenster, wie das Gleis bei beiden gleichzeitig wächst
   (Bild für die Startseite). Danach reißt der Host alles wieder ab, damit die
   folgenden Schritte dieselbe Welt sehen wie vorher. Kostet etwa 10 Sekunden
   (380 Ticks bei normaler Geschwindigkeit). Mit den ersten, längeren Pausen
   (1080 Ticks) riss der Lauf auf Aerophobia die 600-Sekunden-Grenze des
   Wächters, der vorher schon etwa 560 s brauchte; die Grenze liegt seitdem
   bei 660 s.
1b. **Bahnhofs-Vorschau** (seit v4.0, nur Host, am letzten Kandidaten):
   `stationghost-clearz` setzt und entfernt für jeden passenden Bahnhofstyp
   eine Vorschau wie das Werkzeug und vergleicht die `clearZ` des Gleises
   vorher und nachher (Abschnitt 27). `stationghost-swept` lässt eine
   Vorschau des höchsten Bahnhofstyps liegen, schickt einen replizierten
   Befehl und prüft, dass der Aufräumer Station, Flag und `clearZ` des
   Gleises zurückgegeben hat.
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
7. **Wagen verkaufen bei offenem Fenster:** der Host öffnet Wagenliste und
   Fahrzeugliste eines Zuges mit mindestens zwei Wagen, der Client verkauft den
   letzten Wagen einzeln. Geprüft: der Zug ist auf beiden Seiten einen Wagen
   kürzer, und beim Host hat kein Fenster geworfen
   (`sellcar-host-windows-survived`). Nachgestellt aus dem Absturz im ersten
   Internet-Spiel. Seit 24.11.2026 hält der Host den Zug vorher an
   (`sellcar-stop`, wie beim Ersetzen): die Auswahl nur stehender Züge
   (`canBeModified`) reichte nicht, weil der Verkauf des Clients ein paar
   Ticks später ankommt und der Zug dann schon wieder fuhr („Vehicle must
   be stopped first!" auf beiden Seiten, Befehle und Welten trotzdem
   gleich). Seit v4.0 prüfen
   beide außerdem die Aktivitätsliste: beim Host steht der Verkauf als Zeile
   des Mitspielers (`activity-partner-sale`), beim Client als eigene
   (`activity-own-sale`). Danach pingt der Host
   eine Gleisstelle, beide springen hin und machen einen Screenshot
   (`SELFTEST-SHOT`, seit v4.0): Ping-Markierung und Ticker zum Ansehen.
   Danach ein Bild der Bilanz (`balance-shot`). Ein Bild des Netzwerk-Menüs
   geht so nicht: ein aus Code geöffnetes Dropdown schließt die
   Eingabelogik sofort wieder, weil keine Maus über dem Knopf steht.
8. **Fahrplan übernehmen und Ersetzen:** Der Host sucht zwei eigene Fahrzeuge
   derselben Art mit verschiedenen Fahrplänen, der Client kopiert den einen
   auf den anderen (`orderscopy-equal`). Dann sucht der Host ein platziertes
   Straßenfahrzeug mit Fahrplan, der Client ersetzt es durch sein eigenes
   Modell. Vorher hält der Host es an und wartet, denn verkaufen lässt sich
   nur ein stehendes Fahrzeug. Geprüft auf beiden Seiten: das alte ist weg
   (`replace-old-sold`), ein anderes Fahrzeug mit genau diesem Fahrplan
   existiert (`replace-new-has-orders`), ist platziert (`replace-new-placed`;
   das geht nur über `placeDownVehicle` an der Stelle des alten, das Feld
   selbst lässt sich nicht prüfen, weil es bis zur Prüfung weitergefahren
   ist) und fährt (`replace-new-running`). Fehlen passende Fahrzeuge (die Einsteigerkarte
   hat keine Busse), entfallen die Fälle mit einer Logzeile.
8a. **Mehrere Haltestellen abreißen** (seit 28.12.2026, nur Host): `stops-remove` nimmt bis zu drei
   eigene reine Straßenhaltestellen und reißt sie über `Town::removeStops` ab, `stops-check` prüft,
   dass sie weg sind (`stops-removed`). Der Endvergleich liegt hinter dem absichtlichen Desync samt neuer
   Welt und kann das nicht belegen: Beim Client zählen die Zeilen `CMD-EXEC` (gleiches Ergebnis,
   gleiche Elementzahl `els`) und dass bis zum absichtlichen Desync kein `NET-DESYNC` kam.
9. **Absichtlicher Desync:** der Client zieht einmal heimlich eine Zufallszahl.
   Geprüft: Schnappschuss auf beiden Seiten, Auto-Resync beim Client, danach
   nicht mehr desynchron — und der Endstand muss trotzdem gleich sein.
   `NET-DESYNC`/`AUTO-RESYNC` sind ab dieser Stelle erwartet, davor ein Fehler.
10. Endstand `final` wird gespeichert, beide beenden sich.

**Testkarten** in `%AppData%\OpenLoco\save\selftest-input\`:
`anfaenger_2026-11-18.SV5` (klein, schnell), `schiffe_2026-11-20.SV5`
(viele Meldungen, Schiffe), `ki_2026-11-20.SV5` (KI-Firmen, für den
Dauerlauf) und seit v4.0 `oiloasis_2026-11-23.SV5`: der letzte Autosave des
fünften Internet-Spiels, viele Züge, Flugzeuge, KI — auf Vorschlag der
Spieler die realistischste Karte. **Während des Tests nicht in die beiden
Fenster klicken:** jede Eingabe dort ist ein echter Befehl und verfälscht den
Vergleich (so geschehen am 23.11.2026, Abschnitt 26).

**Seit 26.11.2026 Standard:** ein Lauf auf `oiloasis_2026-11-23.SV5`, auch in
`release.ps1` (`-Spielstand`). Die Einsteigerkarte brachte nichts, was Oil
Oasis nicht auch abdeckt, und jeder Lauf kostet Zeit. Dauerlauf nur, wenn sich
KI oder Langzeit-Simulation geändert hat.

**Seit 05.12.2026 Standard: `aerophobia_2026-11-28.SV5`** (Vorgabe von `selbsttest.ps1`
und `release.ps1`, kein `-Spielstand` mehr nötig). Wunsch der Spieler: Aerophobia hat
Schiffe, Flugzeuge, alle Zugarten und über sechs KI-Firmen und deckt damit mehr ab als Oil
Oasis, das nicht mehr verwendet wird. Erster Lauf am 05.12.2026: bestanden, Befehlsströme
23/23 ohne Unterschied, Dauer rund 11 Minuten (feste Pausen von 600 Ticks zwischen den
Schritten).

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
| `towns[i]`/`stations[i]`, Offset 8–39 | `LabelFrame`, der Rahmen des Namensschilds je Zoomstufe. `Town::updateLabel` und `Station.cpp` rechnen ihn mit `WindowManager::getCurrentRotation()`, also mit der lokalen Kameradrehung. Aufgefallen im Desync-Vergleich des vierten Internet-Spiels (Drehung 1 gegen 3) und im Selbsttest vom 20.11.2026 mit `schiffe_2026-11-20.SV5`; `selbsttest.ps1` übergeht genau diesen Bereich (`$labelFrameOffsets`). |
| `activeMessageIndex` | die gerade im Nachrichtenfenster gezeigte Meldung. Geschrieben nur von `MessageManager::sub_428E47` (aus der Bildschleife `sub_431695`, neben `dispatchUpdateAll`, nicht aus dem Simulationstick) und von den Nachrichtenfenstern (`News/Common.cpp`, `MessageWindow.cpp`, `Ticker.cpp`). Hängt also davon ab, welches Fenster lokal offen ist. Aufgefallen am 20.11.2026 im Selbsttest mit dem Spielstand `schiffe_2026-11-20.SV5`, der als erster viele Meldungen hat; die Meldungsliste selbst war auf beiden Seiten gleich. Dieselbe Bildschleife zählt auch `timeActive` der angezeigten Meldung hoch. Taucht das künftig im Vergleich auf, hat es dieselbe Ursache. |
| `animations[i]` mit `i` ≥ Anzahl lebender Animationen | Reste hinter `numMapAnimations`, die das Spiel mit Kopien des letzten Eintrags füllt. Nach dem Laden einer Welt baut `IndustryManager::createAllMapAnimations()` sie um — nach einem Resync also nur beim Client. Die Anzahl steht in `SELFTEST-SAVE … animations=`, gefiltert wird nur, wenn sie auf beiden Seiten gleich ist. |
| `messages[i]`, Offset 200–201 | `Message::timeActive`, der Anzeigezähler einer Meldung. `sub_428E47` zählt ihn in der Bildschleife für die gerade gezeigte Meldung hoch, die Nachrichtenfenster setzen ihn beim Öffnen und Schließen. Aufgefallen am 20.11.2026 im Zwischenstand des Selbsttests mit `schiffe_2026-11-20.SV5` (1 Byte in `messages [4]`), der Rest der Meldung war gleich. |
| `waves` und Oberflächen-Byte 1, **nur Bit `0x40`** | Wasserwellen: `createWave()` läuft zwar im Simulationstick, würfelt aber mit `gPrng2` und markiert die Oberfläche mit `flag6`, das nur `createWave` und `PaintSurface` lesen. Rein optisch. |
| `ENTITY [i] EFFECT WINDOW_CURRENCY` / `RED_GREEN_CURRENCY` | Schwebende Geldbeträge (`MoneyEffect`). Eigener Entity-Bereich (`nullMoney`, `createEntityMoney`), verschiebt also keine Fahrzeug- oder sonstigen Nummern. Ohne Ortsangabe entsteht ein Betrag in der Mitte der **eigenen Kamera** (`CompanyManager::spendMoneyEffect`, z. B. bei Befehlen ohne Position), danach wackelt er je nach **eigener Kameradrehung** (`MoneyEffect::update`, `getCurrentRotation`). Schwebt beim Speichern gerade einer, stehen Position (Offset 10–15) und Belegung (Offset 2–3) auf beiden Rechnern verschieden. Aufgefallen am 04.12.2026 im ersten `release.ps1 -Probelauf` aus dem Monorepo: 7 Bytes in drei Geldbeträgen im Zwischenstand, Befehlsströme gleich, keine `NET-WORLDSUM`, Endstand gleich; die drei Selbsttests davor mit demselben Code hatten zufällig keinen schwebenden Betrag im Speichermoment. |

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
| `CMD-EXEC` | jeder replizierte Befehl mit Index, Befehls-ID, Tick, Firma, Ergebnis, Geld vorher/nachher und Elementanzahl; am Ende `name=` (Klartext, z.B. `vehicleSell`) und beim Host `by=host` / `by=client#N` — wer den Befehl ausgelöst hat. Beide Spieler teilen eine Firma, `company=` kann das nicht unterscheiden |
| `NET-DESYNC server` | der Host hat in einem Pong des Clients einen anderen Zufallszustand gefunden als in seiner eigenen Historie für denselben Tick. Kommt ~1 s nach Beginn eines Desyncs. Danach `back in sync`, sobald es wieder passt |
| `DESYNC-SNAPSHOT` | nach einem Desync speichern Host und Client am **selben** Tick ihre Welt nach `%AppData%\OpenLoco\save\desync\desync_<tick>_<host/client>.SV5` (die letzten 6 bleiben). Vergleich: `openloco compare -a <host> <client>` |
| `AUTO-RESYNC` | der Client holt sich nach dem Schnappschuss selbst eine frische Welt; höchstens 3-mal in 10 Minuten, danach bleibt die rote Anzeige stehen (`suppressed`) |
| `WINDOW-CRASH` | ein Fenster warf beim Aktualisieren oder Zeichnen eine Ausnahme und wurde geschlossen, statt das Spiel zu beenden. Der Stack steht im `THROW-STACK` davor |
| `EXPENSE-WARNING` | große Ausgabe (Grenzen in `openloco.yml`); bis v4.9 Rückfrage mit Antwort, seit v4.10 nur Hinweis (`notice shown`) |
| `ORDER-OFFSET` | seit v4.10: Löschen/Hoch/Runter mit einem Offset, der keinen Auftrag mehr beginnt – abgelehnt, oder beim Löschen der Auftrag an anderer Stelle gefunden (`order moved from offset … to …`, Abschnitt 31) |
| `LAMPTRACK:` | Werkzeug `--lamptrack`: Zahl der Modelle, gebaute Rundkurse, nicht gebaute mit Grund, Speicherort |
| `LIGHTSHOT:` | Werkzeug `--lightshot`: verfolgter Zug, fertig mit Zahl der Bilder. Mit `OPENLOCO_LIGHTSHOT_MODEL` zusätzlich `LIGHTSHOT: candidate <id> <Modell> at x y z` für jedes Fahrzeug des Modells, damit man eines im Freien mit `OPENLOCO_LIGHTSHOT_TRAIN` festnageln kann; mit `OPENLOCO_LIGHTSHOT_COLOUR` `LIGHTSHOT: train <id> repainted in colour <n>` |
| `LAMPS:` | Werkzeuge `--lampcalibrate` / `--lampcheck`: Zahl der Modelle und Prüfbögen, Ablageordner; beim Spielen: `vehicle-lights.yml` geladen (Zahl der Einträge) oder Lesefehler |
| `NET-NAME` | Name, mit dem ein Client beitritt (Client: `joining as`, Host: `client #N joined as`) |
| `SAVE-FAILED` | Spielstand konnte nicht geschrieben werden (z.B. keine Schreibrechte im Ordner); das Spiel zeigt „Speichern fehlgeschlagen" statt abzustürzen |
| `CMD-MISMATCH` | derselbe Befehl lieferte auf Host und Client verschiedene Ergebnisse — **die früheste und genaueste Desync-Meldung** |
| `NET-DESYNC` | Zufallsgeneratoren weichen ab; fällt erst auf, wenn die Abweichung einen Würfelwurf erreicht. Seit v3.3 gegen eine Historie geprüft (siehe Abschnitt 9), dadurch innerhalb von etwa einer Sekunde |
| `GHOST-SWEEP` | verwaiste Vorschau gefunden und entfernt (Gleis, Straße, Signal, seit v4.0 auch Haltestelle, Gebäude, Baum, Mauer; bei Signalen mit `sides=` und ggf. `(beside a real signal)`) |
| `MP-VERSION` | dritte Zeile jedes Logs: Mehrspieler-Version und Netzwerkversion dieses Builds |
| `GHOST-STRAY` | verwaiste Vorschau gefunden, aber nicht sicher entfernbar (seit v4.0 nur noch Industrie, Typ 8) — Verdachtsfall für den nächsten Mismatch |
| `MUSIC-IMPORT` | eine Datei über „Songs importieren" umgewandelt (`'Quelle' -> 'Ziel'`) oder mit Grund abgelehnt |
| `CMD-DROP` | v4.12: ein Befehl kam an, der schon gelaufen ist oder schon in der Warteschlange steht – verspätete Wiederholung, wird verworfen. Einzelne sind harmlos, viele heißen Paketchaos |
| `LIGHTS-CAP` | v4.13: in einem Bild gab es mehr Lichter als die Grenze (16384); die übrigen fehlten. Einmal pro Minute |
| `DRAW-TIME` | Nur mit `OPENLOCO_DRAW_TIME=1`: mittlere und längste Zeit je Bild der Hauptansicht, alle 100 ganzen Bilder |
| `NET-BAD-PACKET` | v4.12: ein Weltdaten-Paket gab mehr Daten an, als hineinpassen – beschädigt, gekürzt verarbeitet |
| `NET-DUP` | einmal pro Minute: so viele Pakete wurden als Duplikat verworfen. Einzelne sind normal (verlorene Bestätigung), Hunderte heißen, dass echte Pakete verloren gehen (Abschnitt 15). Zeigt auch den Teststart `OPENLOCO_NET_SEQ_START` |
| `TOWN-LIST` | Städteliste importiert, verwendet (`using '…' with N town names`) oder unbrauchbar (mit Grund); beim Szenariostart `N scenario town(s) renamed with '…'` |
| `MOD-LOAD` | Haken „Eigene Züge (Mods)" beim Szenariostart: wie viele Mod-Fahrzeuge hinzugefügt, schon enthalten oder übersprungen wurden (mit Namen) |
| `MOD-IMPORT` | „Züge importieren…": jede kopierte Datei, am Ende Dateien, neue Objekte im Index, installierte Mod-Fahrzeuge |
| `NET-WORLDSUM` | Host: die Weltprüfsumme des Clients (Elemente ohne Vorschauen, Geld Firma 0, Fahrzeuge) weicht bei diesem Tick ab, mit beiden Werten; löst Schnappschuss und Auto-Resync aus |
| `MAP-PING` | Karten-Ping gesendet (`sent`) oder vom Mitspieler empfangen (`received`), mit Weltkoordinaten |
| `CAMERA-JUMP` | „Zum Mitspieler springen": Ziel in Weltkoordinaten |
| `DESYNC-REPORT` | Desync-Bericht geschrieben (Zahl der Dateien, Pfad) oder fehlgeschlagen |
| `AI-ACTION` | nur im Netzwerkspiel: Entscheidung einer KI-Firma (`tick=`, `company=`, Text aus `logAiAction`). In beiden Logs vergleichen, der erste Unterschied ist die erste abweichende Entscheidung |
| `RESYNC-EXPORT` | Host: Welt an einen Client übergeben, mit `tick=`, `idx=`, `els=` (ohne Vorschauen), `money=` (Firma 0), `bytes=` |
| `RESYNC-IMPORTED` | Client: dieselben Zahlen direkt nach dem Import. Gleicher Tick, andere Zahlen = Übertragung nicht treu |
| `NET-MODS` | Mod-Abgleich vor der Übertragung: Liste angeboten, wie viele dem Client fehlen (Client nennt jede), oder „packed in full" ohne Abgleich |
| `NET-RULES` | Welt-Regeln (Abschnitt 38). Host: Werte beim Öffnen. Client: Werte des Hosts und die eigenen, `the host's count` = sie waren verschieden, die des Hosts gelten. Warnung, wenn der Host älter als v5.0 ist |
| `NET-XFER` | Client: Welt angekommen, Zahl der Stücke, Bytes und Dauer in ms seit der Anfrage. `chunk N arrived ahead of the header`: Stücke haben den Kopf überholt, seit v5.0 harmlos (Abschnitt 37). `world has X bytes instead of Y`: unvollständig, wird neu angefragt |
| `NET-PACE` | viele Pakete warten auf das Sendefenster (alle 256 mehr eine Zeile); oder die Socket-Puffer ließen sich nicht vergrößern |
| `MOD-INSTALL-FAILED` | eine mitgeschickte Mod wurde nicht installiert, mit Grund |
| `MOD-JOIN-FAILED` | die Welt ließ sich nicht laden, je fehlendem Objekt eine Zeile mit Grund |
| `MOD-MANAGER` | Mod-Verwaltung hat den Ordner gelesen: Zahl der Dateien, davon defekt |
| `MOD-DELETE` | Mod-Verwaltung hat eine Datei gelöscht (oder konnte es nicht) |
| `CHAT-SHOWN` | eine Chatzeile des Mitspielers wurde angezeigt |
| `AUTOSAVE-SKIP` | Monats-Autosave beim Vorspulen ausgelassen, weil der letzte noch keine `mpAutosaveMinutes` her ist |
| `NET-JOIN-ADDR` | die beim Beitritt eingegebene Adresse wurde als `last_join_address` gespeichert und wird beim nächsten Mal vorausgefüllt |
| `SHIP-PATH` | ein Schiff erreicht sein Ziel nicht, weil sein Gewässer nicht dorthin führt (`can't reach tile (x,y)`), einmal pro Schiff und Ziel; `has a route again`, sobald es wieder einen Weg gibt |
| `MOD-PACK` | Mods im Spielstand bzw. in der Welt für den Beitritt eingepackt (Host) oder mit der Welt angekommen und installiert (Client) |
| `NET-BYE` | jemand verlässt das Netzwerkspiel absichtlich: `leaving the network game (Grund)` auf der gehenden Seite, beim Host `client #N 'Name' left the game` und danach `news posted - 'Name' (company N) left/timed out`, beim Client `the host left the game, continuing offline` |
| `GHOST-VEHICLE` | Fahrzeugvorschau vor einem replizierten Befehl hochgehoben; seit v4.0 mit `airport edge … released` / `dock of station … released`, wenn die Vorschau einen Platz am Flughafen oder Hafen belegt hatte (Abschnitt 26) |
| `AI-CLEARANCE` | nur im Netzwerkspiel: ein echter Bau eines Spielers kreuzt den Plan einer KI-Firma, die ihn darum aufgibt (`tick=`, `company=` KI, `plan crossed by company`). Muss in beiden Logs gleich stehen; Vorschauen lösen es seit v4.0 nicht mehr aus (Abschnitt 25) |
| `FOOD-BRAND` | beim Laden einer älteren Welt bekamen N Lebensmittelfabriken eine Marke; oder kein freier Name (`keeping the plain name`) |
| `SHOWCASE:` | `--showcase`: Objekt ins Szenario aufgenommen (Nummer), wie viele Stücke wo gebaut wurden, Farbmaske und Farben je Zeile; oder warum nicht (nicht im Objektindex, Objektgrenze, kein freies Land) |
| `UPNP:` | Portfreigabe des Hosts: angefragt, `router forwards UDP … to …`, `failed - Grund`, entfernt, im Menü umgeschaltet |
| `HANG` / `HANG-STACK` / `HANG-END` | seit v4.7: der Hauptthread hat 10 s (dann 30, 120 s) keinen Durchlauf beendet; Phase (`tick`/`render`/`messages`/`simulate`), Tick und sein Stack mit Funktion und Quellzeile. `HANG-END`: er läuft wieder, mit Dauer (Abschnitt 29) |
| `HANG-THREAD` | seit 09.12.2026 (experimentell): beim ersten `HANG`-Bericht jeder andere Thread des Prozesses, danach dessen `HANG-STACK` – zeigt, worauf der Hauptthread wartet (z. B. hängende Malthreads) |
| `TILE-OOB-STACK` | seit v4.7: Stack zu `Attempted to get tile out of bounds!`, einmal je Schub, höchstens fünf pro Lauf (Abschnitt 29) |
| `TICK-SLOW` | ein Teilschritt eines Ticks brauchte über 250 ms — zeigt Hänger mit Namen |
| `CRASH` / `CRASH-STACK` | Stacktrace mit Funktion und Quellzeile, aufgelöst über die `OpenLoco.pdb` neben der exe; jede Zeile trägt zusätzlich `[exe+0x…]`, damit sich ein Stack ohne pdb nachträglich mit der pdb des Releases auflösen lässt |
| `THROW-STACK` | Stacktrace **im Moment des Werfens** einer C++-Ausnahme (Vectored Exception Handler), höchstens 10 pro Lauf, `GameException` ausgenommen. Nötig, weil Ausnahmen, die erst oben in `main` gefangen werden, dort keinen Stack mehr haben. Auch abgefangene, harmlose Ausnahmen erscheinen hier — maßgeblich ist die letzte vor einem `CAUGHT AT TOP LEVEL` |
| `ORDER-INSERT: refused` | Fahrplaneinfügung mit unmöglichem Offset abgelehnt statt Speicher zu zerlegen |
| `NET-DIAG` | pro Sekunde: RTT, Tick-Rückstand, Befehlsindizes, Pakete/s, Desync-Flag |
| `SELFTEST:` | Ablauf des Selbsttests: Kandidaten, Schritte, gesendete Absprachen, gesetzte Vorschauen mit Zustand der Kachel |
| `SELFTEST-RESULT` | ein Prüfpunkt, `PASS` oder `FAIL`, mit dem gesehenen Signalzustand in Klammern. Host und Client prüfen jeweils ihre eigene Welt |
| `SELFTEST-SAVE` | Spielstand für den Weltvergleich geschrieben, mit Tick |
| `SELFTEST-SHOT` | Bild für Menschen: nach dem Wagenverkauf pingt der Host eine Gleisstelle an, beide machen einen Screenshot (Ping-Markierung, beim Host zusätzlich der Ticker). Liegen im Screenshot-Ordner, werden nicht automatisch geprüft. Seit 06.12.2026 auch `buildshot starts/complete` (Host) und `client watches the build shot` (Client) für das Bau-Bild |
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
src/OpenLoco/src/Network/WorldRules.cpp/.h           Regeln des Hosts gelten für beide (Abschnitt 38)
src/OpenLoco/src/Graphics/Lights.cpp/.h              Lichtquellen sammeln, Lichtkarte mit Verdeckung (Markierungspuffer), Glühbirnen
src/OpenLoco/src/GameCommands/Terraform/CreateWall.cpp  canConstructWall übergeht Geister (Abschnitt 33)
src/OpenLoco/src/GameCommands/Vehicles/VehiclePlace.cpp  Geister-Markierung vor dem Aufsetzen (Abschnitt 33)
src/OpenLoco/src/Vehicles/Vehicle.cpp, VehicleBogie.cpp  Vorschau-Fahrzeuge lassen die Straße in Ruhe; Wrack-Kollision ohne Geister
src/OpenLoco/src/GameCommands/Vehicles/CloneVehicle.cpp/.h  Klonen ohne Route
src/OpenLoco/src/Input/Keyboard.cpp, Ui/Windows/Options.cpp, Config.cpp/.h  W A S D scrollen
src/OpenLoco/src/Ui/Windows/OwnSongs.cpp, MusicJukebox.cpp  eigene Songs verwalten
src/OpenLoco/src/Vehicles/OrderManager.cpp/.h        rawOrderAt/findRawOrder, kOrderSizes mit 8 Einträgen (Abschnitt 31)
src/OpenLoco/src/GameCommands/Vehicles/VehicleOrderDelete/Up/Down  Offset geprüft, Löschen mit Auftragsinhalt
src/OpenLoco/src/Network/ExpenseGuard.cpp            Ausgaben-Hinweis statt Rückfrage
src/OpenLoco/src/Showcase.cpp, CommandLine.cpp, Ui/Screenshot.cpp  --lightshot
src/Diagnostics/src/LogTerminal.cpp                  schweigt ohne Konsole
cmake/make-console-exe.ps1                           OpenLoco-Konsole.exe (Konsolen-Subsystem)
src/OpenLoco/src/Game.cpp                            Speichern-Dialog im eigenen Ordner (Abschnitt 32)
src/OpenLoco/src/Ui/Windows/RouteManager.cpp         Routen verwalten (v4.9); Knopf in ToolbarTop.cpp
src/OpenLoco/src/GameCommands/Vehicles/VehicleOrdersCopy.cpp/.h  ohne Quelle: Route löschen
src/OpenLoco/src/GameCommands/Company/ChangeLoan.cpp/.h  Autotilgung mit dem Befehl (Abschnitt 30)
src/OpenLoco/src/Ui/Windows/CompanyWindow.cpp        Kredit eingeben, Höchstkredit/noch möglich, Autotilgung per Befehl
src/OpenLoco/src/HangWatchdog.h                      Hänger-Wächter (Umsetzung in OpenLoco.cpp), HANG-STACK
src/OpenLoco/src/Paint/Paint.cpp/.h, Viewport.cpp    Silhouetten jedes Sprites in den Licht-Markierungspuffer
src/OpenLoco/src/World/CompanyAi/CompanyAi.cpp       isSuitableForStation mit getClampedRange (Abschnitt 29)
src/OpenLoco/src/Map/TileManager.cpp                 TILE-OOB-STACK
src/OpenLoco/src/Paint/PaintVehicle.cpp              Scheinwerfer, erleuchtete Personen-/Postwagen
src/OpenLoco/src/Paint/PaintSignal.cpp               rote/grüne Signallichter; Bahnübergang blinkt (PaintRoad.cpp)
src/OpenLoco/src/Paint/PaintRoad.cpp, PaintStation.cpp, PaintBuilding.cpp  melden Laternen, Stationen, HQ als Lichtquelle
src/OpenLoco/src/Graphics/DayNight.cpp/.h            Tag und Nacht (Nachttabellen, Tageszeit, OPENLOCO_FORCE_NIGHT)
src/OpenLoco/src/Ui/Windows/ToolbarTopCommon.cpp     Schalter „Tag und Nacht" im Ansichts-Menü
src/OpenLoco/src/Graphics/HdSprites.cpp/.h          HD-Welt; entityMargin() für Rand um Fahrzeuge (14.12.2026)
src/OpenLoco/src/Paint/PaintEntity.cpp, ViewportManager.cpp  malen/erneuern den HD-Rand mit
src/OpenLoco/src/Vehicles/VehicleDraw.cpp           inlineLeftOverhang: Busse in Listen nicht abgeschnitten
src/OpenLoco/src/Paint/PaintVehicle.cpp              kBoundingBoxFactorsByYaw 17-31 gespiegelt: kein Abschneiden in Kurven
src/OpenLoco/src/Showcase.cpp/.h                     Gebäude-Schaukasten (--showcase), Aufruf in OpenLoco.cpp
src/OpenLoco/src/Ui/Windows/ActivityWindow.cpp       Bilanz mit festen Textfarben
src/OpenLoco/src/Ui/PixelIcons.cpp/.h                Pixel-Symbole (Palette, Zeichnen, Netzwerk-Menü), aus ToolbarTop.cpp herausgelöst
src/OpenLoco/src/Ui/Dropdown.cpp/.h                  isItemDisabled (graue Symbole); graue Schrift in durchscheinenden Menüs
src/OpenLoco/src/Map/TileClearance.cpp               KI-Ausweichen nicht bei Vorschauen, AI-CLEARANCE (Abschnitt 25)
src/OpenLoco/src/GameCommands/GameCommands.cpp/.h    isGhostCommandRunning; HQ-Rabatt in loc_4313C6 mit Schreibzählern für Position/Ausgabenart
src/OpenLoco/src/Vehicles/VehicleManager.cpp         removeGhostPlacements gibt Flughafen-Kante/Hafen frei (Abschnitt 26)
src/OpenLoco/src/Map/TileManager.cpp                 Aufräumer: Haltestellen (releaseStationPreviewBase), Gebäude, Bäume, Mauern (Abschnitt 27)
src/OpenLoco/src/GameCommands/Track/RemoveTrainStation.cpp, Road/RemoveRoadStation.cpp  clearZ um height / kSmallZStep (Abschnitt 27)
src/OpenLoco/src/Network/Activity.cpp/.h             Aktivität je Spieler (Ticker, Bilanz)
src/OpenLoco/src/Ui/Windows/ActivityWindow.cpp       Ticker (WindowType 65) und Bilanz (66)
src/OpenLoco/src/Network/NetworkClient.cpp, NetworkServer.cpp  Activity-Aufruf, noErrorWindow für Befehle des Mitspielers, allgemeiner Fehlertitel (Abschnitt 28)
src/OpenLoco/src/Network/Network.cpp/.h              Netzwerkversion 8, Ping-Markierung (getMapPingMarker), UPnP-Schalter
src/OpenLoco/src/Network/Upnp.cpp/.h                 UPnP-Portfreigabe (IUPnPNAT, eigener Thread)
src/OpenLoco/src/Ui/Windows/Main.cpp                 Ping-Markierung in der Hauptansicht (PingMarker)
src/OpenLoco/src/Input.cpp/.h, Input/MouseInput.cpp  Ping mit der mittleren Maustaste (middleMouseClick)
src/OpenLoco/src/World/Headquarters.cpp/.h           HQ-Stufen und -Vorteile
src/OpenLoco/src/World/Company.cpp                   HQ steigt höchstens eine Stufe pro Monat
src/OpenLoco/src/GameCommands/Company/BuildCompanyHeadquarters.cpp  HQ beginnt bei Stufe 1, fester Grundpreis + Platzkosten (Spieler)
src/OpenLoco/src/Vehicles/VehicleHead.cpp            Frachtbonus in der HQ-Stadt
src/OpenLoco/src/World/Town.cpp                      Ansehen und Wachstum durch das HQ
src/OpenLoco/src/Ui/Windows/CompanyWindow.cpp        HQ-Stufe und Vorteile im Reiter Details
src/OpenLoco/src/World/FoodBrands.cpp/.h             Lebensmittel-Marken
src/OpenLoco/src/GameCommands/Industries/CreateIndustry.cpp  Marke und Farbe für neue Lebensmittelfabriken
src/OpenLoco/src/S5/S5.cpp                           Marken für ältere Welten beim Laden
src/OpenLoco/src/Ui/Windows/TimePanel.cpp            Menüeinträge „Bilanz pro Spieler", „Router-Port öffnen (UPnP)"
src/OpenLoco/src/Config.cpp/.h                       mpUpnp
src/OpenLoco/src/Network/SelfTest.cpp                Fälle stationghost-clearz, stationghost-swept
src/OpenLoco/src/Localisation/StringIds.h            2513-2534 Fehlertitel, Ticker, Bilanz; 2535-2539 HQ; 2540-2542 UPnP; 2543-2544 Menüeintrag mit Symbol
data/language/en-GB.yml, de-DE.yml                   Texte 2513-2545
cmake/vcpkg-triplets/x64-windows-openal.cmake        OpenAL als DLL mit statischer C-Laufzeit
thirdparty/CMakeLists.txt                            OpenAL aus build/windows/vcpkg_openal, wenn vorhanden
src/OpenLoco/CMakeLists.txt                          neue Quellen; OpenAL32.dll nach dem Bauen neben die exe
distribution/multiplayer/LIZENZEN/                   Lizenztexte der Bibliotheken (Quelle für build\windows\Release\LIZENZEN)
scripts/gemeinsam.ps1, scripts/release.ps1          Spielpaket mit OpenAL32.dll und LIZENZEN (früher gitlab/build-auffrischen.cmd)
src/OpenLoco/src/Ui/Windows/ModManager.cpp          Mod-Verwaltung (Liste, Zustand, Löschen; MOD-MANAGER, MOD-DELETE)
src/OpenLoco/src/Ui/Windows/Error.cpp                Chat-Popup (openChatMessage)
src/OpenLoco/src/Ui/Dropdown.cpp/.h                  setItemPainter (eigene Zeichnung je Eintrag)
src/OpenLoco/src/Objects/ObjectManager.cpp/.h        getInstallFailures, MOD-INSTALL-FAILED
src/OpenLoco/src/World/CompanyAi/CompanyAi.cpp       AI-ACTION im Netzwerkspiel
src/OpenLoco/src/Network/Socket.cpp                  Socket-Puffer 4 MB
src/OpenLoco/src/GameCommands/Road/CreateRoad.cpp, Airports/CreateAirport.cpp, Docks/CreatePort.cpp  Vorschau setzt keinen Firmenstatus (Abschnitt 21)
src/OpenLoco/src/Network/NetworkConnection.cpp/.h   Duplikat-Fenster (pop_front), NET-DUP, OPENLOCO_NET_SEQ_START; Sendefenster (kMaxPacketsInFlight, NET-PACE)
src/OpenLoco/src/Objects/ModSupport.cpp/.h           Mods: ins Szenario laden, Import-Dialog (MOD-LOAD, MOD-IMPORT)
src/OpenLoco/src/Ui/Windows/ScenarioSelect.cpp       Städtenamen, Mods-Haken, „Züge importieren…"
src/OpenLoco/src/Scenario/Scenario.cpp               applyScenarioSelectOptions vor start()
src/OpenLoco/src/S5/S5.cpp/.h                        Mods auch im Netzwerk einpacken (MOD-PACK), nur fehlende (setObjectsNotToPack), MOD-JOIN-FAILED, lastSaveWasNotWritable
src/OpenLoco/src/Message.h, Message.cpp              Meldungstypen multiplayerPlayerLeft (31), shipNoWaterRoute (32)
src/OpenLoco/src/MessageManager.cpp                  Texte der Meldungen „Mitspieler weg" und „kein Wasserweg"
src/OpenLoco/src/Vehicles/VehicleHead.cpp            Schiffs-Wegsuche über das ganze Gewässer (findWaterRoute, SHIP-PATH)
src/OpenLoco/src/Ui.cpp/.h                           bringToFront() nach Windows-Dateidialogen
src/OpenLoco/src/Ui/Windows/StationPicker.cpp        Fenster „Bahnhof oder Haltestelle bauen"
src/OpenLoco/src/Ui/WindowType.h                     stationPicker = 62, modManager = 63
src/OpenLoco/src/World/TownNameLists.cpp/.h          Städtelisten (eingebaut + Import), Dialog ohne Besitzer
src/OpenLoco/src/World/TownManager.cpp               Stadtnamen aus der Liste
src/OpenLoco/src/Ui/Windows/LandscapeGeneration.cpp  Auswahl und Import der Städteliste
src/OpenLoco/src/Ui/Windows/Options.cpp              „Songs importieren…" unter Audio
src/OpenLoco/src/Game.cpp                            Speichern/Laden/Beenden im Mehrspieler lokal, Network::leave
src/OpenLoco/src/Ui/Windows/ToolbarTop.cpp           Speichern im Mehrspieler lokal, Bahnhofs-/Haltestellen-Knopf mit eigenem Symbol, vier Symbole im Haltestellen-Menü
src/OpenLoco/src/Audio/MusicImport.cpp/.h            Songs importieren (Dialog + Umwandlung über Media Foundation, eigener Thread)
src/OpenLoco/src/Ui/Windows/MusicJukebox.cpp         Knopf „Songs importieren…", pollImport, Knopf gesperrt während Import
src/OpenLoco/src/Localisation/StringIds.h            2444 Haltestelle, 2445-2449 Musikimport, 2450-2454 Haltestellenarten, 2455-2461 Städtelisten, 2462-2463 Mitspieler weg, 2464-2473 Szenario-Optionen und Mods, 2474 Schiff ohne Wasserweg, 2475-2483 Fahrplan übernehmen und Ersetzen, 2484 Chat, 2485 Speichern ohne Schreibrecht, 2486 Haltestellen-Menü, 2487-2499 Mod-Verwaltung
src/OpenLoco/src/OpenLoco.cpp                        Tick-Schleife, WorldSimulationScope, TICK-SLOW, Crash-Diagnose, Selbsttest-Aufrufe, Kommandozeilen-Start, MP-VERSION, Autosave beim Vorspulen
src/OpenLoco/src/GameCommands/GameCommands.cpp/.h    WorldSimulationScope, _gameCommandFlags, RNG-Leak-Melder, getCommandName
src/OpenLoco/src/GameCommands/Vehicles/VehicleOrderInsert.cpp
src/OpenLoco/src/GameCommands/Vehicles/VehicleRearrange.cpp
src/OpenLoco/src/GameCommands/Track/CreateTrack.cpp  CREATE-TRACK-FAIL für die fünf stummen Abbruchpfade; Vorschau setzt keinen Firmenstatus
src/OpenLoco/src/Map/TileManager.cpp/.h              removeAllGhostElements (inkl. Signal-Seiten-Vorschauen), countUsedElements, countRealElements
src/OpenLoco/src/Map/TreeElement.cpp                 Baumausbreitung als CompanyId::neutral
src/OpenLoco/src/Network/Network.cpp/.h              Version 6 (Mod-Abgleich), Stats, Resync-Fassade, Startguthaben beim Serverstart, Chat an Selbsttest, Chat anzeigen
src/OpenLoco/src/Network/NetworkClient.cpp/.h        Szenen-Flag, Resync, CMD-MISMATCH, Diagnose, Mod-Abgleich (receiveModListPacket), RESYNC-IMPORTED, NET-XFER
src/OpenLoco/src/Network/CommandExecution.cpp/.h     executeReplicatedCommand: ein replizierter Befehl, wie Host und Client ihn ausführen (Abschnitt 35)
src/OpenLoco/src/Network/NetworkServer.cpp/.h        Mod-Abgleich und sendStateToClient, RESYNC-EXPORT, Zeitungsmeldung beim Gehen des Clients, runGameCommands(completedTick), Ping mit Tick-Ende-Zufall, Ergebnis im Paket, Join-Index, Diagnose, Absender je Befehl (by=)
src/OpenLoco/src/S5/S5.cpp                           Speichern ohne Schreibrecht: false statt Absturz
src/OpenLoco/src/Network/Packet.h                    PongPacket, result im GameCommandPacket, chatText (Nullterminator), ModListPacket, RequestStatePacket Phase 1
src/OpenLoco/src/Network/MultiplayerVersion.h        Mehrspieler-Version, geschrieben von scripts/release.ps1 (seit v3.5 unabhängig von der Netzwerkversion)
src/OpenLoco/src/Ui/Windows/TitleVersion.cpp         Mehrspieler-Version und „(Netz N)" im Titelbildschirm
src/OpenLoco/src/Network/DesyncReport.cpp           Desync-Bericht als Zip (DESYNC-REPORT)
src/OpenLoco/src/Ui/Windows/ChatWindow.cpp          Chat-Verlauf (WindowType::chat = 64)
src/OpenLoco/src/Input/MouseInput.cpp                Strg+Klick = Karten-Ping
src/OpenLoco/src/Network/NetworkBase.cpp             MEM-DEBUG-Zähler in der Empfangsschleife (1x/min); Längenprüfung der Pakete (Abschnitt 23)
cmake/OpenLocoCommon.cmake, build/windows/src/*/*.vcxproj  /d1trimfile, /PDBALTPATH (Abschnitt 22)
src/OpenLoco/src/Network/DesyncGuard.cpp/.h          Zufalls-Historie, Desync-Schnappschuss, Auto-Resync
src/OpenLoco/src/Network/ExpenseGuard.cpp/.h         Ausgaben-Warnung
src/OpenLoco/src/Ui/WindowManager.cpp/.h             Fenster-Absturzschutz (WINDOW-CRASH)
src/OpenLoco/src/Input/Shortcuts.cpp                 Entf/Einfg im Bau-Fenster
src/OpenLoco/src/Localisation/StringIds.h            2440-2443 Ausgaben-Warnung
src/Utility/include/OpenLoco/Utility/String.hpp      nullTerminatedView: Länge bis zum Nullzeichen (Fehler im Original)
src/OpenLoco/src/Jukebox.cpp/.h                      eigene Songs aus %AppData%\OpenLoco\music (fest, nicht aus PathId::save)
src/OpenLoco/src/Audio/Audio.cpp/.h, Music.cpp       WAV-Lader für eigene Songs, Wiedergabe
src/OpenLoco/src/Ui/Windows/MusicSelection.cpp       eigene Songs in der Musikauswahl, Klick-Grenze
src/OpenLoco/src/Ui/Windows/MusicJukebox.cpp         Auswahlliste auf 40 Einträge begrenzt
src/OpenLoco/src/Network/SelfTest.cpp/.h             Selbsttest (--selftest), siehe Abschnitt Selbsttest
src/OpenLoco/src/CommandLine.cpp/.h                  Option --selftest
src/OpenLoco/CMakeLists.txt                          SelfTest.cpp/.h, MultiplayerVersion.h, ModManager.cpp eingetragen (ModManager.cpp auch direkt in build/windows/src/OpenLoco/OpenLoco.vcxproj)
src/OpenLoco/src/Vehicles/OrderManager.cpp/.h        insertOrder-Schutz, clearNumDisplayFrames
src/OpenLoco/src/Vehicles/VehicleManager.cpp         removeGhostPlacements, Zustandsprüfsumme
src/OpenLoco/src/Viewport.cpp                        drawRoutingNumbers abgesichert
src/OpenLoco/src/World/CompanyManager.cpp/.h         KI auf beiden Seiten, Startguthaben
src/OpenLoco/src/Ui/Windows/TimePanel.cpp            Ping/DESYNC, Resync, Vorspulen; Null-Prüfung im Chat (Abschnitt 18)
src/OpenLoco/src/Ui/Windows/TitleMenu.cpp            Point-Argumente, Menütext; letzte Beitritts-Adresse; Knopf „Mods verwalten"
src/OpenLoco/src/Ui/Windows/VehicleList.cpp          Sortierung abgesichert, Liste jedes Bild neu befüllt
src/OpenLoco/src/Ui/Windows/StationWindow.cpp        Sortierung abgesichert
src/OpenLoco/src/Ui/Windows/Vehicle.cpp              convertGhost im Netzwerk deaktiviert; „Fahrplan übernehmen…", „Ersetzen durch neues Modell…"
src/OpenLoco/src/Ui/Windows/BuildVehicle.cpp         lastCreatedVehicleId abgesichert; Ersetzen-Modus (openForReplace)
src/OpenLoco/src/GameCommands/Vehicles/VehicleOrdersCopy.cpp/.h  Befehl 85: Fahrplan übernehmen
src/OpenLoco/src/GameCommands/Vehicles/VehicleReplace.cpp/.h     Befehl 86: Fahrzeug ersetzen
src/OpenLoco/src/GameCommands/GameCommands.cpp/.h    Befehle 85/86 eingetragen (Tabelle, Namen)
src/OpenLoco/src/Config.cpp/.h                       networkDesyncTrace, network.enabled ab Werk an, last_join_address
src/OpenLoco/src/Localisation/StringIds.h            2438 multiplayer_mode, 2439 multiplayer_resync
data/language/en-GB.yml, de-DE.yml                   Texte 2438-2499
```

---

## Bauen und testen

Visual Studio 2022, Konfiguration **Release / x64**. Gebaut wird mit
`scripts\build.ps1` aus `engine\` nach `C:\OL\_lokal\build\windows` (außerhalb von
Git; der Ort steht in `scripts\gemeinsam.ps1`, umstellbar über `OPENLOCO_LOKAL`).
Beim ersten Mal richtet das Skript CMake ein (`cmake --preset windows -B …`, vcpkg holt
die Bibliotheken) und installiert OpenAL Soft als DLL. Danach baut es und stellt das
spielbare Spiel samt `BUILD-INFO.txt` nach `C:\OL\_lokal\verteilung\aktuell` – dorthin
zeigt die Desktop-Verknüpfung. Läuft das Spiel von dort, meldet es das und lässt den
Ordner stehen. `-Neu` richtet CMake neu ein, `-NurBauen` lässt den Spielordner aus.

Zum Testen zwei Instanzen auf einem Rechner: `allow_multiple_instances: true`
in `%AppData%\Roaming\OpenLoco\openloco.yml`.

```
openloco.exe host "C:\Pfad\zum\Szenario.SC5"
openloco.exe join 127.0.0.1
```

Einstellungen, die die Simulation verändern (KI-Firmen, Pannen, Züge wenden am Signal …), gibt seit v5.0
der Host vor (Abschnitt 38). Neue Einstellungen dieser Art gehören in `Network/WorldRules`.
Netzwerkversion ist **17** — ältere Builds werden beim Verbinden abgelehnt.

**OpenAL als DLL (seit v4.0).** `build.ps1` erledigt das selbst, wenn
`…\build\windows\vcpkg_openal` fehlt: `vcpkg install openal-soft:x64-windows-openal`
mit dem Triplet aus `engine\cmake\vcpkg-triplets`. Liegt der Ordner vor, nimmt
`engine\thirdparty\CMakeLists.txt` OpenAL von dort (`OpenAL_DIR` erzwungen, sonst
gewänne der zwischengespeicherte Pfad zur statischen Fassung), und
`engine\src\OpenLoco\CMakeLists.txt` kopiert `OpenAL32.dll` nach dem Bauen neben die
exe. Fehlt er, wird statisch gelinkt – dann fehlt die DLL, und `build.ps1` bricht beim
Zusammenstellen des Spielordners ab.

**Achtung, Projektdateien:** Ändert sich eine `CMakeLists.txt` (z. B. neue
Quelldatei), lässt `ZERO_CHECK` beim nächsten Bauen CMake laufen, und die
`.vcxproj`-Dateien im Bau-Ordner werden **neu erzeugt**. Was nur dort von Hand
eingetragen war, ist dann weg (am 24.11.2026 so mit der ersten OpenAL-Umstellung
passiert). Einstellungen gehören in die CMake-Dateien.

Das Spielpaket stellt `scripts\gemeinsam.ps1` (`New-Spielordner`) zusammen: exe,
Konsolen-exe, pdb, OpenAL32.dll und `data\` aus dem Bau, dazu aus `distribution\`
`LIESMICH.txt`, `RECHTE.txt`, `LIZENZEN\` und `openloco.yml` (als `SETUP\`), aus
`engine\` `LICENSE` (als `LICENSE.txt`) und `CONTRIBUTORS.md`. Die Spieler-Anleitung
gibt es nur noch einmal, in `distribution\LIESMICH.txt`.

---

## Versionen und Releases

Versionen zählen die Releases: `v3.4` → `v3.5` → … Bis v3.4 war die erste
Zahl die Netzwerkversion. Seit v3.5 ist sie davon entkoppelt, auf Wunsch des
Nutzers: Ein Sprung auf v4.0, nur weil sich das Protokoll ändert, ergab für
die Spieler keinen Sinn. `release.ps1` nimmt den höchsten Tag `vX.Y` und zählt
`Y` hoch; eine neue Hauptnummer gibt es nur mit `-Hauptversion N`.

Ob zwei Builds zusammen spielen, entscheidet allein `kNetworkVersion`
(`Network.h`, derzeit 17). Der Titelbildschirm zeigt sie neben der Version:
„Multiplayer v3.5 (Netz 4)" (`TitleVersion.cpp`), das Log in der Zeile
`MP-VERSION`. Achtung: v3.4 (Netz 3), v3.5/v3.6 (Netz 4) und der Stand
danach (Netz 5, Schiffs-Wegsuche; v3.8 Netz 6, Mod-Abgleich; v3.9 Netz 7;
v4.0–v4.4 Netz 8, Abschnitte 25–27 und Hauptquartier/Marken; v4.5 Netz
9, HQ-Preis; v4.6 Netz 10, HQ-Grundpreis und Unterhalt; v4.7 Netz 11,
KI am Kartenrand; v4.8 Netz 12, Autotilgung als Befehl; v4.9 Netz 13, Route
löschen per vehicleOrdersCopy; v4.10 Netz 14, Auftrags-Offsets geprüft; v4.11 Netz 15, Vorschauen
ohne Wirkung auf Straße/Zäune, Klonen ohne Route; ab v4.12 Netz 17, Härtung; die 16 ist
die öffentliche V1.0) spielen jeweils
**nicht** zusammen.

Die Nummer steht in `Network/MultiplayerVersion.h`, erscheint unten links im
Titelbildschirm und als `MP-VERSION` im Log. Zwischen zwei Releases heißt der
lokale Stand `vX.Y-dev`.

**Ein Repository für alles (Monorepo, seit 04.12.2026, Wunsch des Nutzers).**
`rednaxela24/OpenLoco---Custom-Netplay-Edition-` (privat), lokal
`C:\OL\OpenLoco-Workspace`, enthält Quellcode (`engine\`), Mods, Unterlagen, Entwürfe,
Skripte und Vorlagen – aber keine Bau-Ergebnisse mehr (bis v4.11 lag `gitlab\build`
mit exe und pdb im Repository, daher die 45 MB Historie). Davor gab es pro Ausgabe
einen Quellordner mit einem `gitlab\`-Unterordner, und `quellcode-spiegeln.ps1`
kopierte den Code vor jedem Commit nach `gitlab\quellcode\`; die alten Ordner liegen
eingefroren unter `C:\OL\_lokal\archiv-alt`. Zweige: `main` = Netplay Edition,
`v1` = die eingefrorene öffentliche V1.0 (Tag `v1.0`).

`Rednaxela2402/OpenLoco-Netplay` (für Mitspieler, Name in
`scripts\verteilung-repo.txt`) enthält **nur das Spielbare**: Releases mit Spiel-Zip,
ohne Code, pdb und Unterlagen. Das private Repository bekommt je Version dasselbe
Release mit pdb. `rednaxela24/OpenLoco-Multiplayer` ist die öffentliche V1.0
(Abschnitt 34 im Zweig `v1`), eingefroren.

Veröffentlicht wird ausschließlich mit `scripts\release.ps1` und nur nach ausdrücklichem
OK des Nutzers: bauen, Selbsttest, Spielpaket nach `C:\OL\_lokal\verteilung\vX.Y`, pdb
und exe nach `C:\OL\_lokal\pdb-archiv\vX.Y`, Commit, Tag, Push, GitHub-Releases.
v3.3–v3.8 hatten die pdb in der Zip, ab v3.9 nicht mehr. Release-Notizen sind der
Abschnitt `## Unveröffentlicht` aus `CHANGELOG.md`.

---

## Geplant für die nächste Protokolländerung (Netzwerkversion 9)

Alles, was neue Pakete oder Paketfelder braucht, wird hier gesammelt und
zusammen in **einer** Protokolländerung umgesetzt — dann müssen alle Mitspieler
nur einmal gleichzeitig aktualisieren. (Version 4 kam früher als geplant und
ohne diese Punkte, weil der Befehlsstempel-Fehler aus Abschnitt 14 eine
Änderung der Bedeutung erzwang. Version 5 ebenso, wegen der Schiffs-Wegsuche
aus Abschnitt 17, Version 6 wegen des Mod-Abgleichs aus Abschnitt 20.
Version 7 brachte Karten-Ping, Kamerasprung und Weltprüfsumme, Abschnitt 24.
Version 8 (v4.0) kam wegen der Simulationsänderungen aus den Abschnitten
25–27 und Hauptquartier/Marken; Ticker, Bilanz, UPnP und Ping-Markierung
waren dafür geplant und brauchten am Ende kein neues Paket.)

- Derzeit nichts. Bewertet und von den Spielern am 23.11.2026 abgelehnt:
  Bauvorschauen als reines Overlay (gründlichste Lösung gegen
  Vorschau-Desyncs, aber Umbau aller Bauwerkzeuge), Pause-Abstimmung und
  Host-Wechsel (Umbau der Server-Rolle).

---

## Offen

0. **Erstes Internet-Spiel (v3.2, 19.11.2026) — zwei getrennte Probleme.**
   Beide Logs liegen vor (Host `openloco_2026-11-19_18_52_52.log`, Client
   `openloco_2026-11-19_18_51_03.log`). 493 Befehle, auf beiden Seiten
   identisch, RTT 25–50 ms.
   - **Host-Absturz „Malformed vehicle. Incorrect subType!"** um 19:12:09,
     thrown in `Vehicles/Vehicle.h:289` (`VehicleBase::as<>`), gefangen erst
     oben in `main` (`CAUGHT AT TOP LEVEL`), kein `TICK-DEBUG` davor — also
     sehr wahrscheinlich aus der Oberfläche, nicht aus der Simulation. Das
     Fehlerfenster blockierte den Host, der Client lief darum in den Timeout.
     Zwei Sekunden davor hatte der **Client** vier Fahrzeuge verkauft
     (`cmd=6`, idx 490–493); der Host-Spieler hatte den Zug gebaut. Verdacht
     (ungeprüft): ein beim Host offenes Fahrzeugfenster oder eine Liste hielt
     die ID eines verkauften Fahrzeugs — Muster wie Abschnitt 4. Ab v3.3 zeigt
     `THROW-STACK` die Stelle. Danach: Selbsttest-Fall „Client verkauft, Host
     hat das Fenster offen".
   - **Desync ab Tick ~73195** (idx 472): von da an hat der Client ein
     Kartenelement mehr als der Host (`els=`), bis idx 480 fünf mehr und 2
     Geld Unterschied; `NET-DESYNC` meldet es erst bei Tick 76351. Alle
     Befehlsergebnisse waren gleich — die Abweichung kam also aus der
     Simulation oder aus lokalem Zustand, nicht aus einem Befehl. Zwischen
     idx 471 (Tick 73116) und 472 (Tick 73195) gab es keinen Befehl; im
     Client-Log steht dort nur ein Autosave. Ursache offen. Ansatz: mit
     `networkDesyncTrace` (Tick-Spur) nachstellen oder beim nächsten Mal
     sofort beide Spielstände sichern und mit `compare` vergleichen.
0g. **Mit v4.11 beobachten (Abschnitt 33):** Gehen die `NET-WORLDSUM` mit
   einem Element Unterschied weg? Wenn nicht: beide Spieler „Alle Logs
   exportieren", Paare mit `compare -a` vergleichen – das Werkzeug zeigt das
   Element direkt.
0f. **Hänger des Hosts (Abschnitt 29):** Ursache unbelegt. Kandidat seit
   Abschnitt 31: „Auftrag hoch" mit verschobenem Offset lief endlos – mit
   v4.10 abgelehnt. Friert es wieder ein, steht `HANG-STACK` im Log.
0e. **Mit v4.0 beobachten:** Gehen die Desyncs „ohne Befehl in der Nähe"
   (0, 0b, 0c) mit den Fixes aus Abschnitt 25 (KI-Ausweichen durch
   Vorschauen) und 26 (Fahrzeugvorschauen am Flughafen/Hafen) weg? Im
   nächsten Spiel vor jedem Desync nach einem einseitigen `AI-CLEARANCE`
   oder `due to clearance` und nach `GHOST-VEHICLE` suchen.
0d. **Viertes Internet-Spiel (v3.7, 20.11.2026, 21:45–22:52 Ortszeit).**
   Host-Logs `openloco_2026-11-20_20_43_30.log` und `…_20_48_56.log`,
   Client-Log vom Mitspieler (`openloco_2026-11-20_20_34_51.log`). Erledigt:
   Absturz „Nachricht senden" (18), Chat-Anzeige, Ladezeiten (20),
   Mod-Verwaltung und benannte Mod beim Beitritt, Autosave-Flut,
   Speicher-Meldung (Funktionen). Offen:
   - **Warum die KI auseinanderlief** (Abschnitt 19): sehr wahrscheinlich
     gefunden, Abschnitt 25. Bauvorschauen eines Spielers über einer
     KI-Planung ließen die KI nur auf dem Rechner mit der Vorschau ausweichen.
     Im fünften Spiel ging jedem der sieben Desyncs genau das voraus.
   - **Befehl 1431 scheiterte nach dem Resync** beim Client (Abschnitt 19).
     `RESYNC-EXPORT`/`RESYNC-IMPORTED` beim nächsten Resync vergleichen.
   - **Mod `RPE426DB`:** warum sie beim Beitritt scheiterte, zeigt beim
     nächsten Mal `MOD-INSTALL-FAILED`/`MOD-JOIN-FAILED`. In der
     Mod-Verwaltung sieht man, ob sie bei einem der beiden als „lädt nicht"
     markiert ist, und kann sie löschen.
   - Mehr als 240 Mods in einer Welt schicken weiter alles mit (eine
     `ModListPacket` reicht nicht). Bisher nicht vorgekommen.
0c. **Drittes Internet-Spiel (v3.6, 20.11.2026, 17:39–19:05 Ortszeit).**
   Host-Log `openloco_2026-11-20_16_39_15.log`, das Client-Log liegt beim
   Mitspieler. 2289 Befehle. Zwei Desyncs, beide ohne Befehl in der Nähe,
   beide vom Auto-Resync aufgefangen: `NET-DESYNC` (RNG) bei Tick 96863 und
   ein vom Client gemeldeter bei Tick 120995. Die Host-Schnappschüsse liegen
   unter `save\desync\desync_97167_host.SV5` und `desync_121300_host.SV5`.
   Für `compare` fehlen die Client-Gegenstücke.
   **Schiffe „buggen rum" ist kein Mehrspielerfehler.** Mit dem letzten
   Autosave (`autosave_2026-11-20_19-04-44.SV5`) 4000 Ticks headless
   simuliert und die Schiffe mitgeschrieben (vorübergehende Spur in
   `simulateGame`, wieder entfernt). Alle drei Schiffe fahren endlos Kreise
   zwischen zwei Nachbarfeldern. Grund ist die Original-Wegsuche
   (`VehicleHead.cpp::waterPathfind`). Sie ist gierig, schaut höchstens 7
   Felder voraus und fährt nur über Wasser **derselben Höhe**:
   - Schiff 219 und 410 (Wasserhöhe 4) sollen zum Hafen bei Feld (82,166).
     Der Weg führt erst 8 Felder nach Westen durch eine Engstelle
     (Zeilen 178–181 nur bei x ≤ 58 Wasser), also weg vom Ziel. Lokales
     Minimum, Pendeln. Abhilfe im Spiel: Wegpunkte im Fahrplan (Klick aufs
     Wasser im Fahrplan-Werkzeug), z. B. bei (56,180) und (56,174).
   - Schiff 113 liegt in einem kleinen Teich auf Wasserhöhe 2 (Felder
     43–46/292–296, Hafen 40 bei (47,294)). Rundherum ist Land, der Kanal
     daneben hat Höhe 4. Hafen 41 im Fahrplan ist von dort **nie**
     erreichbar. Entstanden durch die `raiseWater`-Befehle des Abends, die
     große Flächen auf Höhe 4 gesetzt haben.
   **Umgesetzt** in Abschnitt 17 (Wegsuche über das ganze Gewässer, Meldung
   bei unerreichbarem Hafen, Netzwerkversion 5). Offen bleiben hier nur noch
   die zwei Desyncs.
0b. **Desync im zweiten Internet-Spiel (v3.3, 20.11.2026) bei Tick 52084.**
   Wie beim ersten: kein Befehl in der Nähe (letzter idx 337 bei Tick 50614,
   `vehicleOrderInsert` des Hosts), alle Ergebnisse gleich, Auto-Resync hat
   funktioniert. Host-Schnappschuss liegt vor
   (`%AppData%\OpenLoco\save\desync\desync_52387_host.SV5`), der des Clients
   liegt beim Mitspieler unter `C:\Users\Default\desync\desync_52387_client.SV5`
   (falscher Ordner, siehe Abschnitt 13). Mit beiden: `openloco compare -a`.
   Verdacht (ungeprüft): Fahrzeugsimulation nach Platzieren/Fahrplan — beide
   Desyncs folgten einige hundert bis tausend Ticks auf solche Befehle.
1. **Dauerlauf mit KI** gelaufen (23.11.2026, v3.9-Stand): 20 000 Ticks auf
   der Welt des vierten Internet-Spiels (`selftest-input\ki_2026-11-20.SV5`,
   Kopie des Desync-Schnappschusses mit den KI-Firmen) mit
   `selbsttest.ps1 -Dauerlauf 20000`. Bestanden: 21 Befehle auf beiden Seiten
   gleich, Zwischen- und Endstand gleich, keine `NET-WORLDSUM`-Meldung, kein
   `GHOST-SWEEP: giving up`. Beide Seiten trafen dieselben 26
   KI-Entscheidungen (`AI-ACTION`, Zeile für Zeile gleich). Die Ursache des
   KI-Desyncs aus Abschnitt 19 ist damit nicht gefunden, denn ohne Spieler mit
   Bauwerkzeug gibt es keine Bauvorschauen; gefunden wurde sie erst im
   fünften Internet-Spiel (Abschnitt 25).
   **v4.0-Stand (24.11.2026):** Dauerlauf 20 000 Ticks auf
   `oiloasis_2026-11-23.SV5` (viele Züge, Flugzeuge, KI): 22 Befehle auf
   beiden Seiten gleich, sechs Vorschau-Runden während des Dauerlaufs sauber
   weggeräumt, Zwischen- und Endstand gleich (der Zwischenstand von Hand
   verglichen, weil das Skript beide Vergleichs-Logs in dieselbe Datei
   schrieb; seitdem wartet es vor jedem Vergleich eine Sekunde). Gescheitert
   war in diesem Lauf nur der neue Prüfpunkt `activity-…`, und zwar beim
   Loggen: der Text trägt das Währungszeichen in der Spielkodierung, der
   Logger lehnt das als ungültiges UTF-8 ab. Jetzt wird nur der ASCII-Teil
   geloggt; im Wiederholungslauf auf der Einsteigerkarte bestanden.
2. **Selbsttest-Fall für Fahrzeugvorschauen** an Flughafen und Hafen
   (Abschnitt 26) fehlt: Flugzeug kaufen, Vorschau am Flughafen setzen,
   replizierten Befehl auslösen, dann muss die Kante frei sein. Braucht eine
   Karte mit Flughafen der Spielerfirma.
3. **Ursache des Geisterverlusts** im Bauwerkzeug selbst beheben, statt nur
   nachzuräumen.
4. **OpenAL-DLL auf einem frischen Rechner:** `vcpkg_openal` entsteht nur
   über den Befehl im Abschnitt „Bauen und testen", nicht automatisch beim
   CMake-Erzeugen. Könnte man über `VCPKG_OVERLAY_TRIPLETS` und ein
   Port-Override im Haupt-Triplet automatisieren; das würde aber alle
   vcpkg-Pakete neu bauen.
5. **Häuservielfalt:** Oil Oasis lädt 31 der 76 Gebäudeobjekte aus
   `F:\Locomotion\ObjData` (gelesen mit einem Skript über die
   Objektliste im Spielstand). Es fehlen u. a. 19 Wohnhäuser
   (`BLDHOU10–20`, `BLDHOUS2–9`), 10 Stadtgebäude (`BLDCTY1`, `6–10`, `12`,
   `25–27`), 11 Alpenhäuser (`BLDALP1–11`), zwei Kirchen, Läden, Hochhaus,
   Leuchtturm, Burgruine. Grenze 128. Welche dazukommen, entscheiden die
   Spieler; danach beim Szenariostart (und für laufende Welten beim Laden)
   nachladen.
5b. **Hauptquartier-Werte im Spiel prüfen:** Grundpreis und Unterhalt (seit v4.6), Schwellen 25/45/65/85 %,
   je Stufe 3 % und +10 Ansehen sind gesetzt, nicht erprobt.
6. **Paketlänge** (früher hier offen) ist behoben, Abschnitt 23. Gehört als
   Fehler im Original zu Punkt 8.
7. **Automatischer Resync bei `CMD-MISMATCH`** gibt es längst: der Client
   meldet `SYS DESYNC`, der Host plant den Schnappschuss, danach holt sich
   der Client die Welt (`DesyncGuard::onDesyncDetectedAsClient`). Im
   Selbsttest vom 23.11.2026 auf Oil Oasis so gelaufen. Punkt erledigt.
8. **Fehlerberichte an OpenLoco**: die drei fehlenden Null-Prüfungen, die
   Offset-Prüfung im Fahrplan und der Kommandozeilen-Start (Abschnitt 7)
   sind echte Fehler im Original und treffen auch den Einzelspieler.
   Dazu seit v4.0: Bauvorschauen lassen die KI ihren Plan aufgeben
   (Abschnitt 25, auch im Einzelspieler: wer mit dem Werkzeug über eine
   KI-Planung fährt, vertreibt die KI), und `RemoveTrainStation`/
   `RemoveRoadStation` ziehen die Stationshöhe in der falschen Einheit ab
   (Abschnitt 27).
