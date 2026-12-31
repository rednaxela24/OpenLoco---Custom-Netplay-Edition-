# Changelog

All players need the same version. Changes to plain OpenLoco are in the
[OpenLoco repository](https://github.com/OpenLoco/OpenLoco/blob/master/CHANGELOG.md).

## v1.1

Bug fixes only, nothing new.

- Fixed a desync: using a build tool on a route an AI company had planned could make that company drop its plan on one computer only.
- The host's settings count for both players now. Different options used to cause desyncs that came back after every resync.
- Fixed a crash when joining on a bad connection, and players showing up twice.
- Damaged or duplicated packets can't crash the game or run a command twice anymore.
- The game no longer slows down on Windows 11 when the window is covered.
- Fixed vehicles being cut off in curves.
- Fixed waiting passengers being drawn on top of trains.
- Fixed long buses being cut off in the vehicle and station lists.
- Fixed ambient sounds getting mixed up after going back to the title screen.

## v1.0

First public version. OpenLoco plus multiplayer for two players, nothing else changed.

- Two players share one company and one bank account.
- Start a server from the disk menu, join from the title screen or the command line.
- Chat, map pings, jump to the other player.
- Fast forward for both.
- Mods from the host are sent to the other player when joining.
- Desyncs are found after about a second and fixed automatically.
- "Export all logs" puts everything needed for a bug report into one zip.
- Autosave every 5 minutes.
