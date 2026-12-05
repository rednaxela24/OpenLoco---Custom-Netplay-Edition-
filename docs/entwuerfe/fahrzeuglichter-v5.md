# Fahrzeuglichter je Modell (für Version 5)

Idee der Spieler vom 05.12.2026, mit Fotos echter Loks: Die Lichter sollen zum Fahrzeug
passen, nicht für alle gleich sein. Die v4.13-Beta zeigt einen ersten Stand davon
(`engine\src\OpenLoco\src\Paint\PaintVehicle.cpp`, `layoutOf`).

## Was die Fotos zeigen

| Foto | Lichtbild |
|---|---|
| Dampflok 38 2267, Dampflok 03 0088 (Deutschland) | Dreilicht-Spitzensignal: zwei Lampen unten am Pufferträger, eine oben mittig – auch bei Dampf |
| E-Lok 103 (Deutschland) | dasselbe Dreieck |
| Amerikanische Dampflok | eine große Lampe hoch in der Mitte |
| HST / InterCity 125 (Großbritannien) | zwei Lampenpaare unten |

## Die 165 Original-Fahrzeuge, nach Herkunft

Nur die vorderste Einheit eines Zugs braucht ein Lichtbild; Wagen bekommen nur Rückleuchten.

| Gruppe | Objekte (Name im Spiel) | Lichtbild in der Beta |
|---|---|---|
| Schweiz | AE47, CE68, EB35, HG23, HGE44, HGE442, RBE24, RE441, RE442, C56 | Dreieck |
| USA früh | BALDWIN1, USPACIF, ALCOCENT, F7, E8, GE442, GE443 | eine große Lampe oben |
| USA modern | SD70MAC | große Lampe oben + 2 unten |
| Großbritannien Dampf | A3, A4, A5, BLACK5, 4F, 4MT, JINTY, JUBILEE, V2, STANCORR | 2 Lampen unten |
| Großbritannien Diesel/Elektro/Triebzug | CL20 … CL90, 114, 142, 158, 2EPB, 508, 460, EMU1 | 2 Lampen unten |
| Schnellzüge GB | HST, APT1–APT3 | 2 Lampenpaare |
| Frankreich / Tunnel | TGV1, TGV2, ESTAR1, ESTAR2 | 2 Lampen unten |
| unbekannt (Mods) | – | vor 1940 eine Lampe oben, danach Dreieck |
| Busse, LKW, Trams | alle | 2 Scheinwerfer |

Unsicher, bitte im Spiel ansehen: GE66, C33, CLASSIC, SPECIAL, 36R, 656, SWISS1–5 (Loks oder
Wagen?) – sie fallen derzeit auf die Regel für unbekannte Modelle.

## Für Version 5 offen

- Lampenpositionen je Modell genau setzen (Höhe der oberen Lampe, Abstand der unteren) statt
  einer Höhe für alle; dafür wäre eine kleine Tabelle mit Versatz je Objekt nötig.
- Britische Dampfloks: Kennlampen je Zuggattung (Personenzug, Güterzug) statt fest zwei.
- Fernlicht/Abblendlicht bei Straßenfahrzeugen, Blinker? Nur wenn es im Bild noch erkennbar ist.
- Mod-Fahrzeuge: Lichtbild über eine Datei neben dem Mod festlegen lassen.
- Rückleuchten nur am Zugende (heute: letzter Wagen, also richtig) – bei Rangierfahrten vorne
  weiß, hinten rot tauschen, wenn der Zug die Richtung wechselt (heute folgt das schon der
  Fahrtrichtung, weil vorne immer der erste Wagen ist).
