# FZGX-Native: design

Approved by the owner on 2026-12-25.

**Why.** A native build of the decompiled game that is a clean base for mods, custom tracks and online play. Playing on a PC is already
possible with emulator-based projects, so being first to "playable" is not the goal.

**Goals.** USA version on 64-bit Linux first, then Windows, then the European and Japanese versions. Fixes that belong in the game source go
back to the decomp, where all 48 executables must stay identical.

**Added on the owner's word (2026-12-26).** A settings menu, any picture shape, more pictures a second, larger resolutions, screen filters and
starting from a disc image. The game's logic stays at 60 steps a second: `smooth.cpp` draws the pictures in between.

**Never.** Game data in this repository.

**To do.**

- A race on real Windows (there it is only started; races were run under Wine). Every Story chapter was run to its ending on the American version, and chapters 2 and 9 with the start of the credits on the other two; except for chapter 8, by setting the script's "won" flag, so no player has won them yet.
- A published custom track, made with the community's tools (so far only the game's own courses in each other's places).
- An online race with a real Windows PC. (Over the internet it works: PC as host behind a home router with NAT-PMP, handheld through a VPN, delay 2 to 5 frames.)
- The delay online, over 1 or 2 frames: only a look ahead (rollback) could hide the rest. It needs the whole state of the game saved and
  brought back within a frame, sound and drawing left out while it catches up.

**The maker (src/maker/maker.cpp).** The download makes a game and is not needed afterwards. It reads the region from the disc image, prepares
the files (game_files.cpp) and puts them with that region's program, its libraries and Python, which mods need, into one folder. The app
for Android cannot do that: it holds the program of each region and stays.

**Portable (`own_folder` in first_start.cpp).** `data_folder()` is the only place that says where the player's files are, for Aurora too. With
`portable.txt` beside the program it is `user` there, which the maker has no part of, so an update does not touch it.

**Mods (`find_mods` in first_start.cpp, `prepare_mods` in tools/import_disc.py).** A mod is a folder with files of the console's disc. They go
through the importer like the disc's own, into `mods-ready-REGION`, and only when they changed. disc.c then opens them in place of the disc's
files. Nothing else in the game knows of them. What cannot be read is left out and named in a message; the original file stays.
The menu's page (mods.cpp) puts a dot before the folder's name to switch a mod off, as GX Forge does; the importer leaves those out, but describes
every mod in `mods.txt`, which the page shows. So the sum that players online compare knows only the mods that are used.
Records of a changed course would spoil the real ones, so the game then uses a copy of the save. A race's two heaps are 32 MB larger than on the
console (`room_prefix.h`), where they hold just what the disc's courses need: a large course before a large background did not fit. Tried: each of
the 35 courses in the place of Mute City. Only 37 and 38 fail: their rocks and shadows need the Story mission.

**Who can play together.** CMakeLists.txt makes a checksum of the sources that decide how a race goes; players need the same one, not the
same commit. The checksums of the race during play would show what it misses. router.cpp opens the host's port (miniupnpc).

**Online play (online.cpp, views.c).** Every PC runs the whole game, menus included, and only what the controllers say travels. Given the same
controllers, two copies do the same, on Linux and Windows alike, as long as time follows the frames (as with `FZGX_FIXED_CLOCK`), the game's own sort and
mathematics are used, and nothing that differs from PC to PC reaches the game: there are no memory cards, the picture is 16:9, everything is
unlocked. What a player presses at reading n counts at reading n + delay everywhere. Guests send to the host, which passes everything on at once.
UDP packets repeat what is not confirmed yet. A PC that lacks a reading waits, and then keeps the later pace, so the PCs fall into step.
The host sets the first delay from the measured line. From then on everybody measures how early the others' readings come before they are needed
and tells them. A player whose readings always have more than a frame to spare leaves one out; one for whom the others keep waiting gives one
twice, up to five more than at the start. One pause for loading changes nothing. The way there takes as long as the way back, so these times also tell which PC runs ahead: that one
slows down by a third of a millisecond a frame, or else the other side alone would need more delay. Readings are waited for when the game reads its
controllers, not earlier: waiting after each picture cost almost a frame. Measured: 1 frame on one computer, 1 to 2 between a PC and a handheld
over Wi-Fi (3 to 4 before), 3 with 30 to 45 ms each way and 2% loss. `FZGX_TRACE_ONLINE=1` shows the time to spare.
Once a second a checksum of all cars and the random number is compared: a guest whose game differs has to go.
The host answers nobody but with a short refusal who does not send the join code, a new one for each lobby. It travels unencrypted, as the buttons do.
Who sends nothing useful for 10 seconds is dropped, whatever else arrives.

