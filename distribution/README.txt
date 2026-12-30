OpenLoco Netplay Edition
========================

OpenLoco (the open source remake of Chris Sawyer's Locomotion) with online
multiplayer for two players who share one company, redrawn graphics, day and
night, and weather. The full manual is LIESMICH.txt (German).

You need the original game, for example from Steam or GOG. It only has to be
installed.

Start
-----
1. Extract the whole folder. OpenLoco.exe, OpenAL32.dll and the folders "data"
   and "hd" (the new graphics) have to stay together.
2. Run OpenLoco.exe. If it does not find Locomotion, it asks for the folder.

Windows may warn about an unknown publisher, because the program is not signed:
"More info", then "Run anyway".

Play together
-------------
Both players need the same version.
Host:  load or start a game, then disk menu > "Start Server".
Guest: title screen > "Multiplayer mode", enter the host's address.
The guest reaches the host through a shared VPN (Tailscale, Radmin, Hamachi) or
through UDP port 11754, forwarded in the host's router.
The host's game settings (breakdowns, computer companies, town growth, ...)
count for both and cannot be changed while the network game runs.

Useful keys
-----------
F1        chat                    Ctrl+F  search towns, stops, vehicles
F11       cinema mode             Middle mouse button  ping on the map

The game starts with the original graphics. For the redrawn ones: Options,
second tab ("Rendering"), "Graphics".
Day and night, weather: eye menu.

Licence: MIT, see LICENSE.txt and RECHTE.txt. A fan project with no connection
to Chris Sawyer, Atari or the OpenLoco team.
