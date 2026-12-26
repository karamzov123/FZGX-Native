# F-Zero GX PC port: design

Approved by the owner on 2026-12-25.

**Why.** A native build of the decompiled game that is a clean base for mods, custom tracks and online play. Playing on a PC is already
possible with emulator-based projects, so being first to "playable" is not the goal.

**Goals.** USA version on 64-bit Linux first, then Windows, then the European and Japanese versions. Fixes that belong in the game source go
back to the decomp, where all 48 executables must stay identical.

**Not now.** Mods, online play.

**Added on the owner's word (2026-12-26).** A settings menu, any picture shape, more pictures a second, larger resolutions, screen filters and
starting from a disc image. The game's logic stays at 60 steps a second: `smooth.cpp` draws the pictures in between.

**Never.** Game data in this repository.

**To do.**

- Faster game code: measure where a frame's time goes, look at whether and how other ports of decompiled games change their game code for
  speed, then optimize ours. Results must stay the same: replays and ghosts depend on every step.
- Stricter checks of save files, Story chapters 2 to 9 played to the end, a test on real Windows.
- Custom tracks, then online play.

## Approaches considered

| Approach | Trade-off |
|---|---|
| **Decomp `main` with Aurora (chosen)** | Current names and types, all regions, one graphics layer for every system; slower to a first race |
| Adapt FZeroGX-nx (Switch) | Its game code already runs; older decomp fork, renderer for the Switch's graphics API |
| Continue fzero-gx-native | Boots today; translated machine code, no use of the decomp |

## Parts

- `extern/fzgx`: the decomp, pinned, read only. `extern/aurora`: graphics, window, controllers, disc, cards. Both are submodules.
- `src/platform`: what Aurora lacks: threads, alarms, interrupts, module loading, auxiliary memory, sound mixer.
- `src/convert`: disc files (big-endian, 32-bit) to host records.
- Code taken from FZeroGX-nx (MIT) keeps its notice and is credited in `docs/CREDITS.md`.

## Milestones

1. Boot, and the main loop runs without a picture. At the same time: draw one car model through Aurora, the largest risk.
2. Title screen. 3. Menus with a controller. 4. One race. 5. Sound and saves. 6. Windows, other regions.

Left to the builder: build system details, file layout, order inside a milestone.
