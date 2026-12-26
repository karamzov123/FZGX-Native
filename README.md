# F-Zero GX for PC

A native build of the decompiled F-Zero GX (`extern/fzgx`), with [Aurora](https://github.com/encounter/aurora) for graphics, windows and
controllers. No game data is in this repository: you need your own copy of the USA disc (`GFZE01`).

## Status

Runs on 64-bit Linux, with sound, rumble and saves. `docs/DESIGN.md` has the goals and milestones.

| | |
|---|---|
| Tried and working | Grand Prix (a full cup), all 26 Grand Prix and AX courses, two-player VS Battle, Practice, Time Attack, Story chapter 1 with its videos, building a machine in the Garage |
| Not tried yet | Story chapters 2 to 9, saves and replays from a console, three and four players, Windows |

`extern/aurora` is Aurora with four fixes of ours; they are on this repository's `aurora` branch.

## Build and run

Needs a C and C++ compiler, CMake 3.25, Ninja and Python 3.

```sh
git clone https://github.com/karamzov123/fzero-gx-pc.git && cd fzero-gx-pc
git submodule update --init --recursive
cmake -S . -B build/dev -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build/dev fzgx
python3 tools/import_disc.py path/to/disc.iso disc     # once; writes 1.6 GB
build/dev/fzgx
```

`FZGX_DISC` names another folder for the imported disc.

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

`~/.local/share/fzgx/card_a` is the memory card in slot A: one `.gci` file per save, in the console's own format, as in Dolphin's GCI folders.
A folder `card_b` next to it is a card in slot B. `FZGX_SAVES` names another place for both.

## Tests

`src/platform/main.cpp` lists the environment variables for runs without a window. `-DFZGX_CHECK=ON` reports divisions by zero, NULL accesses
and indexes out of bounds in the game's code.
