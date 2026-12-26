"""split_module.py NUMBER ARCHIVE AR OBJECT...: Windows only. Puts a module's data into sections of its own, .mNN and .bNN, whose
ends modules.c marks (.mNN$a and .mNN$z), and packs the objects."""
import os, pathlib, struct, subprocess, sys

number, archive, ar, objects = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3], sys.argv[4:]
folder = pathlib.Path(f'{archive}.parts')
folder.mkdir(exist_ok=True)
names = {b'.data': f'.m{number}$m'.encode(), b'.bss': f'.b{number}$m'.encode()}
parts = []
for i, path in enumerate(objects):
    data = bytearray(pathlib.Path(path).read_bytes())
    machine, sections, _, _, _, optional, _ = struct.unpack_from('<2H3I2H', data)
    assert machine == 0x8664, path
    for k in range(sections):
        at = 20 + optional + 40 * k
        new = names.get(bytes(data[at:at + 8]).rstrip(b'\0'))
        if new:
            data[at:at + 8] = new.ljust(8, b'\0')
    parts.append(folder / f'{i}.o')
    parts[-1].write_bytes(data)
if archive.exists():
    os.remove(archive)
subprocess.run([ar, 'qc', archive, *parts], check=True)
