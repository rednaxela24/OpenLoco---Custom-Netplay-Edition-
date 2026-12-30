# Builds the project page (GitHub Pages, branch gh-pages) in English and German.
#   python seite.py TARGET      writes index.html, de/index.html, stil.css, seite.js
# Pictures, fonts and videos live only on the branch gh-pages (too big for main).
import re, shutil, sys
from pathlib import Path

HIER = Path(__file__).parent
REPO = "https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-"
STUFEN = 6

WAND = [("buero", "b7", 1200, 640), ("bohrinsel", "b5", 800, 640), ("hafen", "b5", 800, 640), ("viadukt", "b7", 1200, 640),
        ("muehle", "", 720, 480), ("stahlwerk", "", 720, 480), ("altstadt", "", 720, 480)]

EN = dict(
    lang="en", p="", other="de/", otherlang="de", othername="Deutsch",
    title="OpenLoco Netplay Edition 5.0",
    desc="Chris Sawyer's Locomotion for two players, with every vehicle, building and tree redrawn at twice the resolution. Free and open source.",
    skip="Skip to content", nav="Main", n_trailer="Trailer", n_new="New in 5.0", n_start="Get started",
    hero_alt="A town by the water with a suspension bridge, office towers and small houses. The slider below moves it from afternoon to night.",
    h1="Locomotion, redrawn.<br>Built for two.",
    lead="Version 5.0 gives the 2004 transport classic new graphics, night, rain and snow. You can play it alone or run one company together with a friend.",
    download="Download 5.0", watch="Watch the trailer", time="Time of day", words="Afternoon|Golden hour|Dusk|Night",
    trailer_alt="Trailer for version 5.0", play="Play trailer (2:47)", trailer_text="Everything new in 5.0 in just under three minutes, with music.",
    g_h="Every piece of the map, drawn again",
    g_p="165 vehicles, 76 buildings, 39 trees and 22 industries now have twice the resolution, and so do bridges, stations, airports and the ground. Everything keeps its place, so your old savegames load and simply look new.",
    wand=[("Office blocks", "windows light up one by one"), ("Oil rig", "derricks, cranes and lifeboats"), ("Harbour", "with a hovercraft coming in"),
          ("Viaduct", "and a train in company colours"), ("Windmills", "stone towers that keep turning"), ("Steelworks", "blast furnaces and cooling towers"), ("Old town", "brick gables next to the brewery")],
    w_h="The same refinery by day, at night and in winter", w_p="At night the flares throw warm light on the tanks. In winter snow settles on roofs, trees and fields, and it melts again in spring. Rain leaves the roads wet.",
    w_legend="Show the refinery", w_day="Day", w_night="Night", w_snow="Winter",
    w_day_alt="Oil refinery by day with brown storage tanks and three burning flares", w_night_alt="The same refinery at night, lit by its flares", w_snow_alt="The same refinery in winter with snow on roofs and trees",
    m_h="Two players, one company",
    m_p="One of you lays track to the coal mine while the other buys buses for the next town. You share the map, the company and the bank account, and whatever one builds appears for the other at the same moment.",
    m1="Joining takes a minute", m1p="One of you starts the server from the disk menu, the other types in the address. A shared VPN works, and so does an open port.",
    m2="Stay in touch", m2p="Chat with F1, drop a pin on the map with the middle mouse button, or jump to where the other is looking.",
    m3="Made for real connections", m3p="Both computers calculate the whole world and only send your actions. The game compares the two worlds all the time and repairs the second one if they ever differ.",
    t_h="Less clicking, more building", t_alt="The route manager: a list of buses with their stops and monthly profit",
    t1="<b>Route manager.</b> Copy one route to many vehicles and see which line earns money.",
    t2="<b>Search.</b> Press Ctrl + F and jump to any town, stop, industry or vehicle.",
    t3="<b>Stops by town.</b> See them all in one list and remove several at once.",
    t4="<b>Renewal.</b> Replace a vehicle with a newer model and keep its route and colours.",
    t5="<b>Cinema mode.</b> Press F11 and the camera rides along with your trains.",
    s_h="Get started", s_p="You need Windows 10 or 11 and the original game, for example from <a href='https://store.steampowered.com/app/356430/'>Steam</a> or <a href='https://www.gog.com/game/chris_sawyers_locomotion'>GOG</a>. Its files supply sounds, maps and everything that is not redrawn.",
    s1="Install Locomotion", s1p="It only has to be installed. You never start it.",
    s2="Unpack the game", s2p="Download the zip (about 100 MB), extract all of it and run <code>OpenLoco.exe</code>. It asks once where Locomotion is.",
    s3="Look around", s3p="The new graphics are already on. Day and night and the weather have a switch in the view menu, the graphics in the options.",
    s4="Play together", s4p="Both players need the same version. The host picks “Start server”, the other chooses “Multiplayer mode” on the title screen.",
    source="Source code",
    f1="Free and open source under the MIT licence. Based on <a href='https://github.com/OpenLoco/OpenLoco'>OpenLoco</a>, the open source remake of Locomotion. The graphics were rebuilt from scratch as 3D models with the help of AI tools and then rendered for the game.",
    f2="A fan project with no connection to Chris Sawyer, Atari or the OpenLoco team. The original game is not included.")

