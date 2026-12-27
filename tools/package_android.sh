#!/bin/bash
# tools/package_android.sh BUILD OUTPUT.apk: makes the app from a build for Android. No Gradle: the SDK's own tools are enough.
# ANDROID_HOME: the SDK (default: ~/Android/Sdk). KEYSTORE and KEYSTORE_PASS: the key it is signed with (default: a new one for tests).
# PYTHON: the folder "prefix" of python.org's download for Android (aarch64), which prepares the game's files on the device.
# RELEASE=0.1.4 is the version of a release; without it the app is one for tests.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "$1" && pwd)
case $2 in /*) out=$2 ;; *) out=$PWD/$2 ;; esac
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/36.0.0
platform=$sdk/platforms/android-36/android.jar
strip=$(ls "$sdk"/ndk/*/toolchains/llvm/prebuilt/*/bin/llvm-strip | sort -V | tail -1)
java=$(sed -n 's/^AURORA_SDL3_JAVA_SOURCE_DIR:INTERNAL=//p' "$build/CMakeCache.txt")
work=$(mktemp -d "$build/apk.XXXXXX")
python=${PYTHON:?is not set, see above}
libraries=$work/lib/arm64-v8a app=$work/assets/app
mkdir -p "$work/classes" "$libraries" "$app/tools" "$app/extern/fzgx/tools/consolidate" "$app/lib/python3.14/lib-dynload"
for name in fzgx fzgx-europe fzgx-japan loader; do "$strip" -o "$work/lib/arm64-v8a/lib$name.so" "$build/lib$name.so"; done
"$strip" -o "$libraries/libpython.so" "$build/python"
"$strip" -o "$libraries/libpython3.14.so" "$python/lib/libpython3.14.so"
cp "$build/initial_pipeline_cache.db" "$app/"
cp "$here/tools/import_disc.py" "$app/tools/"
cp "$here/extern/fzgx/tools/avlz.py" "$app/extern/fzgx/tools/"
cp "$here"/extern/fzgx/tools/consolidate/{hostconv,hostmodel_convert}.py "$app/extern/fzgx/tools/consolidate/"
# of Python only what a small program needs; not packed, because the module that would unpack it is among the rest
(cd "$python/lib/python3.14" && zip -q -0 -r "$app/lib/python314.zip" ./*.py collections concurrent encodings importlib json pathlib re string zipfile -x '*/__pycache__/*')
for name in _struct _json _random _bisect fcntl math select zlib; do cp "$python/lib/python3.14/lib-dynload/$name".*.so "$app/lib/python3.14/lib-dynload/"; done
licenses=$work/assets/licenses
mkdir "$licenses"
cp "$here/LICENSE" "$licenses/FZGX-Native.txt"
cp "$here/extern/aurora/LICENSE" "$licenses/aurora.txt"
cp "$here"/docs/licenses/*.txt "$licenses/"
cp "$python/lib/python3.14/LICENSE.txt" "$licenses/python.txt"
cp "$build/_deps/miniupnpc-src/miniupnpc/LICENSE" "$licenses/miniupnpc.txt"
for folder in "$build"/_deps/*-src; do
    text=$(find "$folder" -maxdepth 1 -iname 'LICENSE*' -o -maxdepth 1 -name COPYING | grep -v APACHE | sort | tail -1)
    [ -z "$text" ] || cp "$text" "$licenses/$(basename "$folder" -src).txt"
done
javac -nowarn -source 17 -target 17 -classpath "$platform" -d "$work/classes" $(find "$java" "$here/extern/aurora/platforms/android/java" "$here/src/android/java" -name '*.java') 2>&1 |
    grep -v '^Note:\|^warning:\|warnings\{0,1\}$' || true
"$tools/d8" --release --min-api 29 --lib "$platform" --output "$work" $(find "$work/classes" -name '*.class')
options=--debug-mode
if [ -n "$RELEASE" ]; then
    IFS=. read -r major minor patch <<< "$RELEASE"
    options="--version-name $RELEASE --version-code $((major * 10000 + minor * 100 + patch))"
fi
"$tools/aapt2" compile --dir "$here/src/android/res" -o "$work/res.zip"
"$tools/aapt2" link $options -o "$work/app.apk" "$work/res.zip" --manifest "$here/src/android/AndroidManifest.xml" -I "$platform" -A "$work/assets" -0 db
(cd "$work" && zip -q app.apk classes.dex && zip -q -0 app.apk lib/arm64-v8a/*.so)
"$tools/zipalign" -f -P 16 4 "$work/app.apk" "$work/aligned.apk"
if [ -z "$KEYSTORE" ]; then
    KEYSTORE=$build/test.keystore KEYSTORE_PASS=android
    [ -f "$KEYSTORE" ] || keytool -genkeypair -keystore "$KEYSTORE" -storepass android -alias fzgx -keyalg RSA -validity 10000 -dname CN=test > /dev/null 2>&1
fi
export KEYSTORE_PASS
"$tools/apksigner" sign --ks "$KEYSTORE" --ks-pass env:KEYSTORE_PASS --out "$out" "$work/aligned.apk"
