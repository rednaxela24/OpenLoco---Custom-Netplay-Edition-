OpenLoco Multiplayer 1.1
========================

What this is
------------
OpenLoco is an open source re-implementation of Chris Sawyer's Locomotion.
This edition is plain OpenLoco (same rules, same windows) with a working
two-player mode: two players share one company and one bank account, and both
can build and buy vehicles.

Requirements
------------
An installed copy of Locomotion (GOG or Steam). OpenLoco needs the original
game data and will not start without it. The data is not included.

Installation
------------
1. Unpack this whole folder anywhere. OpenLoco.exe, OpenAL32.dll (sound) and
   the "data" folder have to stay together.
2. Start OpenLoco.exe. It looks for Locomotion by itself. If it cannot find
   it, a window opens in which you choose the Locomotion folder.

Settings are stored in %AppData%\OpenLoco\openloco.yml. A commented version
is in SETUP\openloco.yml.

Versions
--------
The title screen shows the version at the bottom left, for example
"Multiplayer v1.1 (network 16)". The number in brackets counts: only the same
network version can play together, others are refused when connecting.
Versions 1.0 and 1.1 both use network version 16 and can play together.
Both players should still use 1.1, because of its fixes.

With 1.1 on both sides, the host's gameplay settings count for both players.
If one of you still uses 1.0, these two values in openloco.yml must be the
same for both, because they change the simulation:
    companyAIDisabled
    breakdowns_disabled

Playing
-------
On the title screen, click "Multiplayer Mode". The host starts a game and
opens the server (disk icon, "Start Server"). The second player joins with
the host's address (the address from last time is already filled in).

Or use the command line:
  Host:   OpenLoco.exe host "C:\path\to\scenario.SC5"
  Client: OpenLoco.exe join <IP address of the host>

The host needs UDP port 11754 open (firewall, and for play over the internet
also a port forwarding rule in the router). With a VPN such as Radmin VPN no
port forwarding is needed.

Mods the host has in the game are sent to the second player automatically
with the world when they join. No objects can be loaded during a network game
(Cheats menu -> Object selection is locked then).

In the game
-----------
The map button at the bottom right of the time panel opens the network menu:
  Send Message               appears at the top centre for the other player
  Map
  Chat history               the last 100 messages
  Jump to the other player   shows where the other player is looking
  Jump to the last ping
  Export all logs            see "When something goes wrong"
  Resynchronise with server  (second player only)

Map ping: click the map with the middle mouse button, or hold Ctrl and left
click. The spot gets a pin for 15 seconds: yellow for the other player's
ping, white for your own.

Next to the date the ping shows briefly every few seconds. Yellow with a
number means one side is that many ticks behind. That is harmless and catches
up by itself. A red "DESYNC" means the two game worlds have drifted apart.
The game notices this after about a second and the second player fetches the
world again automatically (short pause). You can also click the red warning.

Fast forward works on both sides.

You can save at any time. Each player saves their own copy of the same world.
In a network game it saves automatically every 5 minutes.

Quitting the game, loading another save or going back to the title screen
ends the connection, and the other player gets a message. If the host leaves,
the world stays open for the second player and can still be saved.

When something goes wrong
-------------------------
Choose "Export all logs" in the network menu (after the game it is still in
the menu of the map button). The game packs logs and desync save games into a
zip and shows it in Explorer. For a desync, please send the zips of BOTH
players. It can only be found by comparing them.

To watch the logs live, start OpenLoco-Konsole.exe instead of OpenLoco.exe
(same game, with a console window).

Licences
--------
OpenLoco and this multiplayer edition are under the MIT licence
(LICENSE.txt). The OpenLoco contributors are listed in CONTRIBUTORS.md. The
source code of this edition is public on GitHub. The bundled libraries and
their licences are in the LICENCES folder.
