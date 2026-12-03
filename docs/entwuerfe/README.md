# Entwürfe

Feature-Entwürfe, Konzepte und Vorschaubilder, bevor etwas ins Spiel kommt.

| Datei | Inhalt |
|---|---|
| `routen-manager-symbole.png` | Erste Runde (03.12.2026): drei Logo-Entwürfe A/B/C und Fahrzeuge in Seitenansicht. Die Spieler wählten **Logo A (Netzplan)**; die Seitenansichten wurden verworfen („immer die gleichen Bilder"). |
| `routen-manager-piktogramme.png` | Was im Spiel steckt (v4.12): Logo A und die Piktogramme je Fahrzeugart im Stil von Bahnhofsschildern. |

## Generatoren (`generatoren/`)

Die Pixel-Symbole (26×23, Format von `engine/src/OpenLoco/src/Ui/PixelIcons.h`) entstehen
mit kleinen Python-Skripten, damit Raster und Vorschau nie auseinanderlaufen:

```
python generatoren/routen_icons.py vorschau.png          # Logo-Entwürfe und erste Fahrzeugbilder
python generatoren/routen_piktogramme.py vorschau.png    # Logo A und die Piktogramme
python generatoren/routen_piktogramme.py print           # die Raster als C++-Zeilen
```

Die Vorschau braucht Pillow (`pip install pillow`). Die Farben der Vorschau sind nur
Näherungen der Spielpalette (`PixelIcons.cpp`, Funktion `colour`).
`routen_logo_v1.py` ist das erste, verworfene Schild-Logo.
