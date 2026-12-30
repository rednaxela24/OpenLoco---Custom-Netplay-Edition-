# Changelog

Newest version first. Changes to plain OpenLoco are listed in the
[OpenLoco repository](https://github.com/OpenLoco/OpenLoco/blob/master/CHANGELOG.md).

## v1.1

### Multiplayer

- **The host's gameplay settings count for both players.** Before, each computer used its own
  settings, so different options (for example breakdowns or AI companies) led to desyncs that
  came back after every resync. Now the host's values apply and are greyed out in the options
  and cheat windows during the game.
- **Computer companies and build queries.** Before, using a build tool on a route a computer
  company had planned could make that company drop its plan on one computer only, which caused
  a desync. A price check now leaves their plans alone.
- **Joining on a bad line.** Before, the game could crash while joining, or the second player
  could appear in the game twice, when packets were lost, repeated or out of order. Joining now
  copes with this.
- **Packet checks.** Before, damaged, duplicated or oversized data from the network (including
  very long chat messages) could crash the game or run a command twice. Packets are now checked
  and bad ones are dropped.
- **Full speed with a covered window.** Before, on Windows 11 a covered or minimised window
  could run at about 32 instead of 40 ticks per second, which also slowed the other player
  down. The game now keeps its full speed.

### Fixes in the game itself

- **Ambient sound.** Before, ambient sounds could get mixed up after returning to the title
  screen. They are now stopped properly first.
- **Vehicles in curves.** Before, the track or road ahead could flicker over the front of a
  vehicle in curves. The front now stays visible.
- **People at stations.** Before, people waiting on the back platform could be drawn on top of
  the train. They now stay behind it.
- **Long buses in lists.** Before, the rear of long buses was cut off in the vehicle and station
  lists. They are now shown in full.

The network version is still 16, so 1.1 can join 1.0 and the other way round. Both players
should update anyway, because some fixes only work when both have them.

## v1.0

The first public version: **OpenLoco as it is, plus multiplayer.** Two players share one
company and one bank account and play together over the internet or a VPN. Game rules, windows
and graphics are those of plain OpenLoco. Network version 16.

Before that, we tested it over many weeks and quite a few evenings as a pair over the internet,
and tracked every desync we found down to its cause.

**Playing together**
- Start a server from the disk menu, join with the "Multiplayer Mode" bar on the title screen
  or from the command line (`host` / `join`). The last address is remembered.
- Mods the host uses come with the world automatically when joining.
- Fast forward works on both sides.
- Autosave every 5 minutes of real time instead of every game month.
- A message when the other player leaves or the connection drops.

**Network menu** (map button at the bottom right)
- Chat with history
- Map ping with the middle mouse button or Ctrl+click, with a marker in the world
- Jump to the other player, jump to the last ping
- Export all logs: one zip with everything needed to track down a bug
- Resynchronise with server

**Stability**
- Desyncs are detected by a world checksum after about a second, and the second player then
  fetches the world again automatically.
- Fixed many causes of desyncs, above all build previews that only one player sees but that
  changed the shared world (track, roads, stations, signals, fences, vehicles).
- The AI calculates the same on both computers.
- Order commands hit the right order even if the orders changed shortly before.
- Ships find their way to the dock around headlands too.
- Fixed several crashes, some of which also exist in original OpenLoco.
- A window that throws an error is closed instead of ending the whole game.
