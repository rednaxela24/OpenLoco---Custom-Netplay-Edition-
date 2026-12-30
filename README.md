# OpenLoco Netplay Edition

Die OpenLoco Netplay Edition ist [OpenLoco](https://github.com/OpenLoco/OpenLoco) mit einem
Mehrspielermodus für zwei Spieler und einer Reihe von Erweiterungen, die beim gemeinsamen
Spielen entstanden sind. Ihr spielt zusammen in derselben Welt, mit einer gemeinsamen Firma
und einer gemeinsamen Kasse. Einer von euch eröffnet das Spiel, der andere verbindet sich
direkt über die öffentliche IPv4-Adresse des Hosts oder über ein gemeinsames VPN. Das
Spielgefühl ist das von Locomotion geblieben.

[![Trailer zu Version 5.0: neue Grafik, Nacht, Wetter und Werkzeuge](docs/bilder/trailer.jpg)](https://rednaxela24.github.io/OpenLoco---Custom-Netplay-Edition-/de/#trailer)

**[Projektseite mit Trailer](https://rednaxela24.github.io/OpenLoco---Custom-Netplay-Edition-/de/)** ·
**[Version 5.0 herunterladen](../../releases/latest)** · [Was ist neu?](CHANGELOG.md)

> **English:** This is OpenLoco with online multiplayer for two players who share one company, plus
> redrawn graphics at twice the resolution, day and night, and weather. See the
> [project page and trailer](https://rednaxela24.github.io/OpenLoco---Custom-Netplay-Edition-/).
> The game itself is available in English; you need the original *Chris Sawyer's Locomotion*.

## Neu in Version 5.0

![Dieselbe Raffinerie am Tag, bei Nacht und im Winter](docs/bilder/raffinerie-tag-nacht-winter.jpg)

- **Neue Grafik, doppelt so fein:** 165 Fahrzeuge, 76 Gebäude, 39 Bäume und 22 Industrien, dazu
  Brücken, Bahnhöfe, Flughäfen, Häfen, Straßen und der Boden. Sie ist ein eigener Download: den
  Ordner `hd` aus der Grafik-Zip neben die `OpenLoco.exe` legen. Im Auge-Menü lässt sie sich jederzeit
  ausschalten, und jeder Spieler entscheidet das für sich.
- **Nacht und Wetter:** Fenster gehen einzeln an, Lichter spiegeln sich im Wasser, Regen macht die
  Straßen nass, und Schnee bleibt auf Dächern und Feldern liegen.
- **Neue Werkzeuge:** Suche mit Strg+F, Gewinn je Linie, alle Haltestellen einer Stadt in einer Liste
  und ein Kinomodus mit F11.
- **Stabiler auf schlechten Leitungen:** Verlorene oder vertauschte Pakete lassen den Beitritt nicht
  mehr abstürzen.

![Der Host baut ein Gleis Stück für Stück, beim Mitspieler erscheint jedes Stück im selben Moment](docs/bilder/bauen-live.gif)

*Links baut der Host mit dem Gleisbau-Werkzeug, rechts schaut der Mitspieler zu. Jedes Stück
erscheint bei beiden im selben Moment, und die Kosten gehen von derselben Kasse ab.*

## Zu zweit spielen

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

![Das Fenster „Bilanz pro Spieler“ mit den Ausgaben beider Spieler und den letzten Aktivitäten](docs/bilder/bilanz-pro-spieler.png)

### Chat und Ping

Eine Nachricht schreibt ihr mit **F1** oder über das Kartenmenü unten rechts in der
Zeitleiste. Sie erscheint beim anderen eine halbe Minute lang oben in der Bildmitte, und der
Chat-Verlauf hebt die letzten Nachrichten auf.

![Das Eingabefeld für eine Chat-Nachricht](docs/bilder/chat-eingabe.png)

Wenn ihr etwas zeigen wollt, klickt mit der **mittleren Maustaste** auf die Karte (oder
**Strg + Linksklick**). Die Stelle bekommt bei beiden eine Stecknadel, gelb für den Ping des
Mitspielers und weiß für den eigenen. Mit „Zum letzten Ping springen“ fährt die Kamera direkt
dorthin, und „Zum Mitspieler springen“ zeigt dir, wo der andere gerade hinschaut.

<img src="docs/bilder/ping.png" width="480" alt="Ein Karten-Ping beim Mitspieler: die gelbe Stecknadel am Gleis und der Hinweis oben">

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

Die fertigen Builds für Windows 10 und 11 (64 Bit) liegen unter [**Releases**](../../releases):
`OpenLoco-Mehrspieler-….zip` ist das Spiel, `OpenLoco-HD-Grafik-….zip` die neue Grafik (freiwillig).
Beide Spieler brauchen **dieselbe Version**. Welche ihr habt, steht unten links im
Titelbildschirm.

Dazu braucht jeder die Originaldaten von *Chris Sawyer's Locomotion*, zum Beispiel von
[Steam](https://store.steampowered.com/app/356430/) oder
[GOG](https://www.gog.com/game/chris_sawyers_locomotion). Locomotion muss nur installiert
sein, gestartet wird es nie. OpenLoco holt sich daraus Grafiken und Sounds.

Die ausführliche Anleitung zu allen Funktionen, zur Verbindung und zur Fehlersuche liegt
jedem Download als `LIESMICH.txt` bei. Die Kurzfassung:

**1. Entpacken und starten.** Die Zip mit „Alle extrahieren“ entpacken und `OpenLoco.exe`
starten. Beim ersten Start fragt das Spiel nach dem Ordner, in dem Locomotion installiert ist.

![Der Titelbildschirm mit der Version unten links und dem Knopf „Mehrspieler-Modus“ unter den vier Symbolen](docs/bilder/titelbildschirm.png)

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

![Das Disketten-Menü mit „Starte Server“](docs/bilder/menue-starte-server.png)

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
