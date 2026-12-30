# Changelog

Newest version first. The notes are in English from version 5.1 on; everything up to 5.0 is in German.

## Unreleased

## v5.1 - 2026-12-30

**Multiplayer first: one desync less, and the game looks like Locomotion again.** Please update both computers.
5.1 still plays with 5.0 (network version 17), but the desync below is only gone when both of you have 5.1. Old
saves load as always.

- **Desync with computer companies fixed.** Before you build something, your computer asks its own world whether
  that is possible and what it costs. If the spot was on a route a computer company had planned, that question
  alone made the company drop its plan, but only on your computer. Some time later the two worlds were different.
  Now only a real build has that effect, on both computers at the same moment.
- **Original or HD:** Options, second tab ("Rendering"), "Graphics". You can switch at any time without a restart,
  and each player decides for themselves. If you already played 5.0 with HD, it stays on.
- **English manual:** `README.txt` in the download now covers everything. The German one is still `LIESMICH.txt`.

New here? Download the zip below, extract all of it and run
`OpenLoco.exe`. You need the original *Chris Sawyer's Locomotion*, and both players need the same version.

*Deutsch: Ein Desync ist behoben, der beim Bauen in der Nähe von KI-Firmen auftreten konnte. Bitte beide
aktualisieren. Das Spiel startet jetzt mit der alten Grafik, die neue lässt sich in den Optionen wählen („Rendering“ →
„Grafik“). Wer schon mit HD gespielt hat, behält HD. Die Anleitung gibt es jetzt auch vollständig auf Englisch.*

## v5.0 - 2026-12-30

> **English:** Redrawn graphics at twice the resolution, city lights at night, rain and snow, search, cinema
> mode, and a much more stable multiplayer. Download the zip, extract all of it, run `OpenLoco.exe`. The original
> *Chris Sawyer's Locomotion* has to be installed. A short English `README.txt` is inside.

**Neue Grafik, Nacht, Wetter und ein stabilerer Beitritt.** Keine Netzwerkänderung: 5.0 spielt auch mit
v4.12 bis v4.14 zusammen (Netz 17). Alte Spielstände laden wie immer.

**Die neue Grafik ist dabei und von Anfang an eingeschaltet.** Die Zip ist deshalb größer (rund 100 MB). Aus- und
wieder einschalten: Optionen, zweiter Reiter („Rendering“), „HD-Grafik“. Jeder entscheidet das für sich, auch im
Netzwerkspiel. Beim Aktualisieren den ganzen Ordner neu entpacken, der Ordner `hd` gehört neben die `OpenLoco.exe`.

### Neue Grafik
- **Alles neu gezeichnet, doppelt so fein:** 165 Fahrzeuge, 76 Gebäude, 39 Bäume, 22 Industrien mit ihren Feldern,
  dazu Brücken, Bahnhöfe, Tunnel, Flughäfen, Häfen, Straßen, Mauern, Klippen und der Boden.
- **Städte mit eigenem Gesicht:** Für viele Häuser gibt es mehrere Entwürfe, jede Stadt zeigt eine andere Auswahl.
- **Ladung auf die Tonne genau:** Kipper und Pritschen zeigen, wie voll sie sind.
- **Liniennummer am Bus:** Vier Busse mit Zieltafel tragen darin klein die Nummer ihrer Linie.
- **Weiche Hügel:** Die Farben laufen von Feld zu Feld ineinander, auch ohne die neue Grafik.

### Nacht
- **Fenster, die einzeln leuchten:** In der Dämmerung gehen sie nach und nach an, in Häusern, Zügen und Bussen.
- **Abend- und Morgenrot**, Lichter spiegeln sich im Wasser, Feuer beleuchtet Türme und Tanks.
- **Flugzeuge mit Blinklichtern**, Startbahnen mit Randlampen, kleinere Lichtkreise unter den Laternen.
- **Licht scheint nicht mehr durch Häuser**, und Namen bleiben im Dunkeln lesbar.
- Bei neuen Installationen ist „Tag und Nacht“ von Anfang an eingeschaltet. Wer schon spielt, behält seine Einstellung
  (Auge-Menü).

### Wetter
- **Regen** mit nassen Straßen, Pfützen und Geräusch. **Schnee**, der auf Dächern, Bäumen und Feldern liegen
  bleibt und wieder taut. Beide Spieler sehen dasselbe Wetter. Abschaltbar im Auge-Menü, ohne Einfluss aufs Spiel.

### Neue Werkzeuge
- **Suche (Strg+F):** Städte, Haltestellen, Industrien und eigene Fahrzeuge finden und hinspringen.
- **Gewinn je Linie** im Routen-Manager: „Linien zeigen“ fasst Fahrzeuge mit denselben Halten zusammen.
- **Haltestellen je Stadt:** Neue Seite im Stadtfenster mit allen Haltestellen, mehrere auf einmal abreißen.
- **Kinomodus (F11):** Leisten weg, die Kamera fährt mit einem Fahrzeug mit. Esc beendet ihn.
- **Weniger Stationsnamen beim Rauszoomen:** Die Schilder überdecken sich nicht mehr. Abschaltbar im Auge-Menü.

### Mehrspieler
- **Häufige Ursache für Desyncs behoben:** Pannen, KI-Firmen, Stadtwachstum, „Züge wenden an Signalen“ und vier weitere
  Einstellungen nahm bisher jeder Rechner aus den eigenen Optionen. Ein einziges Häkchen Unterschied ließ die
  Welten immer wieder auseinanderlaufen, auch nach jeder Reparatur. Jetzt gelten für beide die Einstellungen des
  Hosts, auch wenn sie verschieden sind. Dafür brauchen beide 5.0.
- **Absturz beim Beitreten behoben:** Kam auf einer schlechten Leitung das erste Paket der Welt zu spät an, lud
  der Mitspieler eine leere Welt und das Spiel stürzte ab. Die Reihenfolge der Pakete ist jetzt egal. Den Fehler
  gab es schon in allen früheren Versionen.
- **Mitspieler nicht mehr doppelt angemeldet**, wenn sein Anmelde-Paket zweimal ankommt.
- Geprüft auf einer absichtlich gestörten Leitung: 8 von 100 Paketen verloren, bis zu 150 ms Verzögerung, Pakete
  doppelt und in falscher Reihenfolge. Beide Welten blieben gleich.

### Flüssiger und weniger Fehler
- **Kein langsameres Spiel mehr im Hintergrund:** War das Fenster verdeckt oder minimiert, lief das Spiel unter
  Windows 11 nur noch mit etwa 80 % Tempo, im Netzwerkspiel auch beim Mitspieler.
- **Kein Hänger mehr beim Autosave** (9 statt 830 ms) und ruhiges Schieben der Karte, auch bei Nacht und im Winter.
- **Seltener Hänger beim Start behoben**, der etwa jeden zehnten Start traf.
- **Kein Ruckeln mehr ohne Tongerät**, wenn eigene Musik eingerichtet ist.
- **Fahrzeuge in Kurven** werden vorne nicht mehr abgeschnitten, Busse in der Fahrzeugliste nicht mehr hinten.
- **Leute am Bahnsteig** stehen nicht mehr im Zug.
- **Pause heißt Pause:** Auch das Regengeräusch hört dann auf.

## v4.14 - 2026-12-10

Neue Fahrzeuglichter (vorher als v4.13-beta zum Ansehen). Keine Netzwerkänderung: spielt mit
v4.12 und v4.13 zusammen (Netz 17).

- **Zwei Scheinwerfer und Rückleuchten:** Busse, LKW und Trams haben zwei Scheinwerfer unten
  an den Ecken, Züge je nach Modell zwei Lampen, das Dreilicht-Spitzensignal oder eine große
  Lampe wie die alten amerikanischen Loks. Am Ende jedes Zugs und Straßenfahrzeugs leuchten
  zwei rote Rückleuchten.
