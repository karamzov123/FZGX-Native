# F-Zero GX for PC

A native build of the decompiled F-Zero GX (`extern/fzgx`), with [Aurora](https://github.com/encounter/aurora) for graphics, windows and
controllers. No game data is in this repository: you need your own copy of the disc: USA (`GFZE01`), Europe (`GFZP01`) or Japan (`GFZJ01`).

## Status

Runs on 64-bit Linux and Windows, with sound, rumble and saves, in any picture shape and at up to 240 pictures a second. `docs/DESIGN.md` has the goals and milestones.

| | |
|---|---|
| Tried and working | Grand Prix (a full cup), all 26 Grand Prix and AX courses, VS Battle with two to four players, Practice, Time Attack, Story chapter 1 with its videos, building a machine in the Garage |
| Started and raced, not played to the end | Story chapters 2 to 9 |
| European and Japanese versions, not played to the end | The menus, a whole race, the start of Story chapter 1, a new save |
| Windows | Tried under Wine only so far: races, saves, the first start |
| Not tried yet | Saves and replays from a console |

`extern/aurora` is Aurora with four fixes and three additions of ours (picture shape, screen filters, drawing a frame again); they are on this repository's `aurora` branch.

## Download

The [releases](https://github.com/karamzov123/fzero-gx-pc/releases) have a package for Windows and one for Linux. Unpack it and start `fzgx`, or
`fzgx-europe` or `fzgx-japan` for a disc of that region: the first start asks for your disc image (`.iso` or `.rvz`) and prepares the game's files. The Linux package needs Python 3 for that.

## Build and run

Needs a C and C++ compiler, CMake 3.25, Ninja and Python 3.

```sh
git clone https://github.com/karamzov123/fzero-gx-pc.git && cd fzero-gx-pc
git submodule update --init --recursive
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/dev fzgx
build/dev/fzgx path/to/disc.iso     # or .rvz; later just build/dev/fzgx
```

The first start prepares the game's files in `~/.local/share/fzgx/disc` (1.6 GB); the disc image is not needed after that. Without a disc
image it asks for one. `-DFZGX_REGION=GFZP01` or `GFZJ01` builds `fzgx-europe` or `fzgx-japan`, whose files go to `disc-europe` and `disc-japan`.
The European game always runs at 60 Hz. It starts a new save in the language of your system; its Options have the others. `FZGX_DISC` names another folder for the files.

For Windows, the program is built on Linux with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw): `cmake/mingw.cmake` has the command.

## Settings

F1, or Z and Start together on a controller, opens the menu. F11 or Alt+Enter: fullscreen.

| | |
|---|---|
| Picture shape | Fills the window by default, also on very wide screens. 16:9 is the game's own wide mode; other wide shapes show more or less at the sides |
| Resolution | The window's, or 1 to 6 times the console's |
| Frame rate | 30 to 240, or the display's. The game itself always runs at 60 steps a second; above that, pictures in between are drawn. Those come up to 1/60 second later. With vertical sync on, the display's rate is the limit. When the graphics card cannot keep up, they are left out so that the game does not slow down |
| Antialiasing | Draws at least four times the window's pixels |
| Screen filter | Area scaling, scanlines, CRT |
| Volume | |
| Texture pack | Uses the pictures in `~/.local/share/fzgx/textures`: `.png` or `.dds` files with the names Dolphin's packs have. Started with `FZGX_DUMP_TEXTURES=1`, the game writes its own ones to `texture_dumps` beside it |
| Open everything | Every cup, course, machine, part, tune and Story chapter can be chosen. The save is not changed |
| Buttons and sticks | New buttons or keys for each player, dead zone of the sticks, strength of the rumble |

They are saved in `~/.local/share/fzgx/settings.txt`.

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

## Tests

`src/platform/main.cpp` lists the environment variables for runs without a window. `-DFZGX_CHECK=ON` reports divisions by zero, NULL accesses
and indexes out of bounds in the game's code.

## License

The code of this repository is in the public domain (CC0, see `LICENSE`). Aurora has its own license (MIT). The game belongs to Nintendo.
