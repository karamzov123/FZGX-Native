#!/bin/bash
# package.sh BUILD_FOLDER NAME: puts what a player needs into NAME/ (a new folder), with the program of each region that was built. For Windows, set PYTHON to the unpacked "embeddable"
# Python and STRIP to the strip of the compiler. No game data goes in: the player's own disc image is prepared at the first start.
set -e
build=$1; out=$2; root=$(cd "$(dirname "$0")/.." && pwd)
[ -e "$out" ] && { echo "$out exists"; exit 1; }
mkdir -p "$out"/{tools,licenses,extern/fzgx/tools/consolidate}
if [ -f "$build/fzgx.exe" ]; then
  # not Microsoft's shader compiler (dxcompiler.dll, dxil.dll): its terms are not ours to accept for players; Windows has another
  for file in "$build"/fzgx*.exe "$build"/*.dll; do
    case $file in */dxcompiler.dll | */dxil.dll) ;; *) cp "$file" "$out"/ ;; esac
  done
  cp -r "$PYTHON" "$out/python"
  for file in "$out"/fzgx*.exe; do "${STRIP:-strip}" "$file"; done
else
  for name in fzgx fzgx-europe fzgx-japan; do
    if [ -f "$build/$name" ]; then cp "$build/$name" "$out"/ && strip "$out/$name"; fi
  done
  # libraries that are not part of every Linux system
  ldd "$build/fzgx" | awk '$3 ~ /^\// {print $3}' | grep -E "^$(cd "$build" && pwd)/|lib(nod|SDL3|webgpu)" | sort -u | while read -r lib; do cp -L "$lib" "$out"/; done
fi
cp "$root/tools/import_disc.py" "$out/tools/"
cp "$root/extern/fzgx/tools/avlz.py" "$out/extern/fzgx/tools/"
cp "$root"/extern/fzgx/tools/consolidate/{hostconv,hostmodel_convert}.py "$out/extern/fzgx/tools/consolidate/"
cp "$root/README.md" "$root/LICENSE" "$out"/
mkdir "$out/docs" && cp -r "$root/docs/pictures" "$out/docs/"
cp "$root/data/initial_pipeline_cache.db" "$out"/
cp "$root/extern/aurora/LICENSE" "$out/licenses/aurora.txt"
cp "$root"/docs/licenses/{sdl3,nod,dawn,roboto}.txt "$out/licenses/"
for folder in "${DEPS:-$build/_deps}"/*-src; do
  name=$(basename "$folder" -src)
  for text in "$folder"/{LICENSE,LICENSE.txt,LICENSE.md,LICENSE.TXT,LICENSE-MIT,COPYING,LICENSE.MIT}; do
    if [ -f "$text" ]; then cp "$text" "$out/licenses/$name.txt"; break; fi
  done
done
[ -f "$out/python/LICENSE.txt" ] && cp "$out/python/LICENSE.txt" "$out/licenses/python.txt"
find "$out" -type f | wc -l
