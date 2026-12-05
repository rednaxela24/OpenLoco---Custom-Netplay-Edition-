# OpenLoco – Custom Netplay Edition

OpenLoco mit einem selbst gebauten Zwei-Spieler-Modus und eigenen Extras (Tag und Nacht mit
Lichtern, Routen-Manager, Hauptquartier mit Vorteilen, eigene Musik, Städtelisten und mehr).
Zwei Spieler teilen sich **eine** Firma und damit auch das Geld, und beide dürfen bauen.

Dies ist das **private Arbeits-Repository** und seit dem 04.12.2026 ein Monorepo: Quellcode,
Mods, Unterlagen, Entwürfe und Skripte liegen hier zusammen. Gespielt wird mit den Zips aus
den Releases; Mitspieler bekommen sie aus dem Verteilungs-Repository
(`scripts\verteilung-repo.txt`), ohne Code.

## Aufbau

| Pfad | Zweck |
|---|---|
| `engine\` | Der C++-Quellcode (OpenLoco + Mehrspieler + Extras), CMake-Projekt. |
| `mods\custom-buildings\` | Eigene Gebäude-Objekte mit Vorschauen und Python-Werkzeugen. |
| `docs\MULTIPLAYER-STAND.md` | Das Hauptdokument: Grundprinzip des Netzwerkcodes, jeder behobene Fehler mit Begründung, Log-Marker, Selbsttest, offene Punkte. |
| `docs\ENTWICKLER.md` | Bauen, testen, veröffentlichen – der Einstieg. |
| `docs\entwuerfe\` | Konzepte und Symbol-Entwürfe, mit den Generatoren dazu. |
| `scripts\` | `build.ps1`, `selbsttest.ps1`, `release.ps1` (und `gemeinsam.ps1` mit allen Pfaden). |
| `distribution\` | Vorlagen fürs Spielpaket: `LIESMICH.txt` (Spieler-Anleitung), `openloco.yml`, Lizenzen. |
| `CHANGELOG.md` | Was sich in welcher Version geändert hat. Oben `Unveröffentlicht`, darunter die Releases. |
| `CLAUDE.md` | Arbeitsregeln und Ordner-Karte. |

Bau-Ergebnisse, Symboldateien und Release-Pakete liegen **nicht** im Repository, sondern
unter `C:\OL\_lokal\` (siehe `CLAUDE.md`).

## Schnellstart

```
.\scripts\build.ps1                       # bauen; das Spiel liegt danach in C:\OL\_lokal\verteilung\aktuell
.\scripts\selbsttest.ps1 -Spielstand "$env:APPDATA\OpenLoco\save\selftest-input\aerophobia_2026-11-28.SV5"
.\scripts\release.ps1 -Probelauf          # alles prüfen, nichts veröffentlichen
```

Mehr in `docs\ENTWICKLER.md`.

## Zweige und Versionen

- `main` – die Netplay Edition (v4.x). Releases als Tags `v3.1` … `v4.12` …
- `v1` – die eingefrorene öffentliche **V1.0** (Original-OpenLoco plus Mehrspieler, ohne
  Extras, Tag `v1.0`, öffentlich unter `rednaxela24/OpenLoco-Multiplayer`).

Ob zwei Builds zusammen spielen, entscheidet allein die Netzwerkversion („(Netz N)" im
Titelbildschirm). Aktuell: Netplay Edition 17, V1.0 16.