Every PC computes the split screen, for cameras and effects are part of what must be the same, but only its own player's quarter is drawn, on the
whole screen, and the display in it gets the size and margins it has for one player (`enlarge` in views.c). Two and three players get quarters
too: those have the screen's shape.
Tests on one computer: `FZGX_PLAYERS=N` starts the host with N players, `FZGX_BAD_LINE=MS:MORE:PERCENT` delays and loses packets, `FZGX_DELAY=N` fixes the
delay, `FZGX_TRACE_ONLINE=1` prints speed and waits, `FZGX_TRACE_STATE=1` the checksums.

**Sound (sound_out.cpp).** The game makes it in steps of 5 ms. Offline, as many as the device has used up, but evenly: a device that takes 43 ms
at once made music stop for an instant once or twice a second, because the game's ring for it holds only 128. Online, steps follow the
frames and so everybody's clocks, so what is ready used to run out or pile up: now it plays up to 2% faster or slower to keep its level.
`FZGX_TRACE_SOUND=1` prints each second how often the device got too little, how long music waited and how much was ready.

**Android (src/android).** The same program as a library: `loader.c` puts it below 4 GB, `GameActivity.java` starts it, gives it its files and
starts it again for online play. SDL's file dialog gives a document without a path, so an image is an open file there ("fd:N"). The app brings
python.org's Python for `import_disc.py`: 55 s on a Retroid Pocket Duo Lite Plus, with the same 4607 files as on a PC, from .iso and .rvz.
`touch.cpp` draws the on-screen buttons. Build with the NDK (`cmake -S . -B build/arm` with its toolchain file, targets `fzgx loader python`),
then `tools/package_android.sh`. The app of a release is made by CI for
the tag (artifact `android`, signed with a throwaway key). The owner signs it again with the release key, which is not on GitHub (certificate
SHA-256 6470E381…260010AC): `apksigner sign`, then `gh release upload`. To do: mods and the other two regions tried there.

**Speed (measured 2026-12-26, 30 cars, one frame of the 16.7 ms there are).** 1.6 ms of the game's thread before, of which about two thirds
went into reading the draw commands and little into the game's own logic. Now 1.2 ms:

- The draw commands are read on a thread of their own, as Aurora does by default. `FZGX_INLINE=1` is the old way, to compare.
- A frame's pipelines are looked up once, lists of indices are written in one go, and the reverb keeps its state in registers (40% less time).
- Results too small for a normal float become zero, as on the console (`OSInit`). The fading echo of the reverb took twenty times as long without.

**Waiting (`FZGX_TRACE_TIME=1` prints the longest frames).** The game's loops for loading read one piece between two retraces, at the pace of a
disc. While it shows nothing new and only loads, the next retrace now comes at once: Customize opens in 0.05 s instead of 3.4, Pilot Profiles in
0.04 instead of 3.6, a race in 0.1 instead of 0.7.

**Shaders.** Draws wait for their shader. Aurora leaves them out otherwise, and what the game draws only once stayed away: at the first start
cars had no shadows. So that nothing waits long, `data/initial_pipeline_cache.db` lists the 2475 shaders that all courses, cars, chapters and menus
were seen to need, races in all four views. The first start compiles them: in 3.5 s on a computer with 22 threads, behind the opening logos, and in a minute on a Retroid Pocket Duo
Lite Plus, behind a progress bar (`port_prepare_shaders`). Without it the first race there stopped for up to ten seconds. It holds settings of the graphics chip, nothing from the disc. What a frame needs and is not in it
is compiled together, on up to eight threads, and costs one short pause.
When the layout of Aurora's `PipelineConfig` changes, the list has to be made again: play with an empty folder and merge the `pipeline_cache.db` files.

Pictures and sound are the same as before. Other ports do likewise: Dusklight (Twilight Princess, also on Aurora) keeps the game's logic and changes how
it draws, one draw for 300 particles and joined display lists; Kaze Emanuar's Super Mario 64 rewrites game code, but for the console's own processor.
So the game's logic stays as it is: there is little to win, and replays and ghosts need every step to come out the same.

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