- **Jedes Modell hat eigene Lampen:** Alle 207 Fahrzeugmodelle haben einen Eintrag in
  `data\vehicle-lights.yml`, vermessen aus den Bildern der Modelle. Von Hand nachbesserbar,
  das Spiel liest die Datei bei Änderung ohne Neustart neu ein.
- **Lampen kleben am Fahrzeug:** Sie folgen genau dem Bild statt über Dach und Fenster zu
  rutschen. Man sieht nur die Lampen des Endes, das zur Kamera zeigt: von vorn die
  Scheinwerfer, von hinten die Rückleuchten, von der Seite beide.
- **Lichtkegel:** Züge werfen einen Kegel aufs Gleis (hell direkt vor der Lok, weiter vorn
  breiter und schwächer), Busse und LKW einen kleinen Fleck auf die Straße. Die Nase der Lok
  leuchtet um die Lampen herum.
- **Kein Licht mehr durch Berge und Bahnhofsdächer:** Fahrzeuge im Tunnel oder in einer
  Bahnhofshalle leuchten nicht mehr durch.
- **Lichter-Teststrecke** (Werkzeug, `--lamptrack`): baut für jedes Fahrzeugmodell einen
  eigenen Rundkurs, um die Lichter aller Modelle anzusehen.

## v4.13 - 2026-12-10

- **Lizenz:** Die Netplay Edition steht jetzt vollständig unter der MIT-Lizenz, auch der
  Mehrspielermodus und die Erweiterungen. Bisher galt für die eigenen Ergänzungen „Alle
  Rechte vorbehalten“. `RECHTE.txt` im Spielordner erklärt das kurz.
- **Tag und Nacht heißt jetzt „Tag und Nacht (experimentell)“** im Ansichts-Menü. Die
  Lichter sind noch nicht fertig, und das soll man vor dem Einschalten wissen.

## v4.12 - 2026-12-05

Stabilität im Netzwerk, Fehler aus dem Review und der Routen-Manager als Menü.
**Netzwerkversion 17:** Host und Mitspieler brauchen beide v4.12.

- **Absturz beim Beitreten oder Verlassen behoben:** Der Host las die Spielerliste in zwei
  Programmteilen gleichzeitig. Kam genau beim Beitreten oder Gehen eines Spielers ein Paket
  an, konnte der Host abstürzen. Jetzt ist die Liste dagegen abgesichert.
- **Beschädigte Pakete werden verworfen** statt gelesen. Ein beschädigtes Weltdaten-Paket
  beim Beitreten konnte den Mitspieler zum Absturz bringen.
- **Ein Befehl, der doppelt ankommt, läuft nicht mehr doppelt.**
- **„Ersetzen durch neues Modell":** Lässt sich das alte Fahrzeug nicht verkaufen (es ist
  zum Beispiel wieder losgefahren), wird jetzt gar nichts gekauft. Vorher hatte man danach
  beide Fahrzeuge und hatte beide bezahlt.
- **Ausgaben-Hinweis:** zählt nur noch, was wirklich ausgegeben wurde. Gescheiterte Befehle
  ließen den Monatsbetrag zu hoch erscheinen.
- **Routen-Manager als Menü:** Der Knopf oben rechts klappt jetzt wie alle anderen
  Knöpfe ein Menü auf, auch beim Darüberfahren mit offenem Menü. Oben „Routen-Manager –
  alle Fahrzeuge", darunter je Fahrzeugart (Züge, Busse, LKW, …) ein Eintrag mit dem
  eigenen Symbol und der Anzahl; jeder öffnet den Routen-Manager gleich mit dieser Auswahl.
  Neues Logo im Stil eines Streckennetzplans (rote, blaue und grüne Linie mit
  Umsteigeknoten). Die Fahrzeugarten haben eigene Piktogramme wie auf Bahnhofsschildern
  (weißes Symbol auf farbigem Schild) statt der immer gleichen Fahrzeugbilder aus dem
  Spiel. Das Fenster heißt jetzt
  „Routen-Manager".
- **Routen-Manager: Auswahl wird zurückgesetzt,** wenn das Fenster neu aufgeht oder über
  das Menü eine andere Fahrzeugart gewählt wird. Vorher konnte eine alte Auswahl unsichtbar
  bestehen bleiben (z. B. nach dem Laden eines anderen Spielstands), und „Ausgewählte
  löschen" hätte auch Routen von Fahrzeugen gelöscht, die gerade gar nicht angezeigt wurden.

## v4.11 - 2026-12-01

Desync-Ursache gefunden, dazu drei Wünsche aus der letzten Runde.
**Netzwerkversion 15:** Host und Mitspieler brauchen beide v4.11.

- **Desyncs beim Bauen behoben:** Dank Dennis' Log-Export ließen sich die
  Desyncs vom 30.11. zum ersten Mal direkt vergleichen. Zwei Ursachen:
  - Die Vorschau eines Busses oder LKW beim Platzieren – die es nur auf dem
    Rechner des Platzierenden gibt – markierte echte Straßen als „befahren".
  - Eine Gleis-Vorschau verhinderte, dass die Simulation einen Zaun um ein
    Bauernhof-Feld zog, aber nur beim Spieler mit der Vorschau.
  Vorschauen verändern jetzt nichts mehr an der gemeinsamen Welt.
- **Fahrzeug klonen ohne Route:** Im Fahrzeugfenster am Bau-Knopf gibt es
  neben „Klonen" jetzt „Fahrzeug klonen (ohne Route)" – gleiches Fahrzeug,
  leerer Fahrplan, ideal für eine neue Linie.
- **Mit W A S D über die Karte:** In Optionen → Steuerung „Karte mit W A S D
  bewegen" einschalten. Die Pfeiltasten gehen weiterhin. Die Kürzel, die
  sonst auf W/A/S/D liegen (Wasser, Flughäfen, Stationsliste, Häfen), gehen
  dann mit Umschalt.
- **Eigene Songs verwalten:** In der Jukebox gibt es „Eigene Songs
  verwalten…": eine Liste aller importierten Songs zum Auswählen, Abspielen
  und Löschen (mit Rückfrage), dazu „Im Ordner zeigen".

## v4.10 - 2026-11-29

Viele Korrekturen nach dem Spiel am 29.11. **Netzwerkversion 14:** Host und
Mitspieler brauchen beide v4.10.

- **Routen lassen sich wieder sauber bearbeiten:** Wer schnell hintereinander
  Aufträge löschte oder verschob, traf manchmal die falsche Stelle – ein
  Auftrag wurde zerschnitten, und es blieben unsinnige Reste wie
  „Chemikalien laden" beim Bus, die sich nicht entfernen ließen. „Auftrag
  nach oben" konnte das Spiel dabei sogar einfrieren lassen (vermutlich der
  Hänger vom 27.11.). Jetzt löscht das Spiel genau den Auftrag, den man
  angeklickt hat, und lehnt alles andere ab. Schon kaputte Reste heißen in
  der Liste „beschädigter Auftrag – bitte löschen" und lassen sich löschen.
