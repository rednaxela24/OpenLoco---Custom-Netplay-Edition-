# Building from source (Windows)

You need **Visual Studio 2022** with the workload "Desktop development with C++". CMake is part of it. The
libraries (SDL3, libpng, OpenAL, yaml-cpp, fmt and others) are downloaded and built by vcpkg on the first run,
which takes a while.

```
cd engine
cmake --preset windows
cmake --build --preset windows-release
```

`OpenLoco.exe` and its `data` folder are then in the build folder of the preset (see `CMakePresets.json`). For
everything about plain OpenLoco, including Linux and macOS, see [README-OpenLoco.md](../engine/README-OpenLoco.md).
Only Windows is tested for this edition.

The redrawn graphics are not in the repository, because they are too large. Copy the folder `hd` from a
[release](../../../releases/latest) next to your `OpenLoco.exe`. Without it the game uses the original graphics.

## Trying the multiplayer on one computer

Set `allow_multiple_instances: true` in `%AppData%\OpenLoco\openloco.yml`, then:

```
OpenLoco.exe host "C:\path\to\save.SV5"
OpenLoco.exe join 127.0.0.1
```

With `--selftest 0` at the end of both lines the two games play through the known desync cases by themselves and
save both worlds at the same tick. `openloco compare -a host.SV5 guest.SV5` then shows whether they are equal.

## Where things are

| Path | What it does |
|---|---|
| `engine/src/OpenLoco/src/Network/` | Multiplayer: server, client, packets, desync detection, self test |
| `engine/src/OpenLoco/src/Network/WorldRules.*` | The host's settings that count for both players |
| `engine/src/OpenLoco/src/Graphics/HdSprites.*` | Optional redrawn graphics from the folder `hd` |
| `engine/src/OpenLoco/src/Graphics/DayNight.*`, `Weather.*`, `Lights.*` | Day and night, weather, lights |
| `engine/src/OpenLoco/src/Ui/Windows/RouteManager.cpp`, `SearchWindow.cpp` | Route manager, search |
| `mods/custom-buildings/` | Own building objects and the tools that make them |

## Rules for the network code

- Both computers calculate the whole world. Only player actions are sent, and both sides run them at the same tick.
- Construction previews and price queries exist on one computer only and must never change the shared world. Run
  with `OPENLOCO_QUERY_CHECK=1` to test that: any `QUERY-LEAK` line in the log is a future desync.
- The simulation must not read a local setting. Ask `Network::isWorldRule()` instead.
- A change to the packets or to the simulation needs a new `kNetworkVersion`.
