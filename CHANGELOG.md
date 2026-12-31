# Changelog

All players need the same version.

## Unreleased

## v5.1 - 2026-12-30

- Fixed a desync: using a build tool on a route an AI company had planned could make that company drop its plan on one computer only.
- The game starts with the original graphics now. You can switch to HD in Options > Rendering > Graphics, no restart needed. If you had HD on in 5.0, it stays on.
- `README.txt` in the zip is a full English manual now. `LIESMICH.txt` is the German one.

## v5.0 - 2026-12-30

- Redrawn graphics in double resolution: 165 vehicles, 76 buildings, 39 trees, 22 industries, plus bridges, stations, airports, harbours, roads and terrain. They are in the zip, so it is about 100 MB now.
- Many houses have several designs, so towns no longer look the same.
- Trucks show how full they are, and four of the buses show their line number.
- Night: windows light up one by one, sunrise and sunset, reflections on the water, lights on aircraft and runways.
- Rain and snow. Both players see the same weather, and you can turn it off in the view menu.
- Search with Ctrl+F for towns, stations, industries and your vehicles.
- Route manager: profit per line.
- Town window: list of all stations in the town, remove several at once.
- Cinema mode (F11), the camera follows a vehicle.
- Station names no longer overlap when you zoom out.
- Fixed a common desync: AI companies, breakdowns, town growth and some other settings were taken from each player's own options. The host's settings count now.
- Fixed a crash when joining on a bad connection.
- Fixed a player showing up twice after joining.
- The game no longer slows down in the background on Windows 11.
- Fixed the freeze on every autosave and made scrolling smoother.
- Fixed a hang that sometimes happened at startup.
- Fixed vehicles being cut off in curves and long buses in the vehicle list.
- Fixed passengers standing inside trains at stations.

## v4.14 - 2026-12-10

- Vehicles have proper headlights and tail lights. Where they are and how many depends on the model.
- Trains light up the track in front of them, buses and trucks the road.
- Lights no longer shine through hills, tunnels and station roofs.
- The lamp positions of all 207 models are in `data\vehicle-lights.yml`. You can edit the file while the game is running.

## v4.13 - 2026-12-10

- Everything is under the MIT licence now, including the multiplayer mode.
- "Day and night" is marked as experimental, the lights are not finished yet.

## v4.12 - 2026-12-05

- Fixed a host crash when a player joined or left.
- Damaged packets are dropped. Before, one could crash the game while joining.
- A command that arrives twice only runs once.
- "Replace with new model" no longer buys the new vehicle if the old one can't be sold.
- The expense warning only counts what was really spent.
- The route manager button opens a menu with one entry per vehicle type.
- Route manager: the selection is cleared when you open the window again.

## v4.11 - 2026-12-01

- Fixed two desyncs caused by build previews (placing buses and trucks, track next to farm fields).
- Clone a vehicle without its orders.
- Move the map with WASD (Options > Controls).
- Jukebox: list, play and delete your own songs.

## v4.10 - 2026-11-29

