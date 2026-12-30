OpenLoco Netplay Edition
========================

The full player manual. The version you are running is shown at the bottom
left of the title screen.

Die deutsche Anleitung ist LIESMICH.txt.

What this is
------------
OpenLoco is an open source remake of Chris Sawyer's Locomotion. This edition
adds a working two player mode that the official OpenLoco does not have yet.
It also has redrawn graphics, day and night, and weather.

You need
--------
Locomotion installed on your computer (GOG or Steam). OpenLoco uses the
original game data and does not start without it.

Start
-----
1. Extract the whole folder anywhere. OpenLoco.exe, OpenAL32.dll (sound, a
   separate file since v4.0) and the folders "data" and "hd" (the new
   graphics) have to stay together.
2. Run OpenLoco.exe. It looks for Locomotion itself. If it does not find
   it, a window opens where you pick the Locomotion folder.
   That is all. The multiplayer button has been there since version 3.2.

Windows may warn about an unknown publisher, because the program is not
signed: click "More info", then "Run anyway".

The game language is changed in the options. The default is English.

To change settings by hand, edit %AppData%\OpenLoco\openloco.yml.
A complete version with comments is in SETUP\openloco.yml.

Play together
-------------
IMPORTANT, or you get a desync at once:

All players need exactly the same OpenLoco.exe. Different versions are
refused when joining. The title screen shows the version at the bottom left,
for example "Multiplayer v5.1 (network 17)". Compare it before you play. The
number in brackets counts: only equal network versions can play together.

  v3.4            network 3       v4.6             network 10
  v3.5 and v3.6   network 4       v4.7             network 11
  v3.7            network 5       v4.8             network 12
  v3.8            network 6       v4.9             network 13
  v3.9            network 7       v4.10            network 14
  v4.0 to v4.4    network 8       v4.11            network 15
  v4.5            network 9       v4.12 and later  network 17

New versions are on the GitHub page under "Releases".

How to connect:
Host:  load or start a game, then disk menu > "Start Server".
Guest: title screen > "Multiplayer Mode", enter the host's address.
The address used last time is already filled in; just press Enter.

Or use the command line:
Host:  OpenLoco.exe host "C:\Path\to\Scenario.SC5"
Guest: OpenLoco.exe join <IP of the host>

The host needs UDP port 11754 open (firewall, and for play over the internet
also a port forwarding in the router). With a VPN such as Radmin VPN,
Tailscale or Hamachi you need no port forwarding. Without a VPN the host can
ask the router from inside the game: map menu at the bottom right > "Open
router port (UPnP)". A tick means on, and it is remembered. This only works
if UPnP is switched on in the router. The game says whether it worked.

Since v5.0 the host sets the game rules (computer companies, breakdowns,
town growth, trains reversing at signals, station size and so on). These
checkboxes are grey during a network game: the host sets them before
starting the server. If one of you still has v4.12 to v4.14, these
checkboxes on the last tab of the options must be the same for both players,
or the two worlds drift apart.

In-game display
---------------
The ping appears briefly every few seconds next to the date in the bottom
bar. Yellow with a number means a delay in ticks. That is harmless and
catches up by itself. A red "DESYNC" means the two game worlds have drifted
apart.

Starting money
--------------
In multiplayer the players' company gets one and a half times the normal
starting money. It is a gift, not an extra loan, so no interest is charged
on it. The loan itself stays the same.

For this to work, the server must be running BEFORE anything is built. The
easiest way is to start from the command line. If you load a scenario first
and open the server from the toolbar afterwards, you only get the bonus
while not a single pound has been spent.

Desync and resync
-----------------
Since version 3.3 this is automatic: a desync is detected after about one
second, and the guest's game fetches the world again (short pause).

You can also do it by hand. The guest can click the red DESYNC display, or
choose "Resynchronise with server" in the map menu at the bottom right. The
game then loads the whole world from the host again and stops for one or two
seconds. The host does not have this item, because everyone syncs to the
host.

Shared money
------------
If something costs 30,000 or more on its own, or your spending in this game
month reaches 50,000, the game shows a short note once a month (it does not
ask you to confirm). The limits are in openloco.yml
(mpExpenseWarningSingle / mpExpenseWarningMonthly, 0 = off).

Building
--------
In the track and road building windows, Delete removes the piece at the
current position and Insert builds it.

Stations and stops
------------------
They have their own button in the top right of the toolbar (a yellow stop
sign with "H" and a bus). It opens a menu like the other buttons: "Train
station", "Tram stop", "Bus stop", "Lorry bay". An entry opens the building
window with that stop already chosen. Anything that does not exist yet in
the current year is greyed out.

Your own music
--------------
Use "Import songs..." under Options, Audio tab (also on the title screen).
In the game you can also use the speaker menu > "Open jukebox". Then pick
the files (MP3, WAV, M4A, WMA, FLAC, several at once is fine). They are
converted and play right away together with the original music. The file
name is the song title. They are saved in
%AppData%\OpenLoco\music; you can also copy WAV files there by hand.
Each player hears their own music. In full screen the file window appears on
the desktop, and the game comes back by itself afterwards. The game keeps
running in the meantime, and the button is locked while the window is open.

