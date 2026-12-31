<div align="center">

# OpenLoco Netplay Edition

**Chris Sawyer's Locomotion, online, with a friend. One world, one company, one bank account.**

https://github.com/user-attachments/assets/5ab1aa7f-13fa-4612-b497-794be6afe8d0

**[Pick your version and download](#pick-your-version)** ·
[Trailer in full resolution](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-/releases/download/v5.0/OpenLoco-5.0-Trailer.mp4) ·
[Get started](#get-started) ·
[What's new](CHANGELOG.md) ·
[Deutsch](README.de.md)

</div>

OpenLoco Netplay Edition is a fan-made version of [OpenLoco](https://github.com/OpenLoco/OpenLoco), the open
source remake of *Chris Sawyer's Locomotion*, with a working multiplayer mode for two players. You build in the
same world at the same time and share one company. Day and night, weather, a few tools for big networks and
optional redrawn graphics come on top. It is free, and it still plays like Locomotion.

## Pick your version

| | **Netplay Edition 5.1** | **Multiplayer only 1.1** |
|---|:---:|:---:|
| **Made for you if** | you want the extras too | you want Locomotion as it is, just for two |
| Two players, one company, chat, map pings | ✓ | ✓ |
| Day and night, weather | ✓ | |
| Route manager, search, renewing vehicles | ✓ | |
| Optional HD graphics | ✓ | |
| **Download** | **[Version 5.1](../../releases/latest)** (103 MB) | **[Version 1.1](../../releases/tag/v1.1)** (13 MB) |
| Page and source code | this page (branch `main`) | [branch `multiplayer-only`](../../tree/multiplayer-only) |

Not sure? Take the Netplay Edition. It starts with the original graphics, and the extras stay out of your way. Both of
you need the same version, the two cannot play with each other.

## Play together

![Two screens side by side: the host lays track from the left, the guest from the right, they meet in the middle and the first train runs over the new line on both screens](docs/images/build-together.webp)

*Left the host, right the guest. Both lay track towards each other, and every piece appears on both screens at
the same moment.*

One of you connects the coal mine while the other sets up buses in town or cleans up the timetables. Nobody has
to approve anything, and every purchase comes out of the same account.

- One shared company and one shared bank account
- Build, buy and manage at the same time
- Fast forward together, nobody runs ahead
- Chat with history (**F1**) and map pings (**middle mouse button**)
- A button that takes you to the spot the other player is looking at
- A balance per player, so you both know where the money went
- Autosave during network games, and a message when someone leaves

<img src="docs/images/ping.png" width="480" alt="A map ping from the other player: a yellow pin next to the track and a note at the top of the screen">

### Made for real internet connections

Both computers calculate the whole world, and only your actions travel over the network. That is quick, but it
only works if both worlds stay exactly the same. A lot of work went into that:

- **The host's rules count for both.** Breakdowns, computer companies, town growth and other settings that change
  the simulation come from the host.
- **Bad lines are fine.** We test with 8 % packet loss, up to 150 ms delay and duplicated packets.
- **If the worlds ever differ,** the game notices within about a second and fetches a fresh copy from the host.

## What else is in it

### Day turns into night

![The same town from afternoon to night: the light turns golden, then blue, and the windows light up one by one](docs/images/day-night.webp)

In the evening, windows light up one by one in houses, trains and buses. Headlights shine on the track, street
lamps are reflected in the water, and in the morning the light turns pink before the day begins.

### Rain and snow

![The same refinery by day, at night and in winter](docs/images/refinery-day-night-winter.jpg)

Rain makes the roads wet, and you can hear it. Snow settles on roofs, trees and fields and melts in spring. Both
players see the same weather.

### Optional: everything redrawn at twice the resolution

The game starts with the original graphics you know. If you like, switch to the redrawn set in the options at any
time: 165 vehicles, 76 buildings, 39 trees and 22 industries, plus bridges, stations, airports, harbours and the
ground. Each player decides for themselves, and old saves work with both. I designed the look together with the AI,
[more on that below](#how-it-came-about).

| | | |
|:---:|:---:|:---:|
| ![An oil platform with derricks and cranes](docs/images/hd-oil-platform.webp) | ![A harbour with a hovercraft](docs/images/hd-harbour.webp) | ![A train in company colours on a viaduct](docs/images/hd-viaduct.webp) |
| Oil platform | Harbour | Viaduct |
| ![Two stone windmills](docs/images/hd-windmills.webp) | ![A steelworks with blast furnaces](docs/images/hd-steelworks.webp) | ![Brick houses next to a brewery](docs/images/hd-old-town.webp) |
| Windmills | Steelworks | Old town |

### Less clicking, more building

![The route manager: all buses with orders and profit in one list](docs/images/route-manager.webp)

- **Route manager:** all vehicles of one kind with their orders and profit. Copy a route to many vehicles or
  delete several at once.
- **Search with Ctrl+F:** find towns, stops, industries and your own vehicles, and jump there.
- **Renew vehicles:** replace a vehicle with a newer model and keep its orders and colours.
- **Cinema mode with F11:** the toolbars disappear and the camera rides along with a vehicle.
- **Headquarters with benefits:** five levels that make building cheaper in its town and pay more for cargo.
- **Loans by amount, your own music, your own town names,** and moving the map with W A S D.

## Get started

You need Windows 10 or 11 (64 bit) and the original *Chris Sawyer's Locomotion*, for example from
[Steam](https://store.steampowered.com/app/356430/) or
[GOG](https://www.gog.com/game/chris_sawyers_locomotion). It only has to be installed, you never start it.

1. **Download and extract.** Get the zip from [Releases](../../releases/latest), extract all of it and run
   `OpenLoco.exe`. On the first start the game may ask for the folder of the original. Windows may warn about an
   unknown publisher, because the program is not signed: "More info", then "Run anyway".
2. **Prepare the connection.** The easiest way is a shared VPN such as [Radmin VPN](https://www.radmin-vpn.com/) or
   [Tailscale](https://tailscale.com/). Without one, the host needs **UDP port 11754** open. The game can ask the
   router to do that (map menu at the bottom right, "Open router port (UPnP)").
3. **Host:** start or load a game, click the disk icon at the top left and choose **"Start Server"**.
4. **Guest:** click **"Multiplayer Mode"** on the title screen and enter the host's address. A few seconds later
   you are in the same world.

Both players need the **same version**. It is shown at the bottom left of the title screen.

![The title screen with the version at the bottom left and "Multiplayer Mode" below the four icons](docs/images/title-screen.png)

The full manual, with all functions and help for connection problems, is in every download as `README.txt`.

## How it came about

Hi, I'm Alexander, and I have been a big Locomotion fan for years. A stable multiplayer mode has been on many
wish lists for a long time, and OpenLoco already contained a first experimental network part. It was not enough
to actually play, because the two worlds drifted apart after a short while. After waiting for about two years, I
started on it myself.

To be honest: my own programming skills would not have taken me far. I built this together with Claude Code, so a
large part of the code is AI generated. Behind it are countless evenings of testing over the internet. Every desync
we found was traced back to its cause, and many of the features above started as a wish on one of those evenings.

The redrawn graphics are teamwork too, and I co-designed them. How things should look was my decision: muted colours
instead of a toy look, weathered but not rusty, towns that do not all look the same, and small things like load straps
on the trucks. Whatever did not fit Locomotion went back and was made again. The models and pictures themselves were
then made with AI-written scripts.

**Found a bug, or want to tell me how your game went?** [Open an issue](../../issues), in English or German.
If something went wrong in a network game, "Export all logs" in the map menu creates the files that help most.

## Building from source

See [docs/BUILDING.md](docs/BUILDING.md).

## Licence and thanks

OpenLoco Netplay Edition is released under the [MIT licence](LICENSE), including the multiplayer mode and all
additions.

By far the largest part of the code comes from the **OpenLoco team**, who have been rebuilding Locomotion function
by function since 2018. Without their work this project would not exist. Thank you! Everyone who contributed is
listed in [engine/CONTRIBUTORS.md](engine/CONTRIBUTORS.md).

This is an independent community project and not an official part of OpenLoco. *Chris Sawyer's Locomotion* is a game
by Chris Sawyer. The original game data is not included and has to be bought.
