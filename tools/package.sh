#!/bin/bash
# package.sh BUILD_FOLDER NAME: puts the download into NAME/ (a new folder): the maker, and in "parts" what it makes games from, with the
# program of each region. Set PYTHON to the Python that goes along: for Windows python.org's unpacked "embeddable" one, for Linux the
# folder of a python-build-standalone "install_only_stripped". STRIP is the strip of the compiler. No game data goes in.
set -e
build=$1; top=$2; out=$2/parts; root=$(cd "$(dirname "$0")/.." && pwd)
: "${PYTHON:?is not set, see above}"
[ -e "$top" ] && { echo "$top exists"; exit 1; }
mkdir -p "$out"/{tools,licenses,extern/fzgx/tools/consolidate}
if [ -f "$build/fzgx.exe" ]; then
  # not Microsoft's shader compiler (dxcompiler.dll, dxil.dll): its terms are not ours to accept for players; Windows has another
  for file in "$build"/fzgx*.exe "$build"/*.dll; do
    case $file in */dxcompiler.dll | */dxil.dll) ;; *) cp "$file" "$out"/ ;; esac
  done
  cp "$build/make-fzero-gx.exe" "$top"/
  for name in SDL3 nod; do cp "$build/$name.dll" "$top"/; done          # Windows looks for them beside the maker only
  cp -r "$PYTHON" "$out/python"
  for file in "$out"/fzgx*.exe "$top"/*.exe; do "${STRIP:-strip}" "$file"; done
else
  for name in fzgx fzgx-europe fzgx-japan; do cp "$build/$name" "$out"/ && strip "$out/$name"; done
  cp "$build/make-fzero-gx" "$top"/ && strip "$top/make-fzero-gx"
  # libraries that are not part of every Linux system
  ldd "$build/fzgx" | awk '$3 ~ /^\// {print $3}' | grep -E "^$(cd "$build" && pwd)/|lib(nod|SDL3|webgpu)" | sort -u | while read -r lib; do cp -L "$lib" "$out"/; done
  # of Python only what a small program needs
  lib=$(cd "$PYTHON"/lib/python3.*/ && pwd); version=$(basename "$lib")
  full=$(cd "$out" && pwd); mkdir -p "$out/python/bin" "$out/python/lib/$version"
  cp -L "$PYTHON/bin/$version" "$out/python/bin/python3"
  (cd "$lib" && cp -r ./*.py collections concurrent ctypes encodings importlib json logging multiprocessing pathlib re zipfile "$full/python/lib/$version/")
  mkdir "$full/python/lib/$version/lib-dynload"
  for name in _bisect _bz2 _ctypes _heapq _json _lzma _multiprocessing _pickle _posixshmem _posixsubprocess _queue _random _socket _struct array binascii fcntl grp math mmap select zlib; do
    for file in "$lib/lib-dynload/$name".*.so; do if [ -f "$file" ]; then cp "$file" "$full/python/lib/$version/lib-dynload/"; fi; done
  done
  find "$full/python" -name __pycache__ -prune -exec rm -r {} +
fi
cp "$root/tools/import_disc.py" "$out/tools/"
cp "$root/extern/fzgx/tools/avlz.py" "$out/extern/fzgx/tools/"
cp "$root"/extern/fzgx/tools/consolidate/{hostconv,hostmodel_convert}.py "$out/extern/fzgx/tools/consolidate/"
cp "$root/LICENSE" "$out"/
cp "$root/README.md" "$root/LICENSE" "$top"/
mkdir "$top/docs" && cp -r "$root/docs/pictures" "$top/docs/"
cp "$root/data/initial_pipeline_cache.db" "$out"/
cp "$root/extern/aurora/LICENSE" "$out/licenses/aurora.txt"
cp "$root"/docs/licenses/{sdl3,nod,dawn}.txt "$out/licenses/"
for folder in "${DEPS:-$build/_deps}"/*-src; do
  name=$(basename "$folder" -src)
  for text in "$folder"/{LICENSE,LICENSE.txt,LICENSE.md,LICENSE.TXT,LICENSE-MIT,COPYING,LICENSE.MIT}; do
    if [ -f "$text" ]; then cp "$text" "$out/licenses/$name.txt"; break; fi
  done
done
for text in "$PYTHON/LICENSE.txt" "$PYTHON"/lib/python3.*/LICENSE.txt; do if [ -f "$text" ]; then cp "$text" "$out/licenses/python.txt"; fi; done
cp "${DEPS:-$build/_deps}/miniupnpc-src/miniupnpc/LICENSE" "$out/licenses/miniupnpc.txt"
[ -f "$out/licenses/python.txt" ] || { echo "Python's license is missing"; exit 1; }
find "$top" -type f | wc -l