- Fixed deleting and moving orders quickly. It could hit the wrong order, break the list or freeze the game.
- Type in how much you want to borrow or pay back.
- The expense warning is just a short message now, once a month at most.
- No more console window. Start `OpenLoco-Konsole.exe` if you want to see the log.
- "Export all logs" in the map menu puts logs and desync saves into one zip.
- Fixed headlights shining through bridges and other wagons.
- The save dialog of the second player no longer opens in `C:\`.

## v4.9 - 2026-11-27

- New window to manage the orders of all your vehicles, with a filter for each vehicle type.
- Delete the orders of several vehicles at once.
- Copy the orders of one vehicle to others. Ctrl+click picks the one to copy from.

## v4.8 - 2026-11-27

- Type in your loan instead of clicking "+" a hundred times.
- The finance window shows the maximum loan and how much is left.
- "Repay loan automatically" was only set on one computer, now it is set on both.

## v4.7 - 2026-11-27

- Night lights look like light now, not like bright discs.
- Lights no longer shine through houses and vehicles.
- Window lights are on the right house.
- The headlight is at the front of the train again.
- If the game hangs for 10 seconds, the log shows where.
- Fixed AI companies checking building sites outside the map.

## v4.6 - 2026-11-27

- Headquarters have a fixed base price that goes up over the years.
- From level 3 on, headquarters cost money every month.

## v4.5 - 2026-11-27

- Headquarters are a lot more expensive.
- About two out of three houses have lit windows at night.
- The changelog is included in the zip.

## v4.4 - 2026-11-27

- Signals show a red or green light at night.
- Level crossings flash red when a train is coming.

## v4.3 - 2026-11-27

- Headlights for trains, buses and trucks.
- Lit windows in passenger and mail cars.
- Aircraft have a white light.

## v4.2 - 2026-11-27

- Street lights, stations, airports, harbours and headquarters are lit at night.

## v4.1 - 2026-11-27

- Day and night. Turn it on in the view menu (the eye). A cycle takes 30 days in the game, you can change that with `dayNightCycleDays` in `openloco.yml`.
- It only changes how the game looks, so each player can turn it on or off.

## v4.0 - 2026-11-26

- Fixed a desync: a build preview on a route an AI company had planned made that company take another route on one computer only.
- Fixed placing aircraft and ships, which sometimes failed for the second player.
- Leftover build previews are cleaned up.
- Map ping with the middle mouse button. It shows up as a pin on the map.
- Balance per player: who built, bought and sold what.
- Short message when the other player buys or sells something or changes the loan.
- Headquarters give bonuses in their town (cheaper building, more money for cargo, better rating, faster growth) and level up with your company. They cost four times as much.
- Food plants belong to made-up supermarket chains with their own names and colours.
- The host can open the router port with UPnP. Off by default.
- No more error windows for things the other player did.
- Icons in the map menu.
- `OpenAL32.dll` is a separate file now and has to be next to the exe.

## v3.9 - 2026-11-23

- Map ping with Ctrl+click.
- Jump to where the other player is looking.
- Chat history.
- Desync report from the map menu, with logs and saves in one zip.
- Desyncs are found earlier.

## v3.8 - 2026-11-21

- Joining and resyncing is much faster. The host only sends the mods the other player doesn't have.
- Mod manager on the title screen.
- Chat messages show up on the other player's screen.
- New icons in the station menu.
- Fixed a crash when sending a message to a player without a company.
- Fixed old autosaves being deleted every few seconds after a lost connection.
- The last server address is remembered.

## v3.7 - 2026-11-20

- Copy the orders of another vehicle.
- Replace a vehicle with a newer model. Orders and colours are kept. Doesn't work for trains.
- Ships find their way around land. If they can't reach a harbour, you get a message.
- Use your own vehicles (mods) in scenarios. The other player gets them from the host.
- Rename the towns of a scenario.

## v3.6 - 2026-11-20

- New icon for the station button.

## v3.5 - 2026-11-20

- Choose between station, tram stop, bus stop and truck stop when building.
- Real town names for new maps, or import your own list.
- Import songs from the options.
- Newspaper message when the other player leaves.
- Fixed a desync when the expense warning stayed open for too long.
- Fixed the second player freezing after about 55 minutes.
- Fixed the import dialog getting stuck in fullscreen.

## v3.4 - 2026-11-20

- Toolbar button for stations and stops.
- Import songs from the music window (MP3, WAV, M4A, WMA, FLAC).
- Quit, save and load work in multiplayer.
- New vehicles show up in the vehicle list right away.
- Fixed a crash when moving orders up or down.
- Fixed the music and desync folders being created in the wrong place.

## v3.3 - 2026-11-19

- Add your own music in `%AppData%\OpenLoco\music`.
- Warning before big expenses.
- Desyncs are found after about a second and fixed automatically.
- An error in a window closes that window and not the whole game.
- Open dialogs no longer drop the connection.
- Build and remove track with Ins and Del.
- Player names.
- Autosave every 5 minutes in multiplayer.
- Fixed a crash when a save could not be written.

## v3.2 - 2026-11-19

- Multiplayer is on by default, no need to edit `openloco.yml`.

## v3.1 - 2026-11-19

- First release with a version number. It is shown on the title screen.
- Fixed a desync when both players build signals on the same track.
- Fixed `openloco.exe host <save>` loading the title screen map instead of the save.
