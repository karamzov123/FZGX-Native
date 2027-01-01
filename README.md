<div align="center">

# FZGX-Native

**F-Zero GX, the GameCube's fastest racer, as a native program for Windows, Linux and Android. No emulator.**

[![Build](https://github.com/karamzov123/FZGX-Native/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/karamzov123/FZGX-Native/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/karamzov123/FZGX-Native?include_prereleases&label=download&color=e60033)](https://github.com/karamzov123/FZGX-Native/releases)
![Windows, Linux and Android](https://img.shields.io/badge/runs%20on-Windows%20%7C%20Linux%20%7C%20Android-2b6cb0)

[Download](https://github.com/karamzov123/FZGX-Native/releases) · [Quick start](#quick-start) · [Online play](#online-play) · [Mods](#mods-and-custom-tracks) · [Controls](#controls) · [Build it](#build-it-yourself) · [Android](docs/ANDROID.md)

<img src="docs/pictures/aeropolis.jpg" width="100%" alt="The Red Gazelle leans into a bend in Aeropolis at 1070 km/h">

<img src="docs/pictures/fire-field.jpg" width="32.8%" alt="Fire Field"> <img src="docs/pictures/green-plant.jpg" width="32.8%" alt="Green Plant"> <img src="docs/pictures/sand-ocean.jpg" width="32.8%" alt="Sand Ocean">

</div>

This is the real game, compiled for your PC or Android device from its [complete decompilation](https://github.com/karamzov123/fzero-gx-decomp), with
[Aurora](https://github.com/encounter/aurora) for graphics, windows and controllers.

- Up to 240 fps
- Any window shape, including ultrawide
- Up to 6x the console's resolution
- Texture packs, antialiasing, and CRT and scanline filters
- Custom tracks and machine mods
- Near-instant loading
- Split screen for up to four players
- Online VS Battle with friends, two to four players, each with a full screen
- Rebindable controls for each player, with rumble
- Optional unlock of all content, without changing your save
- Playable F-Zero AX arcade mode, with unlocks carrying over to your GX save
- Saves in the console's own format
- USA, European and Japanese versions
- On-screen buttons on Android

> [!IMPORTANT]
> No game data is in this repository or its downloads. You need your own copy of the disc: USA (`GFZE01`), Europe (`GFZP01`) or Japan (`GFZJ01`).

## Quick start

On Android, follow [its own page](docs/ANDROID.md#quick-start). On Windows and Linux:

1. Get the package for your system from the [releases](https://github.com/karamzov123/FZGX-Native/releases) and unpack it.
2. Start `make-fzero-gx` and choose your disc image (`.iso` or `.rvz`), or drop it on the window. It sees which region it is.
3. Choose where to put the game. It gets a folder of its own there, 1.7 GB, with everything in it. Start `F-Zero GX` in that folder.

The game stands on its own: you can delete the download and the disc image, and move the folder. For a newer version, start its `make-fzero-gx`
and choose "Update a game"; the game's files stay. Saves and settings are not in the folder ([Saves](#saves)), so they stay too. When you
come from version 0.1.5 or older, your saves are found, and the folders `disc`, `disc-europe` and `disc-japan` beside them are not needed any more.

**F1**, or Z and Start together on a controller, opens the settings. **F11** or Alt+Enter: fullscreen.

## How far it is

This is a prerelease: please [report](https://github.com/karamzov123/FZGX-Native/issues) what goes wrong.

| | |
|---|---|
| Tried and working | Grand Prix (a full cup, with the podium at its end), all 26 Grand Prix and AX courses, VS Battle with two to four players, Practice, Time Attack, Story chapter 1 with its videos, building a machine in the Garage |
| Run to their endings by a test script, not yet won by a player | Story chapters 2 to 9 |
| European and Japanese versions, not played to the end | The menus, a whole race, the end of a Grand Prix, the start of Story chapter 1, a new save, emblems on the card |
| Windows | Tried under Wine only so far: races, the end of a Grand Prix, saves, settings, the first start |
| Online play | Whole races between copies on one computer, Linux with Windows (under Wine) too, over simulated slow lines. A race over the internet too: a PC as host behind a home router, and a handheld that came in through a VPN |
| Not tried yet | Saves and replays from a console |

## Online play

VS Battle for two to four friends, with or without computer drivers. Open the settings (**F1**), turn to the page "Online" and choose "Play online".

1. One player chooses "Host a game", then "Copy the invitation", and sends that to the others.
2. The others copy it, paste it into the address, which fills in the join code too, and choose "Join". Typing both works as well.
3. The host starts when everybody is listed. Everyone moves through the menus together; choose VS Battle.

- A controller is enough: letters appear on the screen for the address and the code. The last address is remembered.
- Everybody needs the same region of the game and the same mods. Versions may differ as long as they race the same; if they do not, the game says so. v0.2.4 needs v0.2.4 on every side.
- The host's router is asked to open UDP port 7475 (NAT-PMP or UPnP) while the game runs. When it does not, the lobby says so: open the port in the router, or use a network such as Tailscale or ZeroTier. Some providers share one address among homes, and then another player has to be the host. At home, the address in the local network is enough. A firewall on the host's PC has to let that port in: Windows asks for it, and with `ufw` on Linux it is `sudo ufw allow 7475/udp`.
- Your buttons count a little later than offline: 1 or 2 frames in a home network, about 3 over a line that takes 40 ms each way. The game keeps it as short as the line allows.
- When a guest leaves, the others race on. When the host leaves, the game ends. Nobody can join a game that has started.
- Everything is unlocked, and nothing is saved: your own save is not used.
- From a terminal in the game's folder: `"./F-Zero GX" --host`, `"./F-Zero GX" --join ADDRESS CODE`. The address can be `ADDRESS:PORT`. `FZGX_PORT` changes the port.

## Mods and custom tracks

Mods that replace files of the console's disc work as they are. Give each one a folder in `mods`, beside the settings
(`%APPDATA%\fzgx\mods` on Windows, `~/.local/share/fzgx/mods` on Linux; the first start makes it), and start the game again:

```
mods/
  My Track/
    COLI_COURSE01.lz        the course that takes the place of Mute City: Twist Road
    st01.gma.lz             its models
    st01.tpl.lz             its textures
```

- The files keep the names they have on the disc. Folders as on the disc (`stage/...`) work too, and so do whole `files` folders from a disc tool.
- The settings (**F1**) have a page for them: it says what each mod changes and which ones get in each other's way, switches each on or off, and
  starts the game again to use the changes.
- When two mods change the same file, the later folder in the alphabet counts. A folder whose name begins with a dot is off:
  that is how the menu switches it, and [GX Forge](https://github.com/karamzov123/GX-Forge) too, so both show the same.
- With changed courses, machine values or grip, the game plays on a copy of your save in `mods-saves`, so your records stay what they are.
- A track takes the place of one of the game's own, with its name, sky and music. Courses of Story missions need their own mission.
- Changes to the console's program (`.dol`, `.rel`, cheat codes) cannot work here, and the game says so.
- Is the mod a patch for a disc image? Patch your image, and make another game from it.
- A mod can also hold a `rules.txt`, for what is no file on the disc. The first two lines count in VS Battle with CPU rivals on:

```
vs_racers = 30          # machines in the race, 5 to 30; the game has 4
vs_class = gachinko     # how good the rivals are: novice, standard (the game's own), expert, master or gachinko
grip = perfect          # perfect handling for every machine, the rivals' too, in every race
```

So perfect handling is a folder in `mods` with a `rules.txt` that has only the last line: every machine then goes where its nose points, heavy ones
steer as well as light ones, and none slides. Techniques that need a slide do not work with it.

[FZGX-Mods](https://github.com/karamzov123/FZGX-Mods) lists mods, custom tracks and texture packs, and says which were tried here. Those that fit the `mods`
folder as they are all ran in test races, menus or story chapters with v0.2.2. If one does not load, please open an issue.

## Settings

**F1**, or Z and Start together. L and R turn the pages, up and down choose, left and right change. The mouse works too.

The page **Machines** shows what the game keeps to itself about each machine: its real grip, steering, boost length, drift values and more, each as a
bar among all 41 and with a line that says what it does. Opened where you choose a machine, the settings start with the one under the cursor.

Where you choose a machine, **X** shows the most important of these values beside the machines, for the one under your cursor. In VS Battle each of the
four players has a panel of their own, marked P1 to P4. X again hides it.

| Picture | |
|---|---|
| Picture shape | Fills the window by default, also on very wide screens. 16:9 is the game's own wide mode; other wide shapes show more or less at the sides |
| Resolution | The window's, or 1 to 6 times the console's |
| Antialiasing | Draws at least four times the window's pixels |
| Distant textures | How sharp the road stays far ahead, from the next start on |
| Screen filter | Area scaling, scanlines, CRT |
| Texture pack | Uses the pictures in `~/.local/share/fzgx/textures`: `.png` or `.dds` files with the names Dolphin's packs have. Started with `FZGX_DUMP_TEXTURES=1`, the game writes its own ones to `texture_dumps` beside it |

| Speed | |
|---|---|
| Frame rate | 30 to 240 fps, or the display's. The game always runs at 60 steps a second; above 60 fps, frames in between are drawn, which adds up to 1/60 second of delay. With vertical sync on, the display's rate is the limit. When the graphics card cannot keep up, the added frames are left out so that the game does not slow down |

| Game | |
|---|---|
| Unlock all | Every cup, course, machine, part (including Gold Parts), remix and Story chapter can be chosen. The save is not changed |
| CPU pilot | Hands your machine to the computer driver in races (offline only) |
| Volume / Music / Effects | Master volume, plus separate sliders for streamed music and sound effects |
| On-screen buttons | For touch screens. Automatic: a touch shows them, a button of a real controller hides them. The one with three lines opens the settings |
| Play F-Zero AX | Starts the arcade F-Zero AX mode from the title screen or main menu (offline). Unlocked courses, machines and parts carry over to your GX save |
| Quit game | Saves settings and exits cleanly (handy for controller-only and handheld setups) |

| Mods | |
|---|---|
| Use mods | All of them on or off, from the next start on |
| The folders in `mods` | Each one on or off, and what it changes (see [Mods and custom tracks](#mods-and-custom-tracks)) |
| Open the folder | Where the mods go (not on Android) |
| Restart the game | Uses what was changed here |

| Controls | |
|---|---|
| Control scheme | Presets for controllers and handhelds (`Default`, `Retroid Pocket Duo+`, `Retroid Pocket Duo+ (Alt)`, `Xbox / Steam Deck (Boost X)`, `Nintendo Switch Pro`, `PlayStation / DualSense` — PRs for other devices welcome) |
| Buttons | New buttons or keys for each player |
| Feel | Dead zone of the sticks, strength of the rumble |

They are saved in `~/.local/share/fzgx/settings.txt`.

**Portable.** Put an empty file named `portable.txt` beside the program, and the game keeps everything of yours in a folder `user` there: saves,
settings, mods and textures. The first time, it copies what you have (but not a texture pack, which can be large); the old files stay where they
are. Updating the game leaves `user` alone. Without the file, the game uses the old place again. Windows and Linux only.

## Controls

Any controller SDL knows, or the keyboard as controller 1:

| Key | Button | In a race |
|---|---|---|
| Arrows | Stick | Steer |
| Z | A | Accelerate |
| X | B | Air brake |
| C | Y | Boost |
| V | X | Side attack |
| S | Z | Spin attack |
| A, D | L, R | Slide |
| T, F, G, H | D-pad | T and G change the view |
| I, J, K, L | C stick | |
| Enter | Start | Pause |

## Saves

On Windows, everything that is in `~/.local/share/fzgx` here is in `%APPDATA%\fzgx`.

`~/.local/share/fzgx/card_a` is the memory card in slot A: one `.gci` file per save, in the console's own format, as in Dolphin's GCI folders.
A folder `card_b` next to it is a card in slot B. `FZGX_SAVES` names another place for both.

## How this was made

Much of this port, and of the decompilation it is built on, was written with AI coding assistants under human direction and testing; the commit
history marks those commits. The game's own code is not rewritten: it is the decompiled source, which rebuilds the retail game byte for byte.

### Thanks

- [@Thaolia](https://github.com/Thaolia) ([FZeroGX-nx](https://github.com/Thaolia/FZeroGX-nx), Nintendo Switch port) for host-determinism and safety fixes (`heap.c` zeroing, `avline.c` bounds clamping/zeroing, and bug report template inspiration).
- [@TheMrIron2](https://github.com/TheMrIron2) ([fzgx-ps3](https://github.com/TheMrIron2/fzgx-ps3), PlayStation 3 port) for the playable F-Zero AX arcade mode (menu entry, GX save/garage loading, shop unlock rewards, course order, button guide, colour selection and pause heap sizing), the `ADXT_Stop` music-after-movie race fix, true-aspect menu machines, and first-logo timing fix.
- [@nkhoit](https://github.com/nkhoit) for Android system-bar hiding, `Android/media` save migration, Windows low-4 GB memory reservation, and high-FPS frame-replay GX state fixes.

## Build it yourself

Needs a C and C++ compiler, CMake 3.25, Ninja and Python 3. `tools/package.sh` makes the download with `make-fzero-gx` (target `maker`) from it.

```sh
git clone https://github.com/karamzov123/FZGX-Native.git && cd FZGX-Native
git submodule update --init --recursive
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/dev fzgx
build/dev/fzgx path/to/disc.iso     # or .rvz; later just build/dev/fzgx
```

A program that you build reads the game's files from the folder `game` beside it, if there is one. Otherwise its first start prepares them in `~/.local/share/fzgx/disc` (1.6 GB); the disc image is not needed after that. Without a disc
image it asks for one. `-DFZGX_REGION=GFZP01` or `GFZJ01` builds `fzgx-europe` or `fzgx-japan`, whose files go to `disc-europe` and `disc-japan`.
The European game always runs at 60 Hz. It starts a new save in the language of your system; its Options have the others. `FZGX_DISC` names another folder for the files.

For Windows, the program is built on Linux with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw): `cmake/mingw.cmake` has the command.

`src/platform/main.cpp` lists the environment variables for runs without a window. `-DFZGX_CHECK=ON` reports divisions by zero, NULL accesses
and indexes out of bounds in the game's code. `docs/DESIGN.md` has the goals and how things work.

`extern/aurora` is Aurora with some fixes and three additions of ours (picture shape, screen filters, drawing a frame again); they are on this repository's `aurora` branch.

## License

The code of this repository is in the public domain (CC0, see `LICENSE`). Aurora has its own license (MIT). The game, and what the pictures in
`docs/pictures` show of it, belongs to Nintendo. This project has nothing to do with Nintendo, SEGA or Amusement Vision.
