<div align="center">

# OpenLoco Netplay Edition

**Locomotion zu zweit: online in derselben Welt, mit einer gemeinsamen Firma.**

https://github.com/user-attachments/assets/5ab1aa7f-13fa-4612-b497-794be6afe8d0

**[Trailer in voller Auflösung](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-/releases/download/v5.0/OpenLoco-5.0-Trailer.mp4)** ·
**[Version aussuchen und herunterladen](#version-aussuchen)** ·
[Was ist neu? (Englisch)](CHANGELOG.md) ·
[Losspielen](#herunterladen-und-losspielen) ·
[English](README.md)

</div>

Die OpenLoco Netplay Edition ist [OpenLoco](https://github.com/OpenLoco/OpenLoco) mit einem
Mehrspielermodus für zwei Spieler und einer Reihe von Werkzeugen, die beim gemeinsamen Spielen
entstanden sind. Dazu kommen Tag und Nacht, Wetter und, wer mag, eine neu gezeichnete
Grafik. Ihr spielt zusammen in derselben Welt, mit einer gemeinsamen Firma und einer
gemeinsamen Kasse. Das Spielgefühl ist das von Locomotion geblieben.

## Version aussuchen

| | **Netplay Edition 5.1** | **Nur Mehrspieler 1.1** |
|---|:---:|:---:|
| **Richtig für dich, wenn** | du auch die Extras willst | du Locomotion wie früher willst, nur zu zweit |
| Zwei Spieler, eine Firma, Chat, Markierungen | ✓ | ✓ |
| Tag und Nacht, Wetter | ✓ | |
| Routen-Manager, Suche, Fahrzeuge erneuern | ✓ | |
| HD-Grafik zum Einschalten | ✓ | |
| **Herunterladen** | **[Version 5.1](../../releases/latest)** (103 MB) | **[Version 1.1](../../releases/tag/v1.1)** (13 MB) |
| Seite und Quellcode | diese Seite (Zweig `main`) | [Zweig `multiplayer-only`](../../tree/multiplayer-only) |

Unsicher? Nimm die Netplay Edition. Sie startet mit der alten Grafik, und die Extras drängen sich nicht auf. Ihr
braucht beide dieselbe Version, die zwei können nicht miteinander spielen.

## Zu zweit spielen

![Zwei Bildschirme nebeneinander: Der Host baut das Gleis von links, der Mitspieler von rechts, in der Mitte treffen sie sich, und der erste Zug fährt auf beiden Bildschirmen über die neue Strecke](docs/images/build-together.webp)

*Links der Host, rechts der Mitspieler. Beide bauen aufeinander zu, und jedes Stück erscheint bei
beiden im selben Moment. Die Kosten gehen von derselben Kasse ab.*

Im Mehrspielermodus baut ihr beide gleichzeitig. Einer zieht die Strecke zum Bergwerk,
während der andere in der Stadt Busse einsetzt oder die Fahrpläne aufräumt. Niemand muss
etwas freigeben, und jede Ausgabe geht von derselben Kasse ab. Damit trotzdem keiner den
Überblick verliert, steht kurz unten links im Bild, was der andere gerade gekauft oder
verkauft hat, und die Bilanz pro Spieler zeigt, wer wie viel ausgegeben hat.

- Eine gemeinsame Firma mit einer gemeinsamen Kasse
- Gleichzeitiges Bauen und Verwalten der Spielwelt
- Gemeinsames Vorspulen, ohne dass einer davonläuft
- Chat mit Nachrichtenverlauf
- Karten-Pings und ein Knopf, der zum Mitspieler springt
- Bilanz pro Spieler und ein kurzer Hinweis, wenn eine große Ausgabe ansteht
- Automatische Erkennung und Behebung von Desynchronisierungen
- Automatisches Speichern während des Netzwerkspiels
- Eine Meldung, wenn die Verbindung abbricht oder einer das Spiel verlässt

![Das Fenster „Bilanz pro Spieler“ mit den Ausgaben beider Spieler und den letzten Aktivitäten](docs/images/balance-de.png)

### Chat und Ping

Eine Nachricht schreibt ihr mit **F1** oder über das Kartenmenü unten rechts in der
Zeitleiste. Sie erscheint beim anderen eine halbe Minute lang oben in der Bildmitte, und der
Chat-Verlauf hebt die letzten Nachrichten auf.

![Das Eingabefeld für eine Chat-Nachricht](docs/images/chat-de.png)

Wenn ihr etwas zeigen wollt, klickt mit der **mittleren Maustaste** auf die Karte (oder
**Strg + Linksklick**). Die Stelle bekommt bei beiden eine Stecknadel, gelb für den Ping des
Mitspielers und weiß für den eigenen. Mit „Zum letzten Ping springen“ fährt die Kamera direkt
dorthin, und „Zum Mitspieler springen“ zeigt dir, wo der andere gerade hinschaut.

<img src="docs/images/ping-de.png" width="480" alt="Ein Karten-Ping beim Mitspieler: die gelbe Stecknadel am Gleis und der Hinweis oben">

## Neu seit Version 5.0

### Stabiler zu zweit

- **Gleiche Regeln für beide:** Pannen, KI-Firmen, Stadtwachstum und weitere Spielregeln gibt jetzt der
  Host vor. Bisher genügte ein Häkchen Unterschied in den Optionen, und die Welten liefen auseinander.
- **Weniger Desyncs mit KI-Firmen (5.1):** Wer beim Bauen über die geplante Strecke einer KI-Firma kam, konnte
  damit die beiden Welten auseinanderbringen. Das ist behoben.
- **Schlechte Leitung:** Verlorene oder vertauschte Pakete lassen den Beitritt nicht mehr abstürzen.

### Aus Tag wird Nacht

![Dieselbe Stadt vom Nachmittag bis in die Nacht: Das Licht wird golden, dann blau, und die Fenster gehen nach und nach an](docs/images/day-night.webp)

Abends wird das Licht golden, dann gehen in Häusern, Zügen und Bussen die Fenster einzeln an.
Scheinwerfer leuchten auf die Strecke, Laternen spiegeln sich im Wasser, Flugzeuge blinken, und
am Morgen wird das Licht rosa, bevor der Tag beginnt.

### Regen und Schnee

![Dieselbe Raffinerie am Tag, bei Nacht und im Winter](docs/images/refinery-day-night-winter.jpg)

Regen macht die Straßen nass, und man hört ihn. Schnee bleibt auf Dächern, Bäumen und Feldern
liegen und taut im Frühling wieder. Beide Spieler sehen dasselbe Wetter.

### Wer mag: alles neu gezeichnet, doppelt so fein

165 Fahrzeuge, 76 Gebäude, 39 Bäume und 22 Industrien, dazu Brücken, Bahnhöfe, Flughäfen, Häfen,
Straßen und der Boden. Auch alte Spielstände lassen sich damit spielen. Das Aussehen habe ich zusammen mit der KI
[entworfen](#wie-es-entstanden-ist).

| | | |
|:---:|:---:|:---:|
| ![Eine Ölplattform mit Bohrtürmen und Kränen](docs/images/hd-oil-platform.webp) | ![Ein Hafen mit einem Luftkissenboot](docs/images/hd-harbour.webp) | ![Ein Zug in Firmenfarben auf einem Viadukt](docs/images/hd-viaduct.webp) |
| Ölplattform | Hafen | Viadukt |
| ![Zwei Windmühlen aus Stein](docs/images/hd-windmills.webp) | ![Ein Stahlwerk mit Hochöfen](docs/images/hd-steelworks.webp) | ![Backsteinhäuser neben einer Brauerei](docs/images/hd-old-town.webp) |
| Windmühlen | Stahlwerk | Altstadt |

Das Spiel startet mit der alten Grafik, die neue ist schon dabei. In den Optionen wechselt ihr
jederzeit zwischen „Original“ und „HD“, und jeder Spieler entscheidet das für sich.

### Weniger klicken, mehr bauen

![Der Routen-Manager: alle Busse mit Fahrplan und Gewinn in einer Liste](docs/images/route-manager.webp)

- **Suche mit Strg+F:** Städte, Haltestellen, Industrien und eigene Fahrzeuge finden und hinspringen.
- **Gewinn je Linie:** Der Routen-Manager fasst Fahrzeuge mit denselben Halten zusammen.
- **Haltestellen je Stadt:** Alle in einer Liste, mehrere auf einmal abreißen.
- **Kinomodus mit F11:** Die Leisten verschwinden, und die Kamera fährt mit einem Fahrzeug mit.

## Was sonst noch dazugekommen ist

Neben dem Mehrspieler haben wir das Spiel an den Stellen erweitert, die uns beim
gemeinsamen Spielen gefehlt haben:

- **Routen-Manager:** Alle Fahrzeuge einer Art mit ihren Fahrplänen auf einen Blick. Routen
  lassen sich gesammelt löschen oder von einem Fahrzeug auf viele übertragen.
- **Fahrzeuge erneuern:** Ein Fahrzeug durch ein neueres Modell ersetzen und dabei Fahrplan
  und Farbe behalten, einen Fahrplan von einem anderen Fahrzeug übernehmen oder ein
  Fahrzeug ohne Route klonen.
- **Hauptquartier mit Vorteilen:** Fünf Stufen, die in seiner Stadt das Bauen günstiger
  machen, mehr für Fracht bringen und ab Stufe 4 die Stadt schneller wachsen lassen. Dafür
  kostet es Geld und Unterhalt.
- **Kredit per Betrag:** Aufnehmen und tilgen mit einem eingetippten Betrag, und das Spiel
  zeigt, wie viel die Bank höchstens gibt.
- **Eigene Musik und echte Städtenamen:** Songs direkt im Spiel importieren, und Städte nach
  einer Liste benennen, etwa nach Orten aus Nordrhein-Westfalen oder einer eigenen Datei.
- **Kleinigkeiten:** Ein eigener Knopf für Bahnhöfe und Haltestellen, Karte mit W A S D
  bewegen, Router-Port per UPnP öffnen und Lebensmittelfabriken als Ketten mit eigenem Namen.

## Wie das unter der Haube funktioniert

Beide Rechner berechnen die komplette Spielwelt selbst. Über das Netz gehen nur die Aktionen
der Spieler, also zum Beispiel „baue hier ein Gleis“ oder „kaufe diese Lok“. Beide Seiten
führen dieselben Aktionen im selben Moment aus und kommen so zum selben Ergebnis.

Weichen die beiden Welten trotzdem einmal voneinander ab, merkt das Spiel das nach etwa einer
Sekunde. Neben dem Datum erscheint dann ein rotes „DESYNC“, und der Mitspieler holt sich
automatisch eine frische Kopie der Welt vom Host. Nach einer kurzen Pause geht es weiter.

## Herunterladen und losspielen

Die fertigen Builds für Windows 10 und 11 (64 Bit) liegen unter [**Releases**](../../releases).
Beide Spieler brauchen **dieselbe Version**. Welche ihr habt, steht unten links im
Titelbildschirm. Das Spiel startet auf Englisch, Deutsch stellt ihr in den Optionen ein.

Dazu braucht jeder die Originaldaten von *Chris Sawyer's Locomotion*, zum Beispiel von
[Steam](https://store.steampowered.com/app/356430/) oder
[GOG](https://www.gog.com/game/chris_sawyers_locomotion). Locomotion muss nur installiert
sein, gestartet wird es nie. OpenLoco holt sich daraus Klänge, Karten und alles, was nicht neu gezeichnet ist.

Die ausführliche Anleitung zu allen Funktionen, zur Verbindung und zur Fehlersuche liegt
jedem Download als `LIESMICH.txt` bei. Die Kurzfassung:

**1. Entpacken und starten.** Die Zip mit „Alle extrahieren“ entpacken und `OpenLoco.exe`
starten. Beim ersten Start fragt das Spiel nach dem Ordner, in dem Locomotion installiert ist.

![Der Titelbildschirm mit der Version unten links und dem Knopf für den Mehrspieler-Modus unter den vier Symbolen, hier auf Englisch](docs/images/title-screen.png)

**2. Verbindung vorbereiten.** Der Host braucht eine Adresse, unter der der Mitspieler ihn
erreicht. Am einfachsten ist ein gemeinsames VPN wie [Radmin VPN](https://www.radmin-vpn.com/):
beide treten demselben Netzwerk bei, und der Host gibt seine Radmin-Adresse weiter. Ohne VPN
braucht der Host den **UDP-Port 11754** offen und nennt dem Mitspieler seine öffentliche
IPv4-Adresse. Den Port kann das Spiel per UPnP selbst im Router öffnen (Kartenmenü unten
rechts, „Router-Port öffnen“), wenn der Router das erlaubt.

**3. Host: Server starten.** Ein Spiel starten oder einen Spielstand laden, dann oben links auf
das Disketten-Symbol klicken und **„Starte Server“** wählen. Fragt die Windows-Firewall nach,
den Zugriff erlauben. Am besten startet der Host den Server, bevor gebaut wird: Dann bekommt
die gemeinsame Firma das anderthalbfache Startguthaben.

![Das Disketten-Menü mit „Starte Server“](docs/images/start-server-de.png)

**4. Mitspieler: beitreten.** Im Titelbildschirm auf **„Mehrspieler-Modus“** klicken, die
Adresse des Hosts eingeben und mit Enter bestätigen. Nach ein paar Sekunden ist die Welt
geladen, und ihr spielt zusammen.

Wer lieber mit der Kommandozeile arbeitet:

```
OpenLoco.exe host "C:\Pfad\zum\Spielstand.SV5"
OpenLoco.exe join 26.123.45.67
```

## Wie es entstanden ist

Moin, ich bin Alexander und seit Jahren großer Locomotion-Fan. Ein stabiler Mehrspieler steht
bei OpenLoco schon lange auf der Wunschliste, und im Code steckte bereits ein erster,
experimenteller Netzwerkteil. Zum Spielen reichte der aber nicht,
weil die beiden Welten nach kurzer Zeit auseinanderliefen. Nach rund zwei Jahren Warten habe
ich es selbst angefangen.

Ganz ehrlich: Mit meinen eigenen Programmierkenntnissen bin ich nicht weit gekommen. Fertig
gebaut habe ich es zusammen mit Claude Code, ein großer Teil des Codes ist also KI-generiert.
Dahinter stecken aber unzählige Testabende über das Internet. Jeder Desync, den wir gefunden
haben, wurde bis zu seiner Ursache verfolgt, und vieles von dem, was oben steht, ist an
genau diesen Abenden als Wunsch entstanden.

Auch die neue Grafik ist Teamarbeit, die Designs habe ich mit entworfen. Wie es aussehen soll, habe
ich entschieden: gedeckte Farben statt Spielzeug-Look, gealtert, aber nicht verrostet, Städte, die
nicht alle gleich aussehen, und Kleinigkeiten wie Spanngurte auf den Lastwagen. Was nicht zu
Locomotion passte, ging zurück und wurde neu gemacht. Die Modelle und Bilder selbst sind dann mit
KI-geschriebenen Skripten entstanden.

## Lizenz und Dank

Die OpenLoco Netplay Edition steht vollständig unter der [MIT-Lizenz](LICENSE), auch der
Mehrspielermodus und die Erweiterungen. Du darfst sie benutzen, verändern und weitergeben,
solange der Lizenztext dabei bleibt.

Der allergrößte Teil des Codes stammt vom **OpenLoco-Team**, das Locomotion seit 2018 Funktion
für Funktion nachgebaut und daraus ein eigenständiges, quelloffenes Spiel gemacht hat. Ohne
diese Arbeit gäbe es dieses Projekt nicht. Danke dafür! Wer alles mitgewirkt hat, steht in
[engine/CONTRIBUTORS.md](engine/CONTRIBUTORS.md).

Die OpenLoco Netplay Edition ist ein unabhängiges Community-Projekt und kein offizieller Teil
von OpenLoco. *Chris Sawyer's Locomotion* ist ein Spiel von Chris Sawyer; die Originaldaten
gehören nicht zu diesem Projekt und müssen gekauft werden.
