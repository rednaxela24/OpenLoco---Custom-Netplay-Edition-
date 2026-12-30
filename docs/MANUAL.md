# Manual

The long version of what the [README](../README.md) only says briefly: installation,
connecting, the features in the game and what to do when something goes wrong. A short
offline version comes with every download as `README.txt`.

## Installation

**Both** players do this.

### What you need

- **Windows 10 or 11** (64-bit). We have not tested other systems.
- **Chris Sawyer's Locomotion** from [Steam](https://store.steampowered.com/app/356430/) or
  [GOG](https://www.gog.com/game/chris_sawyers_locomotion), installed as usual. OpenLoco needs
  its graphics and sounds. You never have to start Locomotion itself, it only has to be on
  your hard disk.

### Download and start

1. On the right-hand side of the project page, click
   [**Releases**](https://github.com/rednaxela24/OpenLoco-Multiplayer/releases) and download
   `OpenLoco-Multiplayer-…-Windows-x64.zip` from the latest version.
2. Right-click the zip, choose **"Extract All…"** and unpack it, for example to `C:\Games\`.
   Do not start the game from inside the zip, that does not work.
3. In the unpacked folder, double-click **`OpenLoco.exe`**.
4. If Windows says "Windows protected your PC", click **"More info"** and then **"Run
   anyway"**. This happens because the program is not signed by a large company.
5. On the very first start the game looks for your Locomotion. If it cannot find it, a window
   opens: choose the folder Locomotion is installed in. On Steam you find it like this:
   right-click Locomotion → **Manage** → **Browse local files**.
6. The version is shown at the bottom left of the title screen. **Compare yours.** The network
   number in brackets must be the same, otherwise you cannot connect. Best use the same
   version.

Your settings are stored in `%AppData%\OpenLoco\openloco.yml`, save games in
`%AppData%\OpenLoco\save`.

---

## Starting a multiplayer game

One of you is the **host**: the game is opened on their computer. The other one is the
**second player** and connects to the host. It does not matter who hosts; pick the one with
the better internet connection.

### Connecting (once)

For your computers to find each other over the internet, a free VPN is the easiest way. We
use **Radmin VPN**, so you do not have to change anything on your router.

1. Both download [Radmin VPN](https://www.radmin-vpn.com/) and install it.
2. **Host:** in Radmin, choose **"Network"** → **"Create New Network"**, make up a name and a
   password and send them to the second player.
3. **Second player:** in Radmin, choose **"Network"** → **"Join Existing Network"** and enter
   the name and password.
4. The host's address is shown at the top of the Radmin window, a number like
   **`26.123.45.67`**. The host sends it to the second player.

It also works without a VPN: the host then has to forward **UDP port 11754** on their router
to their computer and give the second player their public IP address.

### Host: open the game

1. Start a game from the title screen, for example pick a scenario with **"Start New Game"**
   or load a save game.
2. Once the map is there, click the **disk icon at the top left** and choose
   **"Start Server"**.
3. If Windows asks whether OpenLoco may access the network, tick **"Private networks"** and
   click **"Allow access"**. Without this nobody can get in.
4. Now wait for the second player. You may start playing in the meantime.

### Second player: join

1. Start OpenLoco. On the title screen, click the **"Multiplayer Mode"** bar below the large
   round buttons.
2. Type the host's address (for example `26.123.45.67`) and press **Enter**.
3. Wait a few seconds until the game has loaded the world from the host.

From now on you are in the same world and the same company. Both of you can build, buy
vehicles and set orders, and you share the money. Next time the last address is already
filled in.

**Gameplay settings:** the host's settings count for both players, for example vehicle
breakdowns and AI companies. They are fixed when the server opens and greyed out in the
options while you play. Your own settings file is not changed. This needs version 1.1 on both
sides. If one of you still uses 1.0, make sure `companyAIDisabled` and `breakdowns_disabled`
in `openloco.yml` are the same for both, or your worlds will drift apart.

**The command line** works too:

```
OpenLoco.exe host "C:\path\to\scenario.SC5"
OpenLoco.exe join 26.123.45.67
```

### Common problems

| Problem | Solution |
|---|---|
| The second player cannot get in, nothing happens | Check the Windows firewall on the host's computer (see "Host: open the game", step 3). Are you both connected in Radmin? |
| The connection is refused | Compare the version at the bottom left of the title screen. The network number must match. |
| The game cannot find Locomotion | Is Locomotion really installed? Choose the installation folder in the folder window. |
| A red "DESYNC" next to the date | Wait a moment, it usually fixes itself. Otherwise see [When something goes wrong](#when-something-goes-wrong). |

---

## In the game

Everything OpenLoco can do, plus a few things you need when there are two of you. Most of
them are in the **network menu**: click the map button in the time panel at the bottom right.

| What | Where | What for |
|---|---|---|
| Send Message | Network menu | Appears at the top centre of the other player's screen |
| Chat history | Network menu | The last 100 messages |
| Map ping | Middle mouse button on the map (or Ctrl + left click) | Marks a spot for the other player |
| Jump to the last ping | Network menu | Moves the camera to the ping |
| Jump to the other player | Network menu | Shows where the other player is looking |
| Export all logs | Network menu | Packs everything for a bug report into a zip |
| Resynchronise with server | Network menu (second player only) | Fetches a fresh copy of the world from the host |

Also:

- **Fast forward** works on both sides. The game makes sure nobody runs ahead.
- **Saving** is possible for both of you at any time, and each gets their own copy of the same
  world. The game saves automatically every 5 minutes.
- **Next to the date** your ping flashes up every few seconds. Yellow with a number means one
  side is a few ticks behind. That is harmless and catches up by itself.
- **If one of you leaves**, the other gets a message. If the host leaves, the world stays open
  for the second player and can still be saved.

---

## When something goes wrong

**A red "DESYNC" next to the date** means your two worlds have drifted apart. The game notices
this after about a second and automatically fetches a fresh copy from the host for the second
player. There is a short pause, then you carry on. If that does not work, just click the red
"DESYNC".

**If you want to help find the bug:** both of you choose **"Export all logs"** in the network
menu (this also works after the game). The game packs the logs and the save games from the
moment of the desync into a zip and shows it in Explorer. Open an
[issue](https://github.com/rednaxela24/OpenLoco-Multiplayer/issues) and attach **both** zips.
A desync can only be found by comparing them.

**Want to read the logs live?** Start `OpenLoco-Konsole.exe` instead of `OpenLoco.exe`. It is
the same game, just with a console window next to it.