DE = dict(
    lang="de", p="../", other="../", otherlang="en", othername="English",
    title="OpenLoco Netplay Edition 5.0",
    desc="Chris Sawyer's Locomotion für zwei Spieler, mit neu gezeichneten Fahrzeugen, Häusern und Bäumen in doppelter Auflösung. Kostenlos und quelloffen.",
    skip="Zum Inhalt", nav="Hauptmenü", n_trailer="Trailer", n_new="Neu in 5.0", n_start="Loslegen",
    hero_alt="Eine Stadt am Wasser mit Hängebrücke, Bürotürmen und kleinen Häusern. Der Regler darunter führt vom Nachmittag in die Nacht.",
    h1="Locomotion, neu&nbsp;gezeichnet. Für&nbsp;zwei&nbsp;gebaut.",
    lead="Version 5.0 bringt dem Klassiker von 2004 neue Grafik, Nacht, Regen und Schnee. Du spielst allein oder führst mit einem Freund zusammen eine Firma.",
    download="5.0 herunterladen", watch="Trailer ansehen", time="Tageszeit", words="Nachmittag|Abendsonne|Dämmerung|Nacht",
    trailer_alt="Trailer zu Version 5.0", play="Trailer abspielen (2:47)", trailer_text="Alles Neue aus 5.0 in knapp drei Minuten, mit Musik. Die Texte im Film sind englisch.",
    g_h="Die ganze Karte, neu gezeichnet",
    g_p="165 Fahrzeuge, 76 Gebäude, 39 Bäume und 22 Industrien haben jetzt die doppelte Auflösung, ebenso Brücken, Bahnhöfe, Flughäfen und der Boden. Alles bleibt an seinem Platz: Alte Spielstände laden wie immer und sehen einfach neu aus.",
    wand=[("Bürotürme", "jedes Fenster leuchtet für sich"), ("Bohrinsel", "mit Bohrtürmen, Kränen und Rettungsbooten"), ("Hafen", "ein Luftkissenboot legt an"),
          ("Viadukt", "mit einem Zug in Firmenfarben"), ("Windmühlen", "Steintürme, die sich weiter drehen"), ("Stahlwerk", "Hochöfen und Kühltürme"), ("Altstadt", "Backsteingiebel neben der Brauerei")],
    w_h="Dieselbe Raffinerie am Tag, bei Nacht und im Winter", w_p="Nachts werfen die Fackeln warmes Licht auf die Tanks. Im Winter bleibt Schnee auf Dächern, Bäumen und Feldern liegen und taut im Frühling wieder. Nach dem Regen sind die Straßen nass.",
    w_legend="Raffinerie zeigen", w_day="Tag", w_night="Nacht", w_snow="Winter",
    w_day_alt="Ölraffinerie am Tag mit braunen Tanks und drei brennenden Fackeln", w_night_alt="Dieselbe Raffinerie bei Nacht, beleuchtet von ihren Fackeln", w_snow_alt="Dieselbe Raffinerie im Winter mit Schnee auf Dächern und Bäumen",
    m_h="Zwei Spieler, eine Firma",
    m_p="Einer baut das Gleis zur Kohlemine, der andere kauft Busse für die nächste Stadt. Ihr teilt euch Karte, Firma und Konto, und was der eine baut, erscheint beim anderen im selben Moment.",
    m1="In einer Minute zusammen", m1p="Einer startet den Server im Disketten-Menü, der andere tippt die Adresse ein. Das geht über ein gemeinsames VPN oder einen offenen Port.",
    m2="In Verbindung bleiben", m2p="Chat mit F1, eine Stecknadel auf der Karte mit der mittleren Maustaste, oder direkt dorthin springen, wo der andere gerade schaut.",
    m3="Für echte Leitungen gemacht", m3p="Beide Rechner berechnen die ganze Welt selbst und schicken sich nur eure Aktionen. Das Spiel vergleicht die beiden Welten laufend und repariert die zweite, falls sie einmal abweicht.",
    t_h="Weniger klicken, mehr bauen", t_alt="Der Routen-Manager: eine Liste von Bussen mit ihren Halten und dem Gewinn im Monat",
    t1="<b>Routen-Manager.</b> Eine Route auf viele Fahrzeuge kopieren und sehen, welche Linie Geld verdient.",
    t2="<b>Suche.</b> Strg + F drücken und zu jeder Stadt, Haltestelle, Industrie oder jedem Fahrzeug springen.",
    t3="<b>Haltestellen je Stadt.</b> Alle in einer Liste, mehrere auf einmal abreißen.",
    t4="<b>Erneuern.</b> Ein Fahrzeug durch ein neueres Modell ersetzen, Route und Farben bleiben.",
    t5="<b>Kinomodus.</b> F11 drücken, und die Kamera fährt mit deinen Zügen mit.",
    s_h="Loslegen", s_p="Du brauchst Windows 10 oder 11 und das Originalspiel, zum Beispiel von <a href='https://store.steampowered.com/app/356430/'>Steam</a> oder <a href='https://www.gog.com/game/chris_sawyers_locomotion'>GOG</a>. Daraus kommen Klänge, Karten und alles, was nicht neu gezeichnet ist.",
    s1="Locomotion installieren", s1p="Es muss nur installiert sein. Gestartet wird es nie.",
    s2="Spiel entpacken", s2p="Die Zip herunterladen (etwa 100 MB), ganz entpacken und <code>OpenLoco.exe</code> starten. Es fragt einmal, wo Locomotion liegt.",
    s3="Umschauen", s3p="Die neue Grafik ist schon eingeschaltet. Tag, Nacht und Wetter schaltest du im Auge-Menü um, die Grafik in den Optionen.",
    s4="Zusammen spielen", s4p="Beide brauchen dieselbe Version. Der Host wählt „Starte Server“, der andere im Titelbild „Mehrspieler-Modus“.",
    source="Quellcode",
    f1="Kostenlos und quelloffen unter der MIT-Lizenz. Grundlage ist <a href='https://github.com/OpenLoco/OpenLoco'>OpenLoco</a>, der quelloffene Nachbau von Locomotion. Die Grafik wurde mit Hilfe von KI-Werkzeugen als 3D-Modelle neu gebaut und für das Spiel gerendert.",
    f2="Ein Fanprojekt ohne Verbindung zu Chris Sawyer, Atari oder dem OpenLoco-Team. Das Originalspiel ist nicht enthalten.")


