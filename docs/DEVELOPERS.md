# For developers

How to build OpenLoco Multiplayer yourself, how the multiplayer works under the hood and how
to check whether your change introduces a desync. For everything about plain OpenLoco, the
[OpenLoco documentation](https://github.com/OpenLoco/OpenLoco) is the better source. We have
only changed what we had to.

## Building (Windows)

You need **Visual Studio 2022** with "Desktop development with C++". vcpkg fetches the
libraries (SDL3, libpng, OpenAL, yaml-cpp, fmt and so on) itself on the first configure,
which takes a while.

```
cmake --preset windows
cmake --build --preset windows-release
```

Or choose "Open a local folder" in Visual Studio, wait for CMake to finish, then open
`build\windows\openloco.sln`, pick **Release / x64** and build.

The result is in `build\windows\Release`:

- `OpenLoco.exe`: the game, without a console window
- `OpenLoco-Konsole.exe`: the same exe with a console window, handy for reading the logs live
  (`cmake/make-console-exe.ps1` creates it after every build)
- `data\`: has to sit next to the exe

**OpenAL as a DLL (optional, for the game zip).** OpenAL Soft is licensed under the LGPL. So
that players can replace the library, we ship it as `OpenAL32.dll`. Without the following
step OpenAL is simply linked statically, which is fine for development.

```
cd build\windows
_deps\vcpkg-src\vcpkg.exe install openal-soft:x64-windows-openal --classic ^
    --overlay-triplets=..\..\cmake\vcpkg-triplets --x-install-root=vcpkg_openal
```

Then configure again. CMake finds `build\windows\vcpkg_openal` and copies the DLL next to the
exe after building.

We have not tested systems other than Windows. The network code is platform neutral, but
exporting the logs only opens the file browser on Windows.

## How the multiplayer works

**Both computers calculate the whole world themselves.** Only the players' input goes over
the network, as the ordinary game commands ("build track here", "buy a locomotive") that
OpenLoco has anyway. A command given during tick *T* runs on both computers after the end of
tick *T*. Because the simulation is deterministic, both arrive at the same world.

This leads to the rules behind almost every bug we have had:

- **Simulation is not input.** Whatever follows from shared state in the same way on both
  computers (the AI, fences around fields, town growth) runs locally, wrapped in
  `GameCommands::WorldSimulationScope`. Sending it over the network would run it twice.
- **Previews ("ghosts") exist for one player only.** Whoever moves the track tool across the
  map sees a preview, the other player does not. So a preview must not change *anything* in
  the shared world: no occupation, no flag, no height. Most desync fixes in this project are
  places where it did.
- **A local price check must not change anything either.** Before a command goes to the host,
  the player's machine queries it for the price and the error message. Nobody else runs that
  query.
- **Settings that change the simulation come from the host.** Code that belongs to the
  simulation or to a game command asks `Network::isWorldRule()`, never `Config::get()`.
- **Local display is not game state.** Chat, ping marker, open windows: all of it exists on
  one computer only and is never stored in the world.

The host is the instance everyone synchronises against. If the other player's world drifts,
they get the whole world again.

### Where things are

| File | Purpose |
|---|---|
| `src/OpenLoco/src/Network/Network.cpp/.h` | Entry point: open a server, join, chat, ping, `kNetworkVersion` |
| `Network/NetworkServer.cpp`, `NetworkClient.cpp` | Distribute commands and run them in the right tick, joining, resync |
| `Network/NetworkConnection.cpp`, `Socket.cpp`, `Packet.h` | UDP, packet format, resending lost packets |
| `Network/WorldRules.cpp` | The gameplay settings that count for both players |
| `Network/DesyncGuard.cpp` | World checksum every 32 ticks, desync snapshots |
| `Network/DesyncReport.cpp` | "Export all logs" |
| `Network/SelfTest.cpp` | The automatic network test (see below) |
| `Network/MultiplayerVersion.h` | The version number on the title screen |
| `Map/TileManager.cpp` | Clears up left-over previews before every command |
| `OpenLoco.cpp` | Tick loop, keeping host and client together while fast forwarding |

### Network version

`kNetworkVersion` in `Network/Network.h` (currently **16**) decides who can play with whom. If
the packet format changes, **or** anything that makes the simulation calculate differently, it
has to go up. Otherwise two builds connect and then drift apart. The title screen shows it as
"(network N)" next to the version.

## Testing

### By hand, on one computer

Set `allow_multiple_instances: true` in `%AppData%\OpenLoco\openloco.yml`, then:

```
OpenLoco.exe host "C:\path\to\savegame.SV5"
OpenLoco.exe join 127.0.0.1
```

### Automatically: the self test

The game has a built-in self test. Host and client run on your computer, play through the
known desync cases and write save files that you can compare at the end. It needs
`allow_multiple_instances: true` as above.

Run these in `build\windows\Release`. Start the second command only once the host's log says
`Server opened`, otherwise the client gives up.

```
.\OpenLoco.exe host "C:\path\to\savegame.SV5" --selftest 0
.\OpenLoco.exe join 127.0.0.1 --selftest 0
```

The number is the length of an extra fast-forward run in ticks, after the fixed test steps
(0 = none, about 17,000 ticks are one game year). Give both sides the same number. Use a save
game in which your company already has some track and a few vehicles, so that the signal,
station and order cases run too. A run takes about ten minutes, and both windows close by
themselves. The test works in your normal user folder and may delete autosaves.

It checks, among other things, that station and signal previews leave nothing behind, that a
car can be sold while the other player has the train open, that order commands with an
outdated position still hit the right order, and that a deliberately injected desync is
detected and repaired by a resync.

**Reading the result.** Look at both logs in `%AppData%\OpenLoco\logs`. A run passes if:

- each log ends with `SELFTEST-SUMMARY: role=host passed=N failed=0 end=done` (or
  `role=client`)
- the `CMD-EXEC server:` lines of the host and the `CMD-EXEC client:` lines of the client
  agree in index, command, tick, company and result

It fails if any of these appear:

- `SELFTEST-RESULT: ... FAIL`
- no `SELFTEST-SUMMARY` line, `failed` above 0, or an `end` other than `done` (for example
  `end=watchdog`)
- `CMD-MISMATCH` or `CRASH`
- `NET-DESYNC` or `AUTO-RESYNC` **before** the deliberate desync, which is marked by
  `SELFTEST: injecting a desync` or by sending `'SELFTEST host DESYNC-INJECT'`. After that
  line both are expected.

Both sides also save the world at the same tick to
`%AppData%\OpenLoco\save\selftest\selftest_checkpoint_host.SV5` / `..._client.SV5` and
`selftest_final_host.SV5` / `..._client.SV5`. Compare each pair with the built-in tool:

```
.\OpenLoco-Konsole.exe compare -a host.SV5 client.SV5
```

Some differences are normal, because a few fields only describe one player's own screen
(camera, animation frame counters, name label frames, the local random number generator).

### Environment variables for testing

Set them in the PowerShell window before you start that side, for example
`$env:OPENLOCO_QUERY_CHECK = "1"`.

| Variable | Effect |
|---|---|
| `OPENLOCO_QUERY_CHECK=1` | Compares the whole world before and after every local query and logs `QUERY-LEAK` if anything changed |
| `OPENLOCO_RULES_FLIP=<number>` | Inverts gameplay settings on this instance only (bit mask, `0xFF` = all of them). Both sides share one `openloco.yml`; this gives them different settings. The host's must count |
| `OPENLOCO_SELFTEST_LIMIT=<seconds>` | Time limit of the self test, for slow machines. Default: 660 plus soak ticks / 50 |
| `OPENLOCO_NET_SEQ_START=<number>` | First packet number. `65000` makes the run pass the 16-bit overflow within seconds |

## Reading logs

Logs are in `%AppData%\OpenLoco\logs`. Every multiplayer line has a fixed prefix you can
search for:

| Prefix | Meaning |
|---|---|
| `MP-VERSION` | Version and network version, first lines of every log |
| `CMD-EXEC` | A command ran, with tick, result, money and element count. For a desync, put the lines of both logs side by side |
| `CMD-MISMATCH` | The same command cost a different amount on the two sides |
| `CMD-DROP` | A game command arrived twice and was dropped |
| `NET-WORLDSUM` | The world checksums differ: a desync |
| `NET-RULES` | The gameplay settings this game runs with |
| `NET-XFER` | Transfer of the world when joining or resyncing |
| `NET-BAD-PACKET` | A damaged packet was rejected |
| `NET-DIAG` | State of the connection every 10 s |
| `NET-BYE` | A player left the game on purpose |
| `GHOST-SWEEP`, `GHOST-STRAY` | Left-over previews were cleared up |
| `RNG-LEAK` | A command used the shared random number generator during a local query: almost certainly a desync later on |
| `QUERY-LEAK` | A local query changed the world (only with `OPENLOCO_QUERY_CHECK`) |
| `TICK-SLOW` | A tick took unusually long |
| `DESYNC-REPORT` | "Export all logs" was used |
| `MOD-PACK`, `MOD-JOIN-FAILED` | Mods sent along when joining, or why one is missing |
| `SHIP-PATH` | A ship finds no water route to its destination |
| `WINDOW-CRASH` | A window threw an exception and was closed instead of ending the game |
| `CRASH-STACK`, `HANG-STACK` | Stack trace after a crash, or while the game hangs |
| `SAVE-FAILED` | Saving failed (for example a folder without write permission) |
| `SELFTEST-RESULT`, `SELFTEST-SUMMARY` | Results of the self test |

For very detailed debugging there is `networkDesyncTrace: true` in `openloco.yml`, which logs
every tick. It slows the game down noticeably, so only switch it on while searching.

## Contributing

- Code comments in English, and explain *why*, not *what*. Places that only go wrong in
  multiplayer especially need an explanation.
- New log output gets its own prefix in the style of the table above.
- Please run the self test once before opening a pull request.
- This project is plain OpenLoco plus multiplayer. New game features belong to
  [OpenLoco](https://github.com/OpenLoco/OpenLoco) itself. The job here is to keep playing
  together stable.
