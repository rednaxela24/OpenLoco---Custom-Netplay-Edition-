<div align="center">

# OpenLoco Multiplayer

**Chris Sawyer's Locomotion for two, over the internet. Nothing else changed.**

![Two screens side by side: the host lays track from the left, the guest from the right, they meet in the middle and the first train runs over the new line on both screens](docs/images/build-together.webp)

*Left the host, right the guest. Both lay track towards each other, and every piece appears on both screens at the
same moment.*

**[Download version 1.1](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-/releases/tag/v1.1)** ·
[Get started](#get-started) ·
[Manual](docs/MANUAL.md) ·
[What's new](CHANGELOG.md) ·
[For developers](docs/DEVELOPERS.md)

</div>

> This is the **multiplayer-only** version. The one with day and night, weather and HD graphics is on the
> [main page](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-#pick-your-version), where you can compare the two.

OpenLoco Multiplayer is [OpenLoco](https://github.com/OpenLoco/OpenLoco), the open source remake of *Chris Sawyer's
Locomotion*, with a working multiplayer mode for two players. You build in the same world at the same time and share
one company and one bank account. The rules, the windows and the graphics are the ones you know. It is free.

> **New in 1.1:** fewer desyncs, joining works on bad connections, and a handful of fixes in the game itself. No
> extras, on purpose. See [what's new](CHANGELOG.md).

## What you get

- **One company, two players.** One of you connects the coal mine while the other sets up buses in town. Nobody has
  to approve anything, and every purchase comes out of the same account.
- **Fast forward together.** Either of you can speed up the game, and nobody runs ahead.
- **Chat** with history. Press **F1**.
- **Map pings.** Click the map with the **middle mouse button** and the other player sees a marker there. A menu item
  takes you to the ping, or to the spot the other player is looking at.
- **Your mods come along.** Custom vehicles the host uses are sent to the guest when joining.
- **Autosave during network games.** Each of you can also save a copy of the world at any time.
- **No silent goodbyes.** You get a message when the other player leaves or the connection breaks.

<img src="docs/images/ping.png" width="480" alt="A map ping from the other player: a marker next to the track and a note at the top of the screen">

### Made for real internet connections

Both computers calculate the whole world, and only your actions travel over the network. That is quick, but it only
works if both worlds stay exactly the same. A lot of work went into that:

- **The host's settings count for both.** Breakdowns, computer companies and other settings that change the
  simulation come from the host.
- **Bad lines are fine.** We test with 8 % packet loss, up to 150 ms delay and duplicated packets.
- **If the worlds ever differ,** the game notices within about a second and fetches a fresh copy from the host.

## Get started

You need Windows 10 or 11 (64 bit) and the original *Chris Sawyer's Locomotion*, for example from
[Steam](https://store.steampowered.com/app/356430/) or
[GOG](https://www.gog.com/game/chris_sawyers_locomotion). It only has to be installed, you never start it.

**1. Download and extract.** Get the zip of [version 1.1](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-/releases/tag/v1.1), extract all of it
and run `OpenLoco.exe`. On the first start the game may ask for the folder of the original. Windows may warn about an unknown
publisher, because the program is not signed: "More info", then "Run anyway".

**2. Prepare the connection.** The easiest way is a shared VPN such as [Radmin VPN](https://www.radmin-vpn.com/) or
[Tailscale](https://tailscale.com/): both of you join the same network, and the host passes on the address shown
there. Without a VPN the host forwards **UDP port 11754** in the router and passes on the public IPv4 address.

**3. Host:** start or load a game, click the disk icon at the top left and choose **"Start Server"**. If the Windows
firewall asks, allow access.

![The disk menu with "Start Server"](docs/images/start-server.png)

**4. Guest:** click **"Multiplayer Mode"** on the title screen, enter the host's address and press Enter. A few
seconds later you are in the same world.

![The title screen with the version at the bottom left and "Multiplayer Mode" below the four icons](docs/images/title-screen.png)

Both players need the **same version**. It is shown at the bottom left of the title screen. If you prefer the command
line:

```
OpenLoco.exe host "C:\Path\to\Game.SV5"
OpenLoco.exe join 26.123.45.67
```

The [manual](docs/MANUAL.md) explains everything step by step and helps if the connection fails.

## Would you like more?

The [OpenLoco Netplay Edition](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-) has the same
multiplayer mode plus day and night, rain and snow, a route manager, search, a cinema mode and optional redrawn
graphics.

| | OpenLoco Multiplayer | Netplay Edition |
|---|:---:|:---:|
| Two players, one company | ✓ | ✓ |
| Chat, map pings, fast forward together | ✓ | ✓ |
| Rules and windows as in OpenLoco | ✓ | with additions |
| Day and night, weather | | ✓ |
| Route manager, search, renewing vehicles | | ✓ |
| Optional graphics at twice the resolution | | ✓ |

The two editions cannot play with each other, so choose the same one.

## Bugs, ideas, code

Bug reports and ideas are welcome as an [issue](https://github.com/rednaxela24/OpenLoco---Custom-Netplay-Edition-/issues), in English or German. If the two worlds drifted apart,
please choose "Export all logs" in the network menu (map button at the bottom right) on **both** computers and attach
both zips. A desync can only be found by comparing the two sides.

The multiplayer code is in [src/OpenLoco/src/Network/](src/OpenLoco/src/Network/). How to build it, how it works and
how the built-in self test runs two copies of the game against each other is in
[docs/DEVELOPERS.md](docs/DEVELOPERS.md). The code is there for everyone, and gladly for the OpenLoco team too.

## How it came about

Hi, I'm Alexander, and I have been a big Locomotion fan for years. A stable multiplayer mode has been on many wish
lists for a long time, and OpenLoco already contained a first experimental network part. It was not enough to actually
play, because the two worlds drifted apart after a short while. After waiting for about two years, I started on it
myself.

To be honest: my own programming skills would not have taken me far. I built this together with Claude Code, so a
large part of the code is AI generated. Behind it are countless evenings of testing over the internet, and every
desync we found was traced back to its cause.

## Licence and thanks

OpenLoco Multiplayer is released under the [MIT licence](LICENSE).

By far the largest part of the code comes from the **OpenLoco team**, who have been rebuilding Locomotion function by
function since 2018. Without their work this project would not exist. Thank you! Everyone who contributed is listed in
[CONTRIBUTORS.md](CONTRIBUTORS.md).

This is an independent community project and not an official part of OpenLoco. *Chris Sawyer's Locomotion* is a game by
Chris Sawyer. The original game data is not included and has to be bought.
