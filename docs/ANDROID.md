<div align="center">

<img src="pictures/icon.svg" width="112" alt="GX">

# FZGX-Native for Android

**F-Zero GX, the GameCube's fastest racer, as a native app for handhelds, phones and tablets. No emulator.**

![Android 10 or later](https://img.shields.io/badge/runs%20on-Android%2010%2B%20%7C%2064--bit%20ARM-2b6cb0)
[![Release](https://img.shields.io/github/v/release/karamzov123/FZGX-Native?include_prereleases&label=download&color=e60033)](https://github.com/karamzov123/FZGX-Native/releases)

[Download](https://github.com/karamzov123/FZGX-Native/releases) · [Quick start](#quick-start) · [Online play](#online-play) · [Controls](#controls) · [Settings](#settings) · [Files and saves](#files-and-saves) · [Build it](#build-it-yourself) · [The PC version](../README.md)

<img src="pictures/android-touch.jpg" width="100%" alt="The Blue Falcon in Casino Palace with the on-screen buttons">

<img src="pictures/android-sand-ocean.jpg" width="32.8%" alt="Boosting through Sand Ocean"> <img src="pictures/android-online.jpg" width="32.8%" alt="An online race against a PC"> <img src="pictures/android-settings.jpg" width="32.8%" alt="The settings">

</div>

This is the real game, compiled for your device from its [complete decompilation](https://github.com/karamzov123/fzero-gx-decomp), with
[Aurora](https://github.com/encounter/aurora) for graphics and controllers. It is the same program as the [version for Windows and Linux](../README.md).

- 60 fps and more, depending on the device
- Built-in and connected controllers, with buttons of your choice
- On-screen buttons, so it can be played without a controller
- Prepares the game's files from your disc image on the device; no PC needed for that
- Online VS Battle with friends, on Android and PC together
- Antialiasing, texture filter and screen filters
- Near-instant loading
- Saves in the console's own format

> [!IMPORTANT]
> No game data is in this repository or the app. You need your own copy of the disc: USA (`GFZE01`), Europe (`GFZP01`) or Japan (`GFZJ01`).

## Quick start

It needs Android 10, a 64-bit ARM processor, Vulkan 1.1 and 1.6 GB of space.

1. Download `FZGX-Native-android.apk` from [Releases](https://github.com/karamzov123/FZGX-Native/releases) on the device and open it. Android asks once whether your browser may install apps.
2. Copy your disc image (`.iso`, `.gcm` or `.rvz`) to the device.
3. Start the app and choose the image. Its files are prepared once, and then the graphics; each takes about a minute. The image is not needed after that; the app is.
   For another region, change "Game version" in the settings, page Game, and start the app again: it asks for that image.
4. Play. Z and Start together open the settings, or touch the screen and then the button with three lines.

## How far it is

This is a prerelease: please [report](https://github.com/karamzov123/FZGX-Native/issues) what goes wrong.

| | |
|---|---|
| Tried on | One device so far: Retroid Pocket Duo Lite Plus, Android 16 |
| Tried and working | Three Grand Prix races in a row, Practice, VS Battle online against a PC, preparing `.iso` and `.rvz`, on-screen buttons |
| Tried shortly | A European race, Story chapter 2, a custom track, a texture pack |
| Not tried yet | Phones, the Japanese version |

## Online play

VS Battle for two to four friends, on Android, Windows and Linux in any mix. Open the settings, turn to the page "Online" and choose "Play online".

1. One player chooses "Host a game" and gives the others their address and the join code that the lobby shows.
2. The others enter both and choose "Join".
3. The host starts when everybody is listed. Everyone moves through the menus together; choose VS Battle.

- Everybody needs the same region of the game and the same mods. Versions may differ as long as they race the same.
- Your buttons count 1 or 2 frames later than offline in a home network, more over a longer line.
- The rest is as on the PC: see [Online play](../README.md#online-play) there, also for playing between two homes.

## Controls

Touch the screen and the buttons appear; press a button of a controller and they disappear. The settings, page Game, can also show them always or never.

| Button | In a race |
|---|---|
| Stick | Steer |
| A | Accelerate |
| B | Air brake |
| Y | Boost |
| X | Side attack |
| Z | Spin attack |
| L, R | Slide |
| D-pad | Up and down change the view |
| Start | Pause |
| Three lines | Settings |

A thumb that slides from A to another button holds both, so you can boost while you accelerate. The settings, page Controls, give a controller other buttons.

## Settings

The same as [on the PC](../README.md#settings), by touch or with a controller. Tap a page or a row, drag to scroll, and close with X.
If the game is not smooth, choose a lower resolution and turn antialiasing off.

"Low latency sound", on the page Game, changes at once:

| | |
|---|---|
| On | The default: the sound of the ordinary way, with smaller buffers |
| Off | For devices where the sound crackles. It comes later: 0.08 s on a Retroid Pocket Duo Lite Plus |
| Direct | Past Android's mixer: the fastest. Some devices leave out the tuning of their speakers there, and sound thin |

## Files and saves

Your saves are in `Android/media/org.fzgxnative.game`. Apps that sync or back up files, such as Syncthing, can use this folder, and a PC sees it over USB:

| | |
|---|---|
| `card_a` | The memory card: one `.gci` file per save, as on the PC and in Dolphin's GCI folders |

Close the game before you sync or replace a save: it keeps the card in memory, and writes the whole file when it saves.

The rest is in `Android/data/org.fzgxnative.game/files`, which a PC sees over USB too:

| | |
|---|---|
| `disc`, `disc-europe`, `disc-japan` | The game's prepared files, of each region that you chose |
| `settings.txt` | The settings |
| `log.txt` | What to add to a report |

Up to version 0.2.2 the saves were there too. The first start of a newer version copies them, and leaves the old `card_a` as it was. The game does
not use that one any more.

Removing the app also removes both folders: copy `card_a` first.

## Build it yourself

On Linux, with CMake 3.25, Ninja, Python 3, a JDK (17 or later), `zip`, Rust with the target `aarch64-linux-android`, and the Android SDK with its platform,
build tools and NDK 28.2. The app also carries Python for Android: unpack [python.org's download](https://www.python.org/downloads/android/) for aarch64, version 3.14.

```sh
git clone https://github.com/karamzov123/FZGX-Native.git && cd FZGX-Native
git submodule update --init --recursive
export ANDROID_HOME=~/Android/Sdk
cmake -S . -B build/android -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 \
    -DCMAKE_TOOLCHAIN_FILE=$ANDROID_HOME/ndk/28.2.13676358/build/cmake/android.toolchain.cmake
ninja -C build/android fzgx loader python
PYTHON=path/to/python/prefix tools/package_android.sh build/android fzgx.apk
$ANDROID_HOME/platform-tools/adb install -r fzgx.apk
```

Without a key of your own (`KEYSTORE`, `KEYSTORE_PASS`), the script makes one for tests in the build folder. Keep it: Android installs a new version over the
old one only with the same key. For the same reason your own build does not install over a release: copy `card_a`, then remove the other app first. [DESIGN.md](DESIGN.md) says how the app works.

## License

The code and the icon are in the public domain (CC0, see [LICENSE](../LICENSE)). Aurora has its own license (MIT). The game, and what the pictures show of
it, belongs to Nintendo. This project has nothing to do with Nintendo, SEGA or Amusement Vision.