In the jukebox, "Manage own songs..." lets you list, play and delete your
imported songs.

Real town names
---------------
In the scenario editor, when generating the landscape, the towns tab has
"Town names:". You can choose randomly generated names, Germany (North
Rhine-Westphalia), Germany (big cities), or your own list with "Import town
list...". The file is copied to %AppData%\OpenLoco\townlists.
Possible formats (UTF-8):

  ["Koeln", "Bonn", "Aachen"]                            (JSON list)
  {"name": "My area", "towns": ["Koeln", "Bonn"]}        (JSON with name)
  a text file (.txt), one town per line, # starts a comment

Umlauts can be written directly in the file. Names of 32 characters or more
are skipped. If there are more towns than names, the rest get generated
names. The other player does not need the file, the names are stored in the
saved game.

This also works for career and scenarios: "Town names:" is at the bottom of
the scenario selection. "As in the scenario" leaves the names as they are.
With a list (for example North Rhine-Westphalia) the towns are renamed at
the start.

Your own trains (mods)
----------------------
These are Locomotion vehicles as .DAT files. At the bottom of the scenario
selection:

  - "Import vehicles...": pick .DAT files. They are copied to
    %AppData%\OpenLoco\objects (you can also put them there by
    hand). Next to the button you see how many mod vehicles are installed.
  - Tick "Use own vehicles (mods)": all installed mod vehicles are added to
    the scenario at the start and appear in their design year. Without the
    tick you play the original scenario.

In multiplayer the host starts the scenario with the tick, then opens the
server. The guest joins and gets the mods automatically with the world, with
nothing to install. Mods the guest already has are not sent again, so
joining is much faster. During a network game no objects can be loaded
("Object selection" in the cheats menu is locked).

Managing mods
-------------
On the title screen, below the multiplayer bar, is "Manage mods". It lists
all installed mods. Red entries do not load (broken file, duplicate, or
refused when joining), and the reason is shown at the bottom. Click the
entry, then "Delete" and "Really delete?". If joining fails with a list of
missing objects, look there and delete the mod that is named. The host sends
it again the next time you join.

New vehicle model, same route
-----------------------------
Stop the vehicle (it must stand still, as for selling). In the vehicle
window, on the "Details" tab, click the button for building a new vehicle,
then "Replace with new model..." and pick the new model. It is bought, gets
the orders and colour of the old one, and the old one is sold. Buses,
lorries and trams then stand in the same place and drive off. Ships and
aircraft you place at a port or airport yourself, as after any purchase. For
trains you swap engine and cars one by one, and the orders stay.

Orders from another vehicle
---------------------------
At the bottom of the orders tab, "Copy orders from..." shows all your
vehicles of the same kind that have orders.

Ships
-----
Ships find their own way around headlands and through narrow passages to the
port. If a port is on other water or at another water height (for example
after raising water), you get the message "... can't find a water route to
...". Then change the orders, or bring the waters to the same height and
connect them.

Saving
------
You can save at any time through the menu. Each player saves their own copy
of the same world. Please save in the suggested folder "save". Windows does
not allow writing directly to C:\ (the game tells you).

Chat
----
Click the map button in the time bar at the bottom right, then "Send
Message". The message appears for half a minute at the top centre of the
other player's screen. "Chat history" in the same menu shows the last 100
messages; "Write message..." and Enter sends a new one.

Map ping
--------
Click the map with the middle mouse button (press the wheel), or hold Ctrl
and left click (with no building tool active). The spot gets a pin with a
frame around the tile for 15 seconds on both screens: yellow for the other
player's ping, white for your own. The other player also gets a message and
can use "Jump to the last ping" in the map menu. "Jump to the other player"
shows the place the other one is looking at.

Who bought what?
----------------
When the other player buys or sells vehicles, changes the loan or builds the
headquarters, a short note appears at the bottom left. In the map menu,
"Player balance" shows for each player what was built, demolished, bought
and sold, and the latest actions. Counting starts when the guest joins.

Headquarters
------------
It now pays off in its town (the nearest one). Levels 1 to 5, and each level
gives 3 percent lower building costs in the town, 3 percent more for cargo
at the town's stations, and a better rating every month. From level 4 the
town grows faster. It has a fixed price that rises over the years (about
24,000 in the mid 1930s) and, from level 3, monthly upkeep (2/4/6 percent of
the price). It starts at level 1 and rises with company performance by at
most one level per month (from 25, 45, 65 and 85 percent). Moving it starts
again at level 1. Level and benefits are shown in the company window under
"Details".

Route manager
-------------
Its button is in the top right, left of the vehicles (a network map with a
red, blue and green line). It opens a menu like the other buttons: "All
vehicles" or one kind of vehicle (trains, buses, ...). The window shows all
your vehicles of that kind with their routes. A click selects, Ctrl+click
makes a vehicle the template. You can then delete the routes of the
selection or all routes, or copy the template's route to all selected
vehicles of the same kind. The profit per month is on the right. "Show
lines" groups vehicles with the same stops, best line first; one click
selects all vehicles of that line. Buses with a destination board show their
line number on it in small digits (at double resolution). Without a list of
stops the board stays black.

