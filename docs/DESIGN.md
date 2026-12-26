# F-Zero GX PC port: design

Approved by the owner on 2026-12-25.

**Why.** A native build of the decompiled game that is a clean base for mods, custom tracks and online play. Playing on a PC is already
possible with emulator-based projects, so being first to "playable" is not the goal.

**Goals.** USA version on 64-bit Linux first, then Windows, then the European and Japanese versions. Fixes that belong in the game source go
back to the decomp, where all 48 executables must stay identical.

**Not now.** Widescreen, high frame rates (the game's logic runs at 60 steps a second), mods, online play.

**Never.** Game data in this repository; publishing without the owner's word.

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