- **Kredit, wie ihr es vorgeschlagen habt:** Im Finanzfenster gibt es jetzt
  „Kredit aufnehmen…" und „Kredit tilgen…", jeweils mit leerem Feld. Betrag
  eintippen, der wird dazugenommen bzw. zurückgezahlt. Ist es zu viel, sagt
  die Bank, wie viel höchstens geht („Zu viel – deine Bank leiht dir
  höchstens noch …"). Mit „max" bzw. „alles" geht es auf einmal.
- **Keine ständige Ausgaben-Rückfrage mehr:** Statt der OK/Abbrechen-Box bei
  großen Ausgaben kommt nur noch ein kurzer Hinweis, der von selbst
  verschwindet, höchstens einmal pro Spielmonat. Gebaut wird immer.
- **Kein Terminal-Fenster mehr:** Das Spiel startet ohne das schwarze Fenster
  mit den Logs. Wer die Logs live sehen will, startet `OpenLoco-Konsole.exe`
  (dasselbe Spiel mit Terminal).
- **„Alle Logs exportieren"** im Karten-Menü (früher „Desync-Bericht
  erstellen"): packt die letzten Logs und alle Desync-Spielstände des Tages
  in eine Zip – auch nach dem Spiel, ohne Netzwerkverbindung. Diese Datei
  einfach schicken.
- **Lichter am fahrenden Zug:** Der Scheinwerfer der Lok scheint nicht mehr
  durch Brückengitter und fremde Wagen, Brückengitter werden nicht mehr
  angeleuchtet, und hinter fahrenden Zügen bleiben keine dunklen Löcher im
  Laternenlicht mehr.
- **Speichern beim Mitspieler:** Der Speichern-Dialog startete beim
  Mitspieler auf Laufwerk C:\, wo man nicht speichern darf. Jetzt beginnt er
  im eigenen Spielstand-Ordner.

## v4.9 - 2026-11-27

Ein eigenes Fenster für die Routen aller Fahrzeuge.
**Netzwerkversion 13:** Host und Mitspieler brauchen beide v4.9.

- **Neuer Knopf „Routen verwalten"** oben rechts in der Leiste, links neben
  den Fahrzeugen (Symbol: Fahrplan auf einem Klemmbrett mit zwei Haltestellen).
  Er öffnet eine Liste aller eigenen Fahrzeuge mit der Zahl ihrer Aufträge
  und den Haltestellen der Route.
- **Filter:** Der Knopf oben links im Fenster schaltet weiter zwischen allen
  Fahrzeugen, Zügen, Bussen, LKW, Straßenbahnen, Flugzeugen und Schiffen.
- **Mehrere auf einmal:** Klick auf eine Zeile wählt das Fahrzeug aus (noch
  ein Klick wählt es wieder ab), „Alle wählen" und „Keine wählen" helfen bei
  vielen Fahrzeugen.
- **Routen löschen:** „Routen der Auswahl löschen" oder „Alle Routen löschen"
  (alle in der gerade gefilterten Liste) – nach einer Rückfrage. Die
  Fahrzeuge fahren dann ohne Fahrplan weiter. Vorher musste man jeden Auftrag
  einzeln löschen.
- **Route an viele übertragen:** Mit Strg+Klick auf ein Fahrzeug wird es zur
  Vorlage (Sternchen vor dem Namen). „Vorlage auf Auswahl übertragen" gibt
  allen gewählten Fahrzeugen gleicher Art dieselbe Route.
- Alles geht wie jede Spieleraktion an beide Spiele, ein Befehl pro Fahrzeug.

## v4.8 - 2026-11-27

Kredit eintippen statt klicken – und ein versteckter Desync-Fehler beim
Kredit. **Netzwerkversion 12:** Host und Mitspieler brauchen beide v4.8.

- **Kredit eingeben:** Im Finanzfenster (Firmenfenster, Reiter „Finanzen")
  gibt es neben dem Kredit den Knopf „Kredit eingeben…". Gewünschten Betrag
  eintippen, Enter – fertig, statt hundertmal auf „+" zu klicken. Punkte,
  Kommas und das Währungszeichen darf man mittippen. Mit „max" nimmt man den
  Höchstkredit auf einmal. Zurückzahlen geht genauso: kleineren Betrag
  eintippen (soweit das Geld reicht), 0 zahlt alles zurück.
- **Wie viel Kredit geht noch:** Unter dem Knopf stehen jetzt „Höchstkredit"
  (was die Bank insgesamt leiht; steigt mit den Jahren) und „Noch möglich"
  (Höchstkredit minus aktueller Kredit).
- **„Kredit automatisch tilgen" gilt jetzt für beide:** Der Haken wurde bisher
  nur auf dem Rechner gesetzt, auf dem man ihn geklickt hat. Dann hätte nur
  dieses Spiel jeden Monat zurückgezahlt und Geld und Kredit wären
  auseinandergelaufen. Jetzt geht der Haken wie jede Spieleraktion an beide
  Spiele.
- Nebenbei spart das Netz: Ein großer Kredit war bisher einige hundert
  einzelne Befehle, jetzt ist es einer.

## v4.7 - 2026-11-27

Schönere Lichter bei Nacht, ein Wächter gegen Einfrieren und ein KI-Fehler
am Kartenrand. **Netzwerkversion 11:** Host und Mitspieler brauchen beide
v4.7, mit v4.6 kann man sich nicht mehr verbinden.

- **Licht wie echtes Licht statt „UFOs":** Bisher malte jedes Licht eine
  helle Scheibe mit weißem Kern über das Nachtbild. Jetzt nimmt eine Lampe
  um sich herum die Nacht zurück: Boden und Straße zeigen dort ihre echten
  Farben, warm getönt wie Glühlicht, mit weichem Rand – nie heller als am
  Tag. Die Lampe selbst ist nur noch ein kleiner warmer Punkt.
- **Licht geht nicht mehr durch Häuser und Fahrzeuge:** Laternen, Bahnsteige
  und Scheinwerfer beleuchten nur noch Boden, Straße und Gleise. Ein Haus
  oder eine Tram vor der Lampe bleibt dunkel, und die Lampe ist dahinter
  verdeckt.
- **Fensterlicht am richtigen Haus:** Die Lichter in Hausfenstern saßen oft
  als runde Flecken auf fremden Dächern und Wänden und wechselten mit dem
  Verkehr – sie nahmen ihre Position versehentlich vom zuletzt gezeichneten
  Fahrzeug. Jetzt leuchtet das Erdgeschoss des eigenen Hauses, bei großen
  Gebäuden nur vorne, und nur dieses Haus.
- **Die Lok hat wieder Licht:** Der Scheinwerfer sitzt jetzt vorne an der
  Lok statt an einer unsichtbaren Stelle des Zuges.
- **Wächter gegen Einfrieren:** Im letzten Spiel blieb das Spiel des Hosts
  plötzlich stehen, ohne Absturzmeldung – die Ursache stand nirgends. Jetzt
  merkt ein Wächter, wenn das Spiel 10 Sekunden lang steht, und schreibt
  genau auf, wo es hängt (`HANG-STACK` im Log). Friert es wieder ein: bitte
  das Log beider Spieler schicken.
- **KI las über den Kartenrand:** Alle paar Minuten standen im Log
  Fehlermeldungen „tile out of bounds". Die KI prüfte bei Städten am
  Kartenrand Bauplätze, die halb neben der Karte lagen. Behoben – das ist
  auch der Grund für die neue Netzwerkversion.

## v4.6 - 2026-11-27

Das Hauptquartier bekommt einen echten Preis und Unterhalt.
**Netzwerkversion 10:** Host und Mitspieler brauchen beide v4.6, mit v4.5 kann
man sich nicht mehr verbinden.

- **Fester Preis statt Platzkosten-Glücksspiel:** In v4.5 hing der Preis nur
  daran, wie viel Wald und Hang am Bauplatz war – auf ebenem, freiem Land war
  das Hauptquartier praktisch umsonst. Jetzt hat es einen festen Grundpreis,
  der wie alle Kosten mit den Jahren steigt: um 1900 rund 3.000, Mitte der
  1930er rund 24.000, 1950 rund 55.000. Bäume räumen und Gelände einebnen
  kommen wie bei jedem Bau dazu. Region und Klima spielen keine Rolle.
- **Unterhalt für die hohen Stufen:** Ab Stufe 3 kostet das Hauptquartier
  jeden Monat etwas – Stufe 3 zwei Prozent, Stufe 4 vier Prozent, Stufe 5
  sechs Prozent des aktuellen Grundpreises (Mitte der 1930er also bis rund
  1.450 im Monat). Stufe 1 und 2 sind frei. Der Betrag steht im Firmenfenster
  unter „Details“ und taucht in den Finanzen unter „Sonstiges“ auf.
- **Zur Erinnerung, wie das Aufleveln geht:** automatisch, einmal im Monat,
  nach der Firmenleistung (ab 25/45/65/85 % die nächste Stufe), höchstens eine
  Stufe pro Monat rauf oder runter. Ein neues oder umgezogenes Hauptquartier
  beginnt bei Stufe 1.

## v4.5 - 2026-11-27

Hauptquartier und Hausfenster. **Netzwerkversion 9:** Host und Mitspieler
brauchen beide v4.5, mit v4.0 bis v4.4 kann man sich nicht mehr verbinden.

- **Hauptquartier deutlich teurer:** Es kostet jetzt das Hundertfache des
  Originalpreises, Mitte der 1930er rund 25.000 € statt bisher rund 1.000 €.
  Die Vorteile in seiner Stadt (bis −15 % Baukosten, bis +15 % für Fracht,
  besseres Ansehen, ab Stufe 4 schnelleres Wachstum) bleiben gleich – jetzt
  ist es eine echte Entscheidung, wo man es hinstellt.
- **Erleuchtete Hausfenster:** Nachts leuchten etwa zwei von drei Häusern in
  den Städten warm. Welche Häuser leuchten, bleibt fest, nichts flackert.
  Wie alle Lichter nur mit „Tag und Nacht" (Ansichts-Menü, Auge).
- **Änderungen zum Nachlesen:** In der Spiel-Zip liegt jetzt
  `AENDERUNGEN.txt` mit den Neuerungen aller Versionen.

## v4.4 - 2026-11-27

Signale und Bahnübergänge leuchten. Die Netzwerkversion bleibt 8: v4.4
spielt mit v4.0 bis v4.3 zusammen.

- **Signale** zeigen nachts einen kleinen roten oder grünen Lichtpunkt, je
  nachdem, ob die Strecke frei ist – genau wie das Signal selbst steht. Gut
  zu sehen, wo Züge warten müssen.
- **Bahnübergänge** blinken rot, sobald sich ein Zug nähert und die
  Schranken schließen, die Lichter an den Pfosten abwechselnd.
- Wie alle Lichter nur mit „Tag und Nacht" (Ansichts-Menü, Auge) und nur bei
  Dunkelheit.

## v4.3 - 2026-11-27

Die Fahrzeuge bekommen Licht. Die Netzwerkversion bleibt 8: v4.3 spielt mit
v4.0 bis v4.4 zusammen.

- **Scheinwerfer:** Züge, Busse und Lkw fahren nachts mit einem hellen
  Scheinwerfer an der Spitze.
- **Erleuchtete Wagen:** Personen- und Postwagen haben beleuchtete Fenster –
  Güterwagen bleiben dunkel. So erkennt man nachts auf einen Blick, wo die
  Personenzüge unterwegs sind.
- **Flugzeuge** haben ein weißes Positionslicht.
- Wie alle Lichter nur mit „Tag und Nacht" (Ansichts-Menü, Auge) und nur bei
  Dunkelheit.

## v4.2 - 2026-11-27

Nachts gehen die ersten Lichter an. Die Netzwerkversion bleibt 8: v4.2
spielt mit v4.0 bis v4.4 zusammen.

- **Straßenlaternen** in den Städten leuchten warm, mit einem hellen Punkt
  am Laternenkopf.
- **Bahnhöfe und Haltestellen:** Bahnsteige und Haltestellen haben einen
  weichen Lichtschein über die ganze Länge – man sieht nachts sofort, wo die
  eigenen Stationen sind.
- **Flughäfen** haben weiße Lichtpunkte auf dem Flugfeld, **Häfen** ein
  warmes Licht am Wasser, das **Hauptquartier** erleuchtete Fenster.
- Die Lichter gehen in der Dämmerung an und werden mit der Nacht kräftiger.
  Sie funktionieren nur, wenn „Tag und Nacht" im Ansichts-Menü (Auge)
  eingeschaltet ist.
- Behoben vor dem Release: die erste Fassung stürzte ab, weil das Spiel die
  Landschaft in mehreren Threads gleichzeitig zeichnet.

## v4.1 - 2026-11-27

Das Spiel bekommt Tag und Nacht. Die Netzwerkversion bleibt 8: v4.1 spielt
mit v4.0 bis v4.4 zusammen.

- **Tag und Nacht einschalten:** Oben links auf das Auge (Ansichts-Menü)
  klicken, ganz unten steht „Tag und Nacht". Ein Klick setzt den Haken, ein
  zweiter nimmt ihn wieder weg. Die Einstellung wird gemerkt.
- **So läuft ein Tag:** Ein Zyklus dauert 30 Spieltage. Erst ist es hell,
  dann kommt die Dämmerung, dann eine längere Nacht und das Morgengrauen.
  Die Landschaft wird dabei dunkler und bläulich, Menüs, Fenster und die
  Leisten bleiben hell und lesbar.
- **Im Netzwerkspiel:** Die Tageszeit kommt aus dem Spieldatum, deshalb ist
  bei beiden gleichzeitig Nacht. Jeder schaltet die Anzeige aber für sich:
  Wer sie aus hat, spielt einfach bei Tag weiter. Es ist reine Darstellung
  und kann keine Desyncs verursachen.
- **Länger oder kürzer:** In der `openloco.yml` steht `dayNightCycleDays`
  (Standard 30). Mehr Tage = langsamerer Wechsel.
- Noch ohne Lichter – die kommen in den nächsten Versionen. Bahnhofs- und
  Stadtnamen werden nachts mit abgedunkelt.

## v4.0 - 2026-11-26

- **Bilanz besser lesbar:** Beschriftungen hell, Zahlen schwarz statt blassem
  Grau. Ausgegraute Einträge im Kartenmenü sind jetzt zu erkennen.
- **Eigene Häuser ansehen:** `openloco.exe "Spielstand.SV5" --showcase NAME`
  baut ein Gebäudeobjekt aus dem Objektordner in allen Varianten, Drehungen
  und Farben auf und macht einen Screenshot.
- **Symbole im Kartenmenü:** Chat-Verlauf, Bilanz, Zum Mitspieler springen,
  Zum letzten Ping, Desync-Bericht, Neu synchronisieren und Router-Port haben
  jetzt eigene Symbole im Locomotion-Stil statt nur Text. Der Router-Eintrag
  zeigt eingeschaltet einen Haken.
- **Netzwerkversion 8:** Host und Mitspieler brauchen beide v4.0.
- **Die Desyncs im letzten Spiel lagen nicht an der Internetverbindung.** Vor
  allen sieben ist auf genau einem Rechner eine KI-Firma ausgewichen, weil
  dort jemand mit einem Bauwerkzeug über ihre geplante Strecke gefahren ist.
  Die Vorschau gibt es nur auf diesem Rechner, also wich die KI nur dort aus.
  Vorschauen stören die KI jetzt nicht mehr; echtes Bauen weiterhin, auf
  beiden Rechnern gleich.
- **Flugzeug oder Schiff platzieren** scheiterte manchmal nur beim
  Mitspieler mit „Fahrzeug im Weg", und Flughafen bzw. Hafen blieben dort
  als belegt markiert. Behoben.
- **Liegen gebliebene Bauvorschauen** von Hauptquartier, Haltestellen,
  Bäumen und Mauern werden jetzt aufgeräumt statt nur gemeldet.
- **Aktivitäts-Ticker:** Unten links erscheint kurz, was der Mitspieler
  gekauft oder verkauft hat, am Kredit gedreht oder ob er das Hauptquartier
  gebaut hat.
- **Bilanz pro Spieler:** Neuer Eintrag im Kartenmenü unten rechts. Zeigt
  für dich und den Mitspieler getrennt, was gebaut, abgerissen, gekauft und
  verkauft wurde, und die letzten Aktionen beider.
- **Karten-Ping mit der mittleren Maustaste** (Strg+Klick geht weiter), und
  der Ping ist jetzt in der Welt zu sehen: eine blinkende Stecknadel mit
  Rahmen um die Kachel, gelb für den Ping des Mitspielers.
- **Hauptquartier mit Vorteilen in seiner Stadt:** bis zu −15 % Baukosten
  in der Stadt, bis zu +15 % für Fracht, die an Stationen der Stadt
  abgeliefert wird, besseres Ansehen jeden Monat und ab Stufe 4 schnelleres
  Stadtwachstum. Dafür kostet das Hauptquartier das Vierfache, beginnt bei
  Stufe 1 und steigt mit der Firmenleistung höchstens eine Stufe pro Monat
  (ab 25/45/65/85 % Leistung). Stufe und Vorteile stehen im Firmenfenster
  unter Details. Gilt für Spielerfirmen, die KI spielt wie bisher.
- **Lebensmittel-Marken:** Jede Lebensmittelfabrik gehört jetzt zu einer
  Kette — Lidel, Kaufmann, Aldo, Rewo, Edeca, Netta, Pennie — mit eigenem
  Namen und eigener Farbe. Sie arbeiten alle wie bisher. Bestehende
  Spielstände bekommen die Marken beim Laden.
- **Router-Port öffnen (UPnP):** Neuer Eintrag im Kartenmenü für den Host.
  Nur nötig, wenn ohne VPN direkt über das Internet gespielt wird;
  standardmäßig aus.
- **Fehlermeldungen:** Scheitert eine Aktion des Mitspielers, öffnet sich bei
  dir kein Fehlerfenster mehr, und über eigenen Fehlern steht nicht mehr
  „Dieses Unternehmen kann nicht umbenannt werden", sondern „Aktion nicht
  möglich".
- **Ton als eigene Datei:** `OpenAL32.dll` liegt jetzt neben der
  `OpenLoco.exe` und muss mit kopiert werden. Die Lizenzen der
  mitgelieferten Bibliotheken stehen im Ordner `LIZENZEN`.

## v3.9 - 2026-11-23

- **Netzwerkversion 7:** Host und Mitspieler brauchen beide v3.9. Mit v3.8
  kann man sich nicht mehr verbinden.
- **Karten-Ping:** Strg+Klick auf die Karte markiert eine Stelle für den
  Mitspieler. Er bekommt eine Meldung und kann über das Kartenmenü unten
  rechts („Zum letzten Ping springen") direkt hinspringen.
- **Zum Mitspieler springen:** Neuer Eintrag im Kartenmenü, die Ansicht springt
  dorthin, wo der andere gerade hinschaut.
- **Chat-Verlauf:** Ein Fenster mit den letzten 100 Nachrichten beider
  Spieler, neue Nachricht über „Nachricht schreiben…" und Enter.
- **Desync-Bericht per Knopf:** „Desync-Bericht erstellen" im Kartenmenü packt
  die Logs und die letzten Desync-Spielstände in eine Zip und zeigt sie im
  Explorer. Diese Datei einfach schicken.
- **Abweichungen zwischen den Rechnern werden früher erkannt** und wie bisher
  automatisch durch Neusynchronisieren behoben.
- **Robuster im Internet:** fehlerhafte Netzwerkpakete werden sicher
  verworfen.
- Der Selbsttest räumt keine echten Autosaves mehr weg.
- Rechte: Die Netplay Edition steht ab jetzt unter „Alle Rechte vorbehalten"
  (`RECHTE.txt`). OpenLoco selbst bleibt MIT-lizenziert (`LICENSE.txt`).

## v3.8 - 2026-11-21

- **Viel schnelleres Beitreten und Resynchronisieren.** Die Welt wurde bisher
  auf einen Schlag geschickt, und der größte Teil der Pakete ging unterwegs
  verloren und kam erst nach einer Sekunde nochmal. Jetzt geht sie in einem
  gleichmäßigen Strom. Außerdem schickt der Host nur noch die Mods mit, die
  dem Mitspieler fehlen, statt jedes Mal alle. **Netzwerkversion 6:** Host und
  Mitspieler müssen beide diese Version haben.
- **Mod-Verwaltung.** Im Titelbildschirm gibt es den Knopf „Mods verwalten".
  Er zeigt alle installierten Mods, markiert defekte rot (mit Grund) und
  löscht eine ausgewählte Mod nach Rückfrage. Scheitert ein Beitritt an einer
  Mod, steht sie dort als „beim Beitritt gescheitert", und das Log nennt den
  Grund.
- **Chat kommt an.** Nachrichten des Mitspielers erscheinen jetzt eine halbe
  Minute lang oben in der Bildschirmmitte, mit Hinweiston.
- **Eigene Symbole im Haltestellen-Menü:** Bahnhof, Straßenbahn-Haltestelle,
  Bushaltestelle und LKW-Ladestelle haben jetzt je ein eigenes Bild statt der
  Fahrzeugbilder.
- **Speichern an einem gesperrten Ort** (zum Beispiel direkt nach `C:\`)
  meldet jetzt, dass der Ordner schreibgeschützt ist.
- **Autosaves bleiben erhalten.** Bricht die Verbindung ab und läuft das Spiel
  im Vorspulen allein weiter, wird höchstens alle 5 Minuten automatisch
  gespeichert, statt alle paar Sekunden alte Autosaves wegzuräumen.
- Bauvorschauen ändern nicht mehr den Firmenstatus („baut gerade bei …").
  Das wich zwischen Host und Mitspieler ab.
- Mehr Diagnose für die nächste Fehlersuche: Entscheidungen der KI und ein
  Vergleich der Welt vor und nach jedem Resync stehen im Log.

- **Absturz bei „Nachricht senden" behoben.** Im Zeitleisten-Menü stürzte das
  Spiel sofort ab, wenn der Mitspieler (noch) keine eigene Firma hatte: Das
  Fenster wollte deren Namen anzeigen und griff ins Leere. Jetzt steht dort
  „der andere Spieler". Die Nachricht kommt beim Mitspieler allerdings noch
  nicht sichtbar an, nur im Log.
- **Server-Adresse wird gemerkt.** Beim Beitreten über das Titelmenü steht
  die Adresse vom letzten Mal schon im Feld, man muss sie nicht jedes Mal neu
  eintippen.

## v3.7 - 2026-11-20

**Wichtig: neue Netzwerkversion 5.** Beide Spieler brauchen diese Version, mit
v3.6 (Netz 4) lässt sich nicht mehr zusammen spielen.

- **Fahrplan übernehmen.** Im Fahrplan-Reiter eines Fahrzeugs gibt es unter
  der Auftragsliste den Knopf „Fahrplan übernehmen…". Er zeigt alle eigenen
  Fahrzeuge derselben Art mit Fahrplan, ein Klick ersetzt den eigenen
  Fahrplan durch eine Kopie. Damit muss man eine Route nicht mehr Auftrag für
  Auftrag neu setzen.
- **Fahrzeug ersetzen durch neues Modell.** Im Details-Reiter (Knopf „Neues
  Fahrzeug", Menü) steht „Ersetzen durch neues Modell…". Man wählt das neue
  Modell, und mit einem Klick wird es gekauft, bekommt Fahrplan und Farbe des
  alten, das alte wird verkauft. Wie beim Verkaufen muss das alte dafür
  stehen (anhalten oder an der Haltestelle erwischen). Busse, LKW und
  Straßenbahnen stehen danach genau dort, wo das alte stand, und fahren los. Schiffe und Flugzeuge
  setzt man wie nach jedem Kauf an Hafen oder Flughafen. Für Züge gibt es das
  nicht, dort tauscht man Lok und Wagen einzeln, der Fahrplan bleibt dabei.
- **Schiffe finden ihren Weg.** Bisher schaute ein Schiff nur 7 Felder voraus
  und fuhr immer in Richtung Ziel. Lag eine Landzunge dazwischen oder musste
  es erst durch eine Engstelle, drehte es endlos Kreise. Jetzt sucht es über
  das ganze zusammenhängende Wasser und fährt außen herum. Kann ein Schiff
  einen Hafen gar nicht erreichen (anderes Gewässer oder andere Wasserhöhe,
  z.B. nach „Wasser anheben"), kommt eine Meldung „… findet keinen Wasserweg
  nach …" statt stiller Kreisfahrt. Weil das die Simulation ändert, gibt es
  die neue Netzwerkversion 5.
- **Eigene Züge (Mods) in Karriere und Szenarien.** In der Szenario-Auswahl
  gibt es unten den Haken „Eigene Züge (Mods) verwenden". Ist er gesetzt,
  kommen alle installierten Mod-Fahrzeuge beim Start ins Szenario und
  erscheinen in ihrem Baujahr wie die Originale. Ohne Haken spielt man das
  Szenario original. Mit „Züge importieren…" daneben wählt man `.DAT`-Dateien
  aus, sie landen im Mod-Ordner.
- **Der Mitspieler braucht die Mods nicht.** Beim Beitritt schickt der Host
  seine Mods mit der Welt mit, das Spiel des Mitspielers installiert sie
  selbst. Im Netzwerkspiel ist die Objektauswahl im Cheat-Menü gesperrt, weil
  sie nur auf einer Seite gewirkt und sofort einen Desync erzeugt hätte.
- **Städtenamen auch für Szenarien.** In der Szenario-Auswahl lassen sich die
  Städte eines Szenarios beim Start umbenennen, z.B. mit der NRW-Liste oder
  einer eigenen Liste. „Wie im Szenario" lässt die Namen, wie sie sind.
- **Haltestellen-Knopf klappt wie die anderen Knöpfe ein Menü auf** (Bahnhof,
  Tram, Bus, LKW) und öffnet sich auch, wenn man mit offenem Menü über die
  Leiste fährt. Vorher öffnete er ein eigenes Fenster und nur per Klick.

## v3.6 - 2026-11-20

- **Neues Symbol für den Haltestellen-Knopf.** Oben rechts in der Leiste steht
  jetzt ein gelbes Haltestellenschild mit grünem „H" an einem Mast, daneben
  ein grüner Bus. Vorher war dort eine verkleinerte Haltestelle aus dem Spiel
  zu sehen, die man nicht als „Haltestelle bauen" erkannt hat.

## v3.5 - 2026-11-20

**Wichtig: neue Netzwerkversion 4.** Beide Spieler brauchen diese Version.
v3.4 und älter können sich nicht mehr verbinden. Im Titelbildschirm steht
jetzt „Multiplayer v3.5 (Netz 4)": Die Zahl in Klammern muss bei beiden gleich
sein. Die Versionsnummer selbst zählt nur noch die Releases und springt
deswegen nicht auf 4.0.

**Für Mitspieler**

- **Bahnhof oder Haltestelle bauen, neu gemacht.** Der Knopf oben rechts
  öffnet jetzt ein kleines Fenster mit vier Bildern: Bahnhof,
  Tram-Haltestelle, Bushaltestelle, LKW-Ladestelle. Ein Klick öffnet das
  Baufenster direkt mit genau dieser Haltestelle. Arten, die es im aktuellen
  Spieljahr noch nicht gibt, sind ausgegraut. Vorher erschien ein Menü mit
  Straßen- und Gleisarten, das war verwirrend.
- **Echte Städtenamen für neue Karten.** Im Szenario-Editor gibt es beim
  Erzeugen der Landschaft im Reiter *Städte* die Auswahl „Städtenamen":
  zufällig erzeugt (wie bisher), „Deutschland – Nordrhein-Westfalen",
  „Deutschland – Großstädte" oder eine eigene Liste. Über „Städteliste
  importieren…" lässt sich eine JSON- oder Textdatei mit beliebigen Städten
  laden (Aufbau siehe LIESMICH.txt). Der Mitspieler braucht die Datei nicht,
  die Namen stecken im Spielstand.
- **„Songs importieren…" auch unter Optionen → Audio**, also auch im
  Titelbildschirm. Bisher gab es den Knopf nur im Musik-Fenster des
  Lautsprecher-Menüs.
- **Zeitungsmeldung, wenn der Mitspieler geht.** Verlässt der Mitspieler das
  Spiel, erscheint beim Host ein Zeitungsartikel mit seinem Firmengesicht.
  Reißt die Verbindung ab, heißt es „Verbindung abgerissen!". Vorher stand das
  nur im Log.
- **Song-Import warf im Vollbild auf den Desktop.** Das Auswahlfenster
  verschwand zusammen mit dem minimierten Spiel, und das Spiel hing. Jetzt
  erscheint der Dialog als eigenes Fenster, danach kommt das Spiel von selbst
  zurück. Das Spiel läuft währenddessen weiter, auch im Netzwerkspiel, und ein
  zweiter Import ist gesperrt, bis der erste fertig ist. Beim Städtelisten-Import
  war es derselbe Fehler, auch der ist behoben.

**Fehlerbehebungen im Netzwerkspiel**

- **Desync beim Kauf mit Kostenwarnung behoben.** Blieb die Rückfrage „Große
  Ausgabe" länger offen, lag der Mitspieler über 240 Ticks zurück. In dieser
  Lage führte der Host den Befehl am Ende eines Ticks aus, der Mitspieler aber
  am Anfang desselben Ticks, also einen ganzen Spieltick früher. Das Ergebnis
  war der Desync um 02:54 im dritten Spiel. Befehle laufen jetzt auf beiden
  Seiten immer am Ende eines Ticks. Deshalb gilt Netzwerkversion 4.
- **Nach rund 55 Minuten fror der Mitspieler 50 Sekunden ein und verlor
  Befehle.** Die Paketnummern laufen nach 65 536 Paketen über. Die
  Doppelt-Erkennung (aus dem Original-OpenLoco) hielt danach rund 1 000
  frische Pakete für Wiederholungen, bestätigte sie und warf sie weg. Das war
  der Hänger um 03:05, den nur der manuelle Sync gelöst hat. Behoben; der
  Selbsttest läuft jetzt jedes Mal über diesen Überlauf.

## v3.4 - 2026-11-20

**Für Mitspieler**

- **Eigener Knopf für Bahnhöfe und Haltestellen** oben rechts in der Leiste
  (neben Straße/Hafen). Er öffnet ein Menü mit allen Gleis-, Straßen- und
  Tramarten, für die es gerade einen Bahnhof oder eine Haltestelle gibt. Die
  Auswahl öffnet das Bau-Fenster direkt auf dem Bahnhofs-/Haltestellen-Reiter.
- **Songs importieren:** Im Musik-Fenster (Lautsprecher-Menü → Musik) gibt es
  den Knopf „Songs importieren…“. Er öffnet den normalen Windows-Dialog
  (mehrere Dateien auf einmal). MP3, WAV, M4A, WMA, FLAC werden automatisch
  umgewandelt und laufen sofort mit. Den Ordner von Hand zu befüllen geht
  weiterhin.
- **Fahrzeugliste aktualisiert sich sofort:** Ein neu gekaufter Bus erschien
  erst nach Schließen und Wiederöffnen der Liste oder einem Reiterwechsel (auch
  im Original-OpenLoco so; im Mehrspieler fiel es auf, weil der Kauf eine
  Rundreise später ankommt).
- **Beenden, Speichern und Laden funktionieren im Mehrspieler.** Bisher hing
  das Spiel beim Verlassen (Host: endlose Ladeanimation, nur Alt+F4 half;
  Client kam über „Beenden“ nicht mehr heraus), und „Spiel speichern“ tat
  nichts außer alle Fenster zu schließen. Ursache: dafür lief noch das
  Mehrspieler-Protokoll des Original-Locomotion (Befehle 72/69/70), das
  OpenLoco nie umgesetzt hat. Außerdem wurde „Beenden“ des Hosts an den Client
  weitergereicht und schickte ihn in den Titelbildschirm, ohne die Verbindung
  zu trennen. Jetzt gilt: Speichern speichert lokal (jeder seine eigene Kopie
  derselben Welt). Wer beendet, lädt oder zum Titel geht, meldet sich beim
  Mitspieler ab (`SYS BYE`) und trennt die Verbindung. Verlässt der Host das
  Spiel, bekommt der Client die Meldung „Der andere Spieler hat das Spiel
  verlassen“ und kann offline weiterschauen oder speichern. Verlässt der
  Client das Spiel, spielt der Host sofort allein weiter, statt 15 s auf ihn zu
  warten.
- **Absturz beim Umsortieren von Fahrplänen behoben** (Client, 20.11.,
  nach „Auftrag nach oben“). Zwei Fehler zusammen: Die Kartenbeschriftungen der
  Fahrplannummern wurden nach Hoch/Runter/Umkehren nicht verworfen, weil sich
  dabei die Tabellenlänge nicht ändert. Und die Stack-Diagnose (`THROW-STACK`)
  war nicht threadsicher: Warfen mehrere Zeichen-Threads gleichzeitig, brachte
  sie das Spiel um, obwohl die Ausnahme selbst harmlos abgefangen wurde.
- **Musik- und Desync-Ordner landen wieder unter `%AppData%\OpenLoco`.**
  Abgeleitet waren sie vom zuletzt benutzten Speicherordner; bei einem
  Mitspieler wurde daraus `C:\Users\music` (Zugriff verweigert, Fehler beim
  Start) und `C:\Users\Default\desync`.
- Nebenbei (Fehler im Original): „Speichern“ in der Rückfrage vor dem
  Beenden öffnete danach immer den Laden-Dialog, statt das Spiel zu beenden.

## v3.3 - 2026-11-19

**Für Mitspieler**

- **Eigene Hintergrundmusik:** WAV-Dateien in `%AppData%\OpenLoco\music`
  ablegen (der Ordner entsteht beim ersten Start) — sie laufen zusammen mit der
  Originalmusik, in jeder Epoche. Der Dateiname ist der Titel. MP3 vorher in
  WAV umwandeln (z.B. mit Audacity: Exportieren → WAV, 16 Bit).
- **Ausgaben-Warnung:** Kostet etwas allein 30 000 oder mehr, oder würden
  deine Ausgaben in diesem Spielmonat 50 000 erreichen, fragt das Spiel nach —
  ihr zahlt beide aus derselben Kasse. Grenzen in `openloco.yml`
  (`mpExpenseWarningSingle`, `mpExpenseWarningMonthly`, 0 = aus).
- **Desyncs werden sofort erkannt und selbst behoben:** statt nach über einer
  Minute nach etwa einer Sekunde; danach holt sich das Spiel des Mitspielers
  von selbst die Welt neu (ein, zwei Sekunden Pause). Abschaltbar mit
  `mpAutoResync: false`.
- **Ein fehlerhaftes Fenster beendet nicht mehr das Spiel**, es wird nur
  geschlossen. Genau so endete das erste Internet-Spiel.
- **Rückfragen trennen die Verbindung nicht mehr**, auch wenn man länger
  überlegt (vorher nach 15 s).
- **Tastenkürzel im Bau-Fenster:** `Entf` entfernt das Stück an der aktuellen
  Position, `Einfg` baut es.
- **Spielernamen:** Name aus den Optionen („bevorzugter Besitzername"), sonst
  der Windows-Benutzername.
- **Weniger Festplattenlast:** im Mehrspieler automatisch speichern alle 5
  Minuten Echtzeit statt jeden Spielmonat (beim Vorspulen alle paar Sekunden).

**Für die Weiterentwicklung**

- Desync-Prüfung gegen eine Zufalls-Historie, Desync-Schnappschuss beider
  Seiten am selben Tick (`save\desync\`), Auto-Resync — `Network/DesyncGuard`.
- Selbsttest: neue Fälle „Wagen verkaufen, während der Host das Zugfenster
  offen hat" und „absichtlicher Desync" (prüft Erkennung, Schnappschuss und
  Auto-Resync von Anfang bis Ende).
- Behoben, gefunden durch den absichtlichen Desync: der Host blieb stehen, wenn
  die Antwort auf eine Chat-Steuernachricht selbst eine Nachricht sendete
  (Sperre doppelt genommen, `NetworkServer::sendChatMessages`).
- Während eines Resyncs schickt der Client keine Pongs aus seiner alten Welt
  mehr (der Host meldete denselben Desync sonst ein zweites Mal).
- `Utility::nullTerminatedView` gab nach dem Nullzeichen trotzdem die volle
  Feldlänge zurück (Fehler im Original) — Spielernamen im Log endeten auf 27
  Nullzeichen.
- Ein Desync gilt bis zum Resync als offen, auch wenn der Zufall später wieder
  passt — der Zufallsgenerator kann nach einem Desync wieder „einrasten",
  obwohl die Welten verschieden bleiben.
- Logs: `NET-DIAG` alle 10 s statt jede Sekunde, `MEM-DEBUG` einmal pro Minute.
- Karten-Ping und weitere Ideen für v4.0 in MULTIPLAYER-STAND.md gesammelt.

- **Wer hat was gemacht:** `CMD-EXEC` nennt jetzt den Befehl im Klartext
  (`name=vehicleSell`) und im Host-Log den Auslöser (`by=host` /
  `by=client#1`). Ohne Protokolländerung, der Server merkt sich den Absender.
- **Absturz beim Speichern behoben:** Konnte ein Spielstand nicht geschrieben
  werden (z.B. Ordner ohne Schreibrechte), beendete das das Spiel. Jetzt kommt
  die vorgesehene Meldung „Speichern fehlgeschlagen" (`S5.cpp`). Im ersten
  Internet-Spiel beim Mitspieler passiert.
- **Absturzdiagnose für Mitspieler.** Erstes Internet-Spiel (v3.2, 19.11.):
  Der **Host** stürzte nach längerem Spiel mit „Malformed vehicle. Incorrect
  subType!" ab, zwei Sekunden nachdem der Client vier Fahrzeuge verkauft hatte;
  das Fehlerfenster hielt den Host an, der Client lief in den Timeout. Bis dahin
  493 Befehle, beide Seiten identisch. Die Ausnahme wurde erst oben
  in `main` gefangen — dort ist der Stack weg, das Log konnte also nicht sagen,
  wo es passierte. Neu: `THROW-STACK` hält den Stack im Moment des Werfens
  fest, jede Stackzeile trägt `[exe+0x…]`, und die pdb liegt jetzt in der
  Spiel-Zip, damit auch beim Mitspieler Funktionsnamen im Log stehen.
  Die Ursache selbst ist noch offen (siehe MULTIPLAYER-STAND.md, Offen).

## v3.2 - 2026-11-19

- **Einfachere Einrichtung:** Der Mehrspieler ist jetzt ab Werk eingeschaltet
  (`network: enabled` Standard `true`, `Config.h/.cpp`). Bisher musste jeder
  neue Mitspieler erst `openloco.yml` von Hand bearbeiten oder die Vorlage
  kopieren, sonst fehlte der Mehrspieler-Knopf. Jetzt: entpacken, starten,
  beim ersten Mal den Locomotion-Ordner auswählen (falls er nicht selbst
  gefunden wird) — fertig. `LIESMICH.txt` entsprechend gekürzt.

- `LIESMICH.txt`: Überschrift nannte noch „Mehrspieler-Testbuild 1.0" und
  passte damit nicht zu den Versionsnummern v3.x. Verweist jetzt auf die
  Anzeige im Titelbildschirm.

## v3.1 - 2026-11-19

Erstes veröffentlichtes Release mit Versionsnummer.

**Für Mitspieler**

- Versionsnummer im Titelbildschirm unten links („Multiplayer v3.x"). Alle
  Mitspieler sollten dieselbe Version nutzen; gleiche erste Zahl ist
  mindestens nötig, sonst lehnt der Server die Verbindung ab.
- Behoben: ein Desync beim Signalbau. Zeigte ein Spieler mit dem
  Signalwerkzeug auf die freie Seite eines Gleises, das auf der anderen Seite
  schon ein Signal hatte, und baute der andere Spieler genau dort ein Signal,
  kostete es auf beiden Rechnern unterschiedlich viel — die Spiele liefen
  auseinander. Verwaiste Signal-Vorschauen werden jetzt in jedem Fall
  entfernt.
- Behoben: `openloco.exe host <Spielstand>` über die Kommandozeile lud
  anschließend die Karte des Titelbildschirms über das gewählte Spiel und
  hostete die. Fehler im Original-OpenLoco; den Server aus dem Spielmenü zu
  öffnen war nicht betroffen.

**Für die Weiterentwicklung**

- Selbsttest (`--selftest`, `selbsttest.ps1`): startet Host und Client ohne
  Mitspieler, spielt vergessene Signal-Vorschauen, Signalbau von beiden Seiten
  und die Vorschau neben einem echten Signal durch, speichert beide Welten am
  selben Tick und vergleicht sie. Alle Desync-Funde dieses Releases kamen aus
  diesem Test.
- Chatnachrichten kamen mit angehängtem Nullterminator an (über den Server
  sogar mit zweien); jeder Textvergleich schlug fehl. `Packet.h` schneidet
  jetzt am ersten `'\0'` ab. Protokoll unverändert.
- Bestätigt: die Entfernung verwaister Signal-Vorschauen (Stand 20.09.) wirkt
  auf beiden Seiten.
- Weltvergleich: `Company::updateCounter`, Wasserwellen und `unkRng` sind
  nachweislich lokal und werden ausgeblendet (Begründung in
  MULTIPLAYER-STAND.md, Abschnitt Selbsttest).
- Releases über `release.ps1` nach GitHub (privat), mit Versionsnummer,
  Tag, Release-Notizen aus diesem Changelog und pdb als eigenem Download.

## 2026-11-18

- Neu gebaut (Release / x64, 22:36) und `gitlab\build` aufgefrischt; die
  Binary enthält jetzt die Signal-Geister-Entfernung. Testlauf Einsteigerkarte
  ohne KI: 143 Befehle, Befehlsströme beider Seiten identisch, kein Desync.
  Der neue Signalpfad lief dabei nie, weil kein Signal-Geist liegenblieb —
  Punkt 1 bleibt offen, Erfolgskriterium in MULTIPLAYER-STAND.md
  präzisiert. Alte Binary gesichert unter `C:\OL\backup\gitlab-build-2026-09-20`.
- Undokumentierte Log-Marker nachgetragen (`MEM-DEBUG`, `CLIENT-STATE`,
  `Step 1…5`), `NetworkBase.cpp` in die Dateiliste. Grund: der Marker
  `MEM-DEBUG` stammt aus einer Speicherleck-Suche vom Mai, die nirgends
  festgehalten war.
- Projektunterlagen angelegt: `gitlab\MULTIPLAYER-STAND.md` als Arbeitsstand,
  dazu dieser Änderungsverlauf und `gitlab\README.md`. Im Projektstamm
  `CLAUDE.md` mit den Arbeitsregeln, damit die Dokumentation bei jeder
  Codeänderung mitgeführt wird statt hinterherzulaufen.

## 2026-09-20

- Absturz beim Sortieren der Fahrzeugliste behoben
  (`Ui\Windows\VehicleList.cpp`). Die Liste sortiert sich jedes Bild neu, wird
  aber nur bei Reiter- oder Filterwechsel neu gefüllt; ein verschwundener Zug
  hinterließ eine Zeile, die ins Leere zeigte. Über den neuen Stacktrace
  gefunden. Dieselbe Stelle zusätzlich in `Ui\Windows\StationWindow.cpp`, dort
  sogar garantiert fehlerhaft, weil `removeTrainFromList` absichtlich
  `EntityId::null` in eine Zeile schreibt.
- Fehlende Null-Prüfungen in `GameCommands\Vehicles\VehicleRearrange.cpp`.
  Einziger Fahrzeugbefehl ohne solche Prüfung; Absturz beim schnellen
  Umhängen mehrerer Wagen, weil im Mehrspieler zwischen Ablegen und Wirkung
  eine Rundreise liegt.
- Crash-Diagnose eingebaut (`OpenLoco.cpp`): Ausnahmefilter und
  Terminate-Handler schreiben Funktion und Quellzeile als `CRASH-STACK` ins
  Log, aufgelöst über die `OpenLoco.pdb`. Davor endeten vier Abstürze ohne
  jede Spur.
- Signal-Geister werden über den echten Entfernen-Befehl beseitigt statt aus
  dem Kachel-Array gerissen (`Map\TileManager.cpp`). Direktes Löschen hatte
  bei Haltestellen zuvor selbst einen Desync erzeugt, weil das Element unter
  sich Spuren hinterlässt. **Noch nicht gebaut und nicht getestet.**
- Fahrplan-Beschriftungen: Absturz beim Hinzufügen von Fahrplaneinträgen
  behoben. Die Kartenbeschriftungen merken sich rohe Offsets in die globale
  Fahrplantabelle; im Mehrspieler beschreiben sie die Tabelle von vor dem
  Befehl. Verworfen werden sie jetzt, sobald ein replizierter Befehl die
  Tabellenlänge ändert; der Zeichencode ist zusätzlich abgesichert.
- Startguthaben im Mehrspieler auf das Anderthalbfache, als Geschenk ohne
  zusätzlichen Kredit (`World\CompanyManager.cpp`, `Network\Network.cpp`).
- Resync-Knopf: rote DESYNC-Anzeige anklicken oder Karten-/Chat-Menü. Nutzt
  die Beitritts-Maschinerie erneut. Netzwerkversion auf 3.
- Diagnose erweitert: `CMD-MISMATCH` meldet eine Abweichung beim auslösenden
  Befehl statt erst beim nächsten Würfelwurf; `CMD-EXEC` führt Geld, Kredit,
  Elementanzahl und bei Fehlschlag die Fehlertext-Nummer mit.
- KI läuft auf beiden Instanzen innerhalb eines `WorldSimulationScope`.
  Upstream ließ nur den Host denken, aber `aiThink` zieht aus dem gemeinsamen
  Zufallsgenerator — der lief damit sofort auseinander.
- Menütext „Multiplayer Mode" statt „Single Player Mode", eigener String 2439.