Cinema mode
-----------
F11 or at the bottom of the eye menu. Toolbars, windows and names disappear
and the camera rides along with a vehicle (the one whose window is open,
otherwise they take turns). Space: another vehicle. Esc or a mouse click:
back. The game keeps running.

Search
------
Ctrl+F, or "Search" in the towns menu (top right). Type a name (town, stop,
industry, one of your vehicles). Click a result to jump there; Enter takes
the first one.

Loan
----
The company window has "Borrow..." and "Repay..." under the finances tab.
Type an amount and it is borrowed or paid back ("max" or "all" for
everything). If it is too much, the bank tells you the most that is
possible. Next to it you see the maximum loan and how much of it is still
available.

New graphics (HD)
-----------------
The game starts with the old graphics. The new ones are included and can be
chosen at any time. They look best at the closest zoom level. To switch:
Options, second tab ("Rendering"), "Graphics:" at the very top: "Original"
or "HD". Each player decides for themselves, also in a network game: one can
play with them and the other without. The pictures are in the folder "hd"
next to OpenLoco.exe. If it is missing, the item is grey and the game looks
as before. Locomotion's original graphics are still needed (menus, icons and
everything that has not been redrawn).

Day and night
-------------
In the view menu (eye, top left) switch "Day and night" on or off. The
landscape gets dark and light again over one game month. The length of a
cycle is set in openloco.yml (dayNightCycleDays). Each player switches it
for themselves; in a network game it is night for both at the same time.

At night street lamps, platforms, stops, airports, ports and the
headquarters light up, trains, buses and lorries drive with two headlights
and red tail lights (set per model in data\vehicle-lights.yml), passenger
cars have lit windows, signals glow red or green, level crossings flash, and
many windows in the towns are lit. Before night the low sun turns everything
golden, and the lights on the shore are reflected in the water.

Weather
-------
It rains now and then. In winter it snows where there is a snow line, and
the snow stays for a while. In rain the roads get wet and you hear it
(volume: Options, Audio tab, "Ambient:"). It is only for eyes and ears and
does not affect the game. Switch it off in the view menu under "Rain and
snow".

Station names
-------------
When you zoom out, the game only shows as many names as fit next to each
other. Simple stops show their name when the mouse is on them. While
building and for orders all names are shown. To always show all: view menu
(eye), "All stops when zoomed out".

The stops of a town
-------------------
To find or demolish them, click the town name and choose the last page in
the town window. All stops are listed there, a click jumps to one, and while
the list is open the map shows all names of this town. "Build / remove"
opens stop building; after that a right click on a stop on the map removes
it. Several at once: tick the boxes in front of your own stops in the list
and choose "Demolish marked". First you are asked to confirm, with the cost
or proceeds and the number of vehicles that call there. Train stations and
tracks always stay.

Food factories
--------------
They now belong to chains (Lidel, Kaufmann, Aldo, Rewo, Edeca, Netta,
Pennie) with their own name and colour. They all work as before.

Sending logs
------------
If the worlds drift apart or something is stuck, choose "Export all logs" in
the map menu (also works after the game). The game packs logs and desync
saved games into a zip and shows it in Explorer. Send that one file.

Cloning without a route
-----------------------
In the vehicle window, at the build button: "Clone vehicle without route".
You get the same vehicle with empty orders.

W A S D
-------
Under Options, Controls tab: "Scroll the map with W A S D (as well as the
arrow keys)". The shortcuts on W/A/S/D (water, airports, station list,
ports) then work with Shift.

No terminal
-----------
The game starts without a black log window. To watch the logs live, start
OpenLoco-Konsole.exe instead of OpenLoco.exe.

Zooming in closer
-----------------
You cannot go beyond the closest zoom level, but under Options, Display tab,
you can enlarge the whole picture ("Window scale factor:"), for example to
1.5 or 2 on a 2K monitor.

Leaving a network game
----------------------
Quitting the game, loading another saved game or going to the title screen
disconnects you. The other player gets a message (on the host as a newspaper
article, also when the connection simply breaks). If the host leaves, the
world stays open for the guest and can still be saved.

Fast forward
------------
Fast forward works on both sides. At triple speed it runs stable. At full
speed it can get tight, depending on the computer.

If something goes wrong
-----------------------
Logs are in %AppData%\OpenLoco\logs\ and are created anew at every
start. If you have problems, please keep the logs from BOTH sides: a desync
can only be found by comparing them.

Licences
--------
OpenLoco and this edition are under the MIT licence (LICENSE.txt, more in
COPYRIGHT.txt). The included libraries and their licences are in the folder
LICENCES. This is a fan project with no connection to Chris Sawyer, Atari or
the OpenLoco team.

Status
------
For two players who share one company and its money; both may build. Played
over the internet several times (over Radmin VPN), plus an automatic self
test with two running games before every version.