def seite(t):
    p = t["p"]
    dusk = []
    for i in range(STUFEN):
        q = f'{p}bilder/abend-{i}'
        s = f'{q}-klein.webp 960w, {q}.webp 1680w'
        dusk.append(f'<img alt="" width="1680" height="840" sizes="(max-width: 60rem) 120vw, 100vw" '
                    + (f'src="{q}.webp" srcset="{s}" fetchpriority="high">' if i == 0 else f'data-src="{q}.webp" data-srcset="{s}">'))
    wand = [f'<figure{f" class={k!r}" if k else ""}><img src="{p}bilder/{n}.webp" alt="" width="{b}" height="{h}" loading="lazy"><figcaption><b>{a}</b>, {c}</figcaption></figure>'
            for (n, k, b, h), (a, c) in zip(WAND, t["wand"])]
    w = dict(t, dusk="\n    ".join(dusk), wand="\n    ".join(wand), repo=REPO, release=REPO + "/releases/latest")
    html = re.sub(r"\{\{(\w+)\}\}", lambda m: w[m.group(1)], (HIER / "vorlage.html").read_text(encoding="utf-8"))
    return html.replace('id="uhrzeit"', f'id="uhrzeit" data-words="{t["words"]}"')


ziel = Path(sys.argv[1])
(ziel / "de").mkdir(parents=True, exist_ok=True)
(ziel / "index.html").write_text(seite(EN), encoding="utf-8", newline="\n")
(ziel / "de" / "index.html").write_text(seite(DE), encoding="utf-8", newline="\n")
for n in ("stil.css", "seite.js"):
    shutil.copyfile(HIER / n, ziel / n)
(ziel / ".nojekyll").write_text("")
