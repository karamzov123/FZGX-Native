#!/usr/bin/env python3
"""Unpack one model or texture file of the user's disc and convert it for a 64-bit little-endian host.

  convert_model.py ISO DISC-PATH OUT      or      convert_model.py ISO --list REGEX

Uses the reference converters of the decomp (extern/fzgx/tools). OUT must stay outside the repository's tracked files.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent / 'extern/fzgx/tools'
sys.path[:0] = [str(ROOT), str(ROOT / 'consolidate')]
import avlz, hostmodel, hostmodel_convert as convert

iso, *rest = sys.argv[1:]
if rest[0] == '--list':
    for name, data in hostmodel.disc_files(iso):
        if re.search(rest[1], name): print(len(data), name)
else:
    path, out = rest
    data = next((d for n, d in hostmodel.disc_files(iso) if n == path), None)
    if data is None: raise SystemExit(f'{path} is not on the disc')
    if path.endswith('.lz'): data = avlz.decompress(data)
    pathlib.Path(out).parent.mkdir(parents=True, exist_ok=True)
    pathlib.Path(out).write_bytes(convert.model_archive(data) if '.gma' in path else convert.texture_list(data))
