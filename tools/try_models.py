#!/usr/bin/env python3
"""try_models.py ISO REGEX [COUNT]: convert models that match, draw each with carview, and say which fail. Pictures in build/models/."""
import concurrent.futures as cf, os, pathlib, re, subprocess, sys, tempfile
R = pathlib.Path(__file__).resolve().parent.parent
sys.path[:0] = [str(R / 'extern/fzgx/tools'), str(R / 'extern/fzgx/tools/consolidate')]
import avlz, hostmodel, hostmodel_convert as convert
from PIL import Image

iso, pattern, count = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 40
files = {n: d for n, d in hostmodel.disc_files(iso)}
names = [n for n in files if '.gma' in n and re.search(pattern, n)]
names = names[::max(1, len(names) // count)][:count]
out = R / 'build/models'; out.mkdir(parents=True, exist_ok=True)

def one(name):
    stem = name.replace('/', '__'); stem = stem[:stem.index('.gma')]
    try:
        plain = lambda n: avlz.decompress(files[n]) if n.endswith('.lz') else files[n]
        (out / f'{stem}.gma').write_bytes(convert.model_archive(plain(name)))
        tex = next((t for t in (name.replace('.gma', '.tpl'), re.sub(r'_0\d(emb)?\.gma', '.tpl', name)) if t in files), None)
        if tex: (out / f'{stem}.tpl').write_bytes(convert.texture_list(plain(tex)))
    except Exception as e:
        return name, f'convert: {e}'
    ppm = out / f'{stem}.ppm'; ppm.unlink(missing_ok=True)
    try:
        with tempfile.TemporaryDirectory(dir=out) as cache:      # runs in parallel would lock one shader cache
          p = subprocess.run([R / 'build/dev/carview', out / f'{stem}.gma', out / f'{stem}.tpl' if tex else '-', R / 'build/assets/carcmntex.tpl', ppm],
                           capture_output=True, text=True, timeout=40, errors='replace', env={**os.environ, 'CARVIEW_CACHE': cache})
    except subprocess.TimeoutExpired:
        return name, 'timeout'
    warn = sorted({l[:130] for l in p.stderr.splitlines() if 'destroyed' not in l})
    if p.returncode or not ppm.exists(): return name, f'rc={p.returncode} {warn[:2]}'
    picture = Image.open(ppm); colours = len(picture.getcolors(999999)); picture.save(out / f'{stem}.png'); ppm.unlink()
    return name, 'EMPTY' if colours < 3 else f'ok {colours}{"" if tex else " (no textures)"}' + (f' {warn[:2]}' if warn else '')

with cf.ThreadPoolExecutor(4) as pool:
    results = list(pool.map(one, names))
for name, r in results:
    if not r.startswith('ok') or '[' in r: print(name, r)
print(sum(r.startswith('ok') for _, r in results), 'of', len(results), 'drawn')
