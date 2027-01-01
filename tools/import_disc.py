#!/usr/bin/env python3
"""import_disc.py ISO OUT [REGEX]: unpack your own disc image into the folder the port reads.
import_disc.py --mods MODS DISC OUT: prepare the changed files in the folders of MODS for the game in DISC, a folder this tool wrote.

The game's files are big-endian and hold 32-bit offsets that the game turns into pointers. This rewrites them once for a
64-bit little-endian machine, also inside archives and .lz files, so that the game's own loaders can use them as they are.
Streams (.adx .ahx .sfd), texts and pixels stay as they are. Nothing of the result may be shared: it is the game's data."""
import json, os, pathlib, re, struct, sys, time
R = pathlib.Path(__file__).resolve().parent.parent
sys.path[:0] = [str(R / 'extern/fzgx/tools'), str(R / 'extern/fzgx/tools/consolidate')]
import avlz, hostconv, hostmodel_convert as models


def part_of(image, at, size):
    """`image` is a path, or "fd:N" for a file that is open as number N: Android gives an app no path to what the player chose"""
    if image.startswith('fd:'):
        return b''.join(iter_parts(int(image[3:]), at, size))
    with open(image, 'rb') as f:
        f.seek(at)
        return f.read(size)


def iter_parts(fd, at, size):
    while size > 0 and (data := os.pread(fd, size, at)):
        yield data
        at, size = at + len(data), size - len(data)


def in_parallel(function, jobs):
    """The results of function(job), in any order. On several processors, for Python runs on one at a time."""
    count = max(1, min(12, (os.cpu_count() or 4) - 2))
    if sys.platform != 'android':
        import concurrent.futures as cf
        with cf.ProcessPoolExecutor(count) as pool:
            yield from pool.map(function, jobs, chunksize=4)
        return
    # Android has no semaphores for that module. Here the processes take numbers of jobs from one pipe and write lines to another.
    numbers, results = os.pipe(), os.pipe()
    children = []
    for _ in range(count):
        if child := os.fork():
            children.append(child)
            continue
        bad = 1
        try:
            os.close(numbers[1])
            while number := os.read(numbers[0], 4):
                line = json.dumps(function(jobs[int.from_bytes(number, 'little')]))
                os.write(results[1], line.encode() + b'\n')        # shorter than 4096, so that lines do not mix
            bad = 0
        finally:
            os._exit(bad)
    os.close(numbers[0]), os.close(results[1])
    with open(numbers[1], 'wb') as out:
        out.write(b''.join(i.to_bytes(4, 'little') for i in range(len(jobs))))
    with open(results[0], encoding='utf-8') as lines:
        yield from map(json.loads, lines)
    if any([os.waitpid(child, 0)[1] for child in children]):
        sys.exit('A process ended early. Is there enough memory?')


def disc_files(image):
    """{path: (offset, size)} of a GameCube disc image"""
    head = part_of(image, 0, 0x440)
    if head[:6] not in BOOT_PICTURES:
        sys.exit(f'{image}: not a disc of F-Zero GX, but {head[:6]!r}')
    table = part_of(image, *struct.unpack_from('>II', head, 0x424))
    count, files, folders = struct.unpack_from('>I', table, 8)[0], {}, []
    folders.append((count, ''))
    for i in range(1, count):
        name, start, size = struct.unpack_from('>3I', table, 12 * i)
        while i >= folders[-1][0]:
            folders.pop()
        text = table[12 * count + (name & 0xFFFFFF):].split(b'\0', 1)[0].decode('latin1')
        if text in ('', '.', '..') or re.search(r'[/\\:]', text):      # a changed disc could name a file outside the folder
            sys.exit(f'{image}: file {i} has the name {text!r}')
        if name >> 24:
            folders.append((size, f'{folders[-1][1]}{text}/'))
        else:
            files[folders[-1][1] + text] = start, size
    return files


def swapped(data, layout, start=0, count=None):
    """`data` with `count` records of `layout` from `start` on turned around (default: as many as fit)"""
    out, big = bytearray(data), struct.Struct('>' + layout)
    if count is None:
        count = (len(data) - start) // big.size
    for at in range(start, start + count * big.size, big.size):
        struct.pack_into('<' + layout, out, at, *big.unpack_from(data, at))
    return bytes(out)


def vehicle_setup(data):
    """.fmi: CarFmi (game/main_rel/car_fmi.h): 8 burners from 0x40, joints from 0x208; the file can end early"""
    out = bytearray(data)
    for at in range(0x40, 0x200, 0x38):
        if at + 0x38 <= len(data):
            struct.pack_into('<4x13f', out, at, *struct.unpack_from('>4x13f', data, at))
            out[at:at + 4] = data[at:at + 4]
    for at in range(0x208, 0x320, 0x14):
        if at + 12 <= len(data):
            struct.pack_into('<3f', out, at, *struct.unpack_from('>3f', data, at))
    return bytes(out)


def lip_sync(data):
    """.ltt: a count, then words with a 3-bit field above a 29-bit one; compilers here put the first field lowest"""
    count = struct.unpack_from('>I', data)[0]
    count = min(count, len(data) // 4 - 1)
    words = struct.unpack_from(f'>{count}I', data, 4)
    return struct.pack(f'<{count + 1}I', count, *(w >> 29 | (w << 3 & 0xFFFFFFFF) for w in words)) + data[4 + 4 * count:]


def interview(data):
    """dlg/*_int*.bin: 16 InterviewScript (game/interview_script.h); the last field becomes a 64-bit pointer"""
    layout = '4h' + 'h18sf' * 5 + 'fh16shh18s2f128s'
    size = struct.calcsize('>' + layout)
    old, new = 16 * (size + 4), 16 * (size + 4 + 8)
    out = bytearray()
    for i in range(16):
        at = i * (size + 4)
        fields = struct.unpack_from('>' + layout, data, at)
        text = struct.unpack_from('>I', data, at + size)[0]
        out += struct.pack('<' + layout, *fields) + bytes(-size % 8) + struct.pack('<Q', text - old + 16 * (size + -size % 8 + 8))
    return bytes(out) + data[old:]


def archive(data):
    """.arc: header and entries turned around, the files inside converted and moved to where they now fit"""
    fst, _, _ = struct.unpack_from('>3I', data, 4)
    count = struct.unpack_from('>I', data, fst + 8)[0]
    names = fst + 12 * count
    entries = [list(struct.unpack_from('>3I', data, fst + 12 * i)) for i in range(count)]
    out = bytearray(swapped(data[:min([p for a, p, _ in entries if not a >> 24], default=len(data))], '8I', 0, 1))
    for entry in entries[1:]:
        kind, at, size = entry
        if kind >> 24:
            continue
        name = data[names + (kind & 0xFFFFFF):].split(b'\0', 1)[0].decode('latin1')
        inner = convert(name, data[at:at + size])
        out += bytes(-len(out) % 32)
        entry[1:] = len(out), len(inner)
        out += inner
    out += bytes(-len(out) % 32)
    for i, entry in enumerate(entries):
        struct.pack_into('<3I', out, fst + 12 * i, *entry)
    return bytes(out)


def car_data(data):
    """game/cardata.lz: unpacked, with the names filled in as main_load_car_data does, for the address the game uses"""
    plain, base, old, new = avlz.decompress(data).ljust(0x6000, b'\0'), 0x23800000, 0xB4, 0xB8
    where = {}      # start of each block in the file -> in CarData (game/machine_parameters.h) with 64-bit names
    at = 0
    for start, count, tail in ((0, 41, 0x1F04 - 0x1CD4), (0x1F04, 75, 0xC40)):
        at += -at % 8
        where[start] = at
        at += count * new
        where[start + count * old] = at
        at += tail
    out = bytearray(at + -at % 8)

    def machine(start, index, name):
        record = plain[start + index * old:][:old]
        words = struct.unpack('<45I', record)
        struct.pack_into('<QI', out, where[start] + index * new, base + name, words[1])
        struct.pack_into('<43I', out, where[start] + index * new + 12, *words[2:])
    name = where[0x1CD4] + 0xC
    out[where[0x1CD4]:where[0x1CD4] + 0x230] = plain[0x1CD4:0x1F04]
    for i in range(40, -1, -1):
        machine(0, i, name)
        name = out.index(b'\0', name) + 1
    out[where[0x53C0]:where[0x53C0] + 0xC40] = plain[0x53C0:0x6000]
    for i in range(75):
        machine(0x1F04, i, where[0x53C0])
    return bytes(out)


def sound_bank(data):
    """snd/normal_se/PACK*.bin: a sound bank ("DTPK", "TBLD") and its waves ("PCMD"). Records are those of sasnd.h."""
    out, done = bytearray(data), set()

    def swap(layout, at, limit):
        size = struct.calcsize('>' + layout)
        if at in done:          # several offsets may lead to one record
            return
        if at + size > limit:
            raise ValueError(f'a record at {at:#x} crosses {limit:#x}')
        done.add(at)
        struct.pack_into('<' + layout, out, at, *struct.unpack_from('>' + layout, data, at))

    def words(at):
        return struct.unpack_from('>H', data, at)[0]

    def longs(at):
        return struct.unpack_from('>I', data, at)[0]

    header = data.index(b'gcaxTBLD')        # 0xA0, or 0x20 in the European version
    fields, late = header + 0x20, header == 0x20
    # the European version counts from the start of the file, whose header has the size, and has longer records
    size, bank = (longs(0xC) + 0x20, 0) if late else (longs(header + 0xC), fields)
    waves, end = bank + size, bank + size
    swap(f'{header // 4}I', 0, end)         # file header and area sizes
    swap('8I', header, end)     # the bank's header; the loader reads on into the bank itself
    swap('2I', fields, end)       # +8: slot count, +0xC: bank and effect ids, single bytes
    swap('11I', fields + 0x10, end)
    swap('8I', waves, len(data))
    if not late:
        swap('I', waves + 0x20, len(data))
    lists, programs, _, sequences, common, tracks, effects, other, samples = struct.unpack_from('>9I', data, fields + 0x18)

    swap(f'{(words(bank + lists) >> 8) + 2}H', bank + lists, end)

    def note(at):
        swap('2BH8B4h12B', at, end)
        swap('2f2H4x4H' if late else '2f2H', at + 0x20, end)

    def program(at):
        swap('4H', at + 8, end)
        for offset in struct.unpack_from('>4H', data, at + 8):
            if offset:
                layer, mode = at + offset, data[at]
                count = words(layer)
                swap('H', layer, end)
                if mode == 1:
                    lowest, highest = data[layer + 0x20], data[layer + 0x21]
                    for i in range(highest - lowest + 1):
                        swap('H', layer + 0x22 + 2 * i, end)
                        if words(layer + 0x22 + 2 * i):
                            note(layer + words(layer + 0x22 + 2 * i))
                else:
                    for i in range(count + (mode != 0)):
                        note(layer + 0x20 + (0x40 if late else 0x30) * i)

    if programs:
        top = bank + programs
        swap(f'{(words(top) >> 8) + 2}H', top, end)
        for i in range((words(top) >> 8) + 1):
            if words(top + 2 + 2 * i):
                group = top + words(top + 2 + 2 * i)
                swap(f'{(words(group) >> 8) + 2}H', group, end)
                for k in range((words(group) >> 8) + 1):
                    if words(group + 2 + 2 * k):
                        program(group + words(group + 2 + 2 * k))
    if common:
        program(bank + common)

    if sequences:               # the events themselves are bytes, and the driver turns the order lists around (BE32)
        top = bank + sequences
        for i in range(data[top] + 1):
            swap('I', top + 4 + 4 * i, end)
            group = top + (longs(top + 4 + 4 * i) & 0xFFFF)
            for k in range(data[group] + 1):
                swap('I', group + 4 + 4 * k, end)

    if tracks:
        top = bank + tracks
        for i in range(data[top] + 1):
            swap('I', top + 4 + 4 * i, end)
            region = record = top + longs(top + 4 + 4 * i)
            region += 8
            for _ in range(data[record] + 1):
                swap('H', region + 2, end)
                zones = region + (0x10 if late else 0xC)
                if late:
                    swap('H', region + 8, end)
                # The driver may use the entry behind the last. That can be the first of the next list, which knows better what it is.
                for extra in (False, True):
                    for k in range(6):
                        count, offset = data[zones + 2 * k], data[zones + 1 + 2 * k]
                        layout = '2BHh' if k == 3 else '2Bh'            # the pitch needs more bits
                        for z in (count,) if extra else range(count):
                            at = zones + offset + struct.calcsize('>' + layout) * z
                            if at + struct.calcsize('>' + layout) <= region + data[region]:
                                swap(layout, at, end)
                region += data[region]

    if effects:                 # whole numbers up to the next section
        after = min(o for o in (common, tracks, other, samples, size) if o > effects)
        swap(f'{(after - effects) // 4}I', bank + effects, end)

    top = bank + samples
    swap('I', top, end)
    for i in range(longs(top) + 1):
        at = top + 4 + 0x44 * i
        swap('3I23H2BH2xI', at, end)
        start, _, last = struct.unpack_from('>3I', data, at)
        kind, stereo = data[at + 0x3A], data[at + 0x3B]
        if kind & 3 == 0:       # plain 16-bit samples
            for part in (0, longs(at + 0x40))[:1 + (stereo == 1)]:
                first = waves + 0x20 + start + part
                # the last wave of a European bank claims two samples more than the file has
                swap(f'{min(last + (not late), (len(data) - first) // 2)}h', first, len(data))
    return bytes(out)


def ghost(data):
    """staff_ghost and story_ghost: GhostHeader, then GhostFrame records (ghost_types.h)"""
    out = bytearray(data)
    for at, size in [(0x18, 2), (0x1C, 4), (0x20, 4), (0x26, 2)]:
        out[at:at + size] = data[at:at + size][::-1]
    for at in range(0x28, len(data) - 15, 16):
        for part, size in (4, 2), (6, 2), (8, 4), (12, 4):
            out[at + part:at + part + size] = data[at + part:at + part + size][::-1]
    return bytes(out)


CONVERTERS = [
    (r'\.gma$', models.model_archive), (r'\.tpl$', models.texture_list), (r'\.arc$', archive),
    (r'\.skl$', hostconv.skeleton), (r'\.mta$', hostconv.motions), (r'\.mal$', hostconv.motion_list),
    (r'\.fmi$', vehicle_setup), (r'\.ltt$', lip_sync), (r'_int_?\w?\.bin$', interview),
    (r'COLI_COURSE\d+(_\w+)?$', lambda d: hostconv.convert(d, hostconv.COURSE, 'File')[0]),
    (r'^ghost\d+\.(dat|bin)$', ghost),
    (r'^PACK\d\.bin$', sound_bank),
    (r'livecam_stage_\w+\.bin$', lambda d: swapped(d, 'If' + 'I7fh2x' * 2 + 'h2x')),
    (r'livecam_ball_\d+\.bin$', lambda d: swapped(d, 'f')),
    (r'livecam_\d+\.bin$', lambda d: swapped(d, 'I6fh2xfB3x')),
]


def convert(name, data):
    if name == 'cardata.lz':
        return car_data(data)
    if name.endswith('.lz'):
        plain = avlz.decompress(data)
        done = convert(name[:-3], plain)
        return data if done is plain else hostconv.pack(done)
    for pattern, function in CONVERTERS:
        if re.search(pattern, name) and data:
            return function(data)
    return data


BOOT_PICTURES = {b'GFZE01': 0x80095EC0, b'GFZP01': 0x80097DA0, b'GFZJ01': 0x80095520}      # boot_picture_image in main.dol


def boot_picture(image, out):
    """The logo at start-up is data of the main program, not a file."""
    at, length = BOOT_PICTURES[part_of(image, 0, 6)], 0x8C000
    dol = struct.unpack('>I', part_of(image, 0x420, 4))[0]
    head = struct.unpack('>54I', part_of(image, dol, 0xD8))
    for offset, address, size in zip(head[:18], head[18:36], head[36:54]):
        if address <= at and at + length <= address + size:
            pathlib.Path(out, 'port').mkdir(parents=True, exist_ok=True)
            pathlib.Path(out, 'port', 'boot_picture.bin').write_bytes(part_of(image, dol + offset + at - address, length))
            return
    sys.exit(f'{image}: no boot picture')


def one(job):
    image, out, name, offset, size, other = job
    data = part_of(image, offset, size)
    if other:
        other = part_of(image, *other)
    start = time.time()
    try:
        if len(data) != size:       # music and videos are copied without a look
            raise ValueError(f'the disc image ends early: {len(data)} of {size} bytes')
        if other and name.endswith('.tbl'):     # the bank says what the waves are
            done = sound_bank(data + other)[:size]
        elif other:
            done = sound_bank(other + data)[len(other):]
        else:
            done = convert(name.rsplit('/', 1)[-1], data)
    except Exception as e:
        return name, f'{type(e).__name__}: {e}', 0
    path = pathlib.Path(out, name)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(done)
    return name, None, time.time() - start


FORMAT = 2      # of the folder as a whole; first_start.cpp has the same number, and asks for the disc again when a folder has a lower one
CHANGED_FORMAT = 3      # of changed files alone: they are only prepared again


CLASSES = ['novice', 'standard', 'expert', 'master', 'gachinko']
RULES = {'vs_racers': lambda v: int(v) if 5 <= int(v) <= 30 else None,        # cars in VS Battle with CPU rivals; the game has 4
         'vs_class': lambda v: CLASSES.index(v),        # how good those rivals are; the game takes standard
         'grip': lambda v: ['normal', 'perfect'].index(v)}       # perfect: every machine goes where its nose points


def read_rules(path):
    """({name: number}, [what is wrong]) of a rules.txt: lines `name = value`, and # before a remark. game.c does what they say."""
    rules, wrong = {}, []
    data = path.read_bytes()
    text = data.decode('utf-16' if data[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8-sig', 'replace')      # as Windows' editor saves them
    for line in text.splitlines():
        line = line.split('#')[0].strip().lower()
        if not line:
            continue
        name, _, value = (part.strip() for part in line.partition('='))
        try:
            number = RULES[name](value)
        except (KeyError, ValueError):
            number = None
        if number is None:
            wrong.append(f'{path.parent.name}: rules.txt has a line this version does not know: {line}')
        else:
            rules[name] = number
    return rules, wrong


KINDS = [(r'stage/coli_course', 'course'), (r'stage/|bg/', 'scenery'), (r'vehicle|game/cardata', 'machines'), (r'chara/|motion/|lip/', 'pilots'),
         (r'snd/|.*\.(adx|aix|ahx)$', 'sound'), (r'movie/', 'movies'), (r'(story|staff)_ghost/', 'ghosts')]


COURSES = {1: 'Twist Road', 3: 'Serial Gaps', 5: 'Multiplex', 7: 'Aero Dive', 8: 'Loop Cross', 9: 'Half Pipe', 10: 'Intersection', 11: 'Mobius Ring',
           13: 'Long Pipe', 14: 'Drift Highway', 15: 'Cylinder Knot', 16: 'Split Oval', 17: 'Undulation', 21: 'Dragon Slope', 24: 'Trident',
           25: 'Lateral Shift', 26: 'Surface Slide', 27: 'Ordeal', 28: 'Slim-Line Slits', 29: 'Double Branches', 31: 'Screw Drive', 32: 'Meteor Stream',
           33: 'Cylinder Wave', 34: 'Thunder Road', 35: 'Spiral', 36: 'Sonic Oval', **{36 + n: f'Story chapter {n}' for n in range(1, 10)}}
SAYS = {'vs_racers': lambda n: f'{n} machines in VS Battle', 'vs_class': lambda n: f'{CLASSES[n]} rivals in VS Battle',
        'grip': lambda n: 'perfect handling for every machine' if n else 'handling as in the game'}


def about_mod(files, rules, replaced, code):
    """What the menu says of a mod, in one line. files: {name on the disc: file}; replaced: {later mod: how many of them it changes too}."""
    kinds = {}
    for name in files:
        low = name.lower()
        kind = next((kind for pattern, kind in KINDS if re.match(pattern, low)), 'other files')
        if kind == 'course':
            number = int(re.search(r'(\d*)\D*$', low.split('.')[0]).group(1) or 0)
            kind = COURSES.get(number, f'course {number}')
        elif low == 'game/cardata.lz':
            kind = "machines' values"
        kinds[kind] = None
    names = list(kinds)
    says = [f'Changes {", ".join(names[:5])}{" and more" if len(names) > 5 else ""} ({len(files)} file{"s" * (len(files) != 1)}).'] if files else []
    says += [f'Rules: {", ".join(SAYS[name](value) for name, value in rules.items())}.'] if rules else []
    says += [f'"{other}" comes later and replaces {count} of them.' for other, count in replaced.items()]
    says += ['Its changes to the console\'s program are left out.'] if code else []
    return ' '.join(says) or 'Nothing in it is a file of the game.'


def mod_files(mods, disc):
    """({name on the disc: changed file}, {rule: number}, [what is wrong], [(mod, what it changes)]). A mod whose folder's name begins with
    a dot is off, and only described. A mod is a folder in `mods`; of two that change one file the later name counts.
    Its files lie as on the disc, or anywhere when only one file of the disc has their name."""
    known = {p.relative_to(disc).as_posix().lower(): p.relative_to(disc).as_posix() for p in disc.rglob('*') if p.is_file()}
    known = {low: name for low, name in known.items() if not low.startswith('port/')}
    alone = {}
    for name in known.values():
        alone.setdefault(name.rsplit('/', 1)[-1].lower(), []).append(name)
    found, rules, wrong, seen = {}, {}, [], []
    for mod in sorted((p for p in mods.iterdir() if p.is_dir() and not p.name.startswith(('.git', '.Trash'))), key=lambda p: p.name.removeprefix('.').lower()):
        code, mine, lines, bad = False, {}, {}, []
        for path in sorted(p for p in mod.rglob('*') if p.is_file()):
            parts = path.relative_to(mod).as_posix().lower().split('/')
            if parts[-1].endswith(('.rel', '.dol')) or parts[-1] == 'line__.bin':
                code = True
                continue
            if parts[-1] in ('rules.txt', 'rules.txt.txt'):     # Windows hides the second ending
                lines, bad = read_rules(path)
                continue
            name = next((known['/'.join(parts[i:])] for i in range(len(parts)) if '/'.join(parts[i:]) in known), None)
            same = alone.get(parts[-1], [])
            if name or len(same) == 1:
                mine[name or same[0]] = path
        seen.append((mod.name, mine, lines, code))
        if mod.name.startswith('.'):
            continue
        found.update(mine)
        rules.update(lines)
        wrong += bad
        if code:
            wrong.append(f'{mod.name}: it also changes the program of the console, which this port does not use. That part is left out.')
        elif not mine and not lines and not bad:
            wrong.append(f'{mod.name}: none of its files has the name of a file of the game.')
    about = []
    for i, (name, mine, lines, code) in enumerate(seen):
        later = {} if name.startswith('.') else {n: len(mine.keys() & theirs.keys()) for n, theirs, *_ in seen[i + 1:]}
        about.append([name.removeprefix('.'), about_mod(mine, lines, {n: count for n, count in later.items() if count}, code)])
    return found, rules, wrong, about


def one_mod(job):
    name, path, disc, out = job
    try:
        if re.search(r'/PACK\d\.', name) and pathlib.Path(disc, name).with_suffix('.tbl').exists():
            raise ValueError('sound banks of the European version cannot be changed yet')
        done = convert(name.rsplit('/', 1)[-1], pathlib.Path(path).read_bytes())
    except Exception as e:
        return name, f'{path}: {type(e).__name__}: {e}'
    to = pathlib.Path(out, name)
    to.parent.mkdir(parents=True, exist_ok=True)
    fresh = to.with_name(to.name + '.new')
    fresh.write_bytes(done)
    fresh.replace(to)
    return name, None


def prepare_mods(mods, disc, out):
    """Only what changed since the last time. Ends with 2 when something is new and wrong; OUT/problems.txt says what."""
    mods, disc, out = map(pathlib.Path, (mods, disc, out))
    found, rules, wrong, about = mod_files(mods, disc)
    state = out / 'state.json'
    now = {'format': CHANGED_FORMAT, 'wrong': wrong, 'rules': rules, 'about': about, 'files': {n: [str(p), p.stat().st_mtime_ns, p.stat().st_size] for n, p in sorted(found.items())}}
    try:
        before = json.loads(state.read_text())
    except (OSError, ValueError):
        before = {}
    if before == now:
        return 0
    old = before.get('files', {}) if before.get('format') == CHANGED_FORMAT else {}
    out.mkdir(parents=True, exist_ok=True)
    state.unlink(missing_ok=True)       # it is written last: a run that was stopped is done again
    for path in [p for p in out.rglob('*') if p.is_file()]:
        name = path.relative_to(out).as_posix()
        if old.get(name) is None or old[name] != now['files'].get(name):
            path.unlink()
    jobs = [(n, str(p), str(disc), str(out)) for n, p in found.items() if not (out / n).exists()]
    done = list((in_parallel if len(jobs) > 3 else map)(one_mod, jobs))
    failed = [error for _, error in done if error]
    known = not failed and wrong == before.get('wrong')          # only the choice of mods is another
    wrong = wrong + failed
    print(f'{sum(not e for _, e in done)} changed files prepared')
    for line in wrong:
        print(line)
    if rules:
        (out / 'rules.txt').write_text(''.join(f'{name} {number}\n' for name, number in sorted(rules.items())))
    (out / 'mods.txt').write_text(''.join(f'{name}\t{text}\n' for name, text in about), 'utf-8', newline='\n')
    (out / 'problems.txt').write_text(''.join(line + '\n' for line in wrong), 'utf-8')
    state.write_text(json.dumps(now))
    return 2 if wrong and not known else 0


def main():
    if len(sys.argv) == 5 and sys.argv[1] == '--mods':
        sys.exit(prepare_mods(*sys.argv[2:]))
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    image, out, pattern = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else ''
    files = disc_files(image)
    partner = {'.tbl': '.bin', '.bin': '.tbl'}      # a sound bank and its waves are two files in the European version
    jobs = [(image, out, n, *place, re.search(r'/PACK\d\.\w+$', n) and files.get(n[:-4] + partner[n[-4:]]))
            for n, place in files.items() if re.search(pattern, n)]
    jobs.sort(key=lambda j: -j[4] * ('.lz' in j[2]))
    boot_picture(image, out)
    slow, bad = [], 0
    for name, error, seconds in in_parallel(one, jobs):
        slow.append((seconds, name))
        if error:
            bad += 1
            print(f'{name}: {error}')
        if 'FZGX_PROGRESS' in os.environ and len(slow) % 40 == 0:
            print(f'progress {len(slow) * 100 // len(jobs)}', flush=True)
    print(f'{len(jobs) - bad} of {len(jobs)} files written to {out}; slowest {max(slow)}')
    if not bad and not pattern:
        pathlib.Path(out, 'port', 'format').write_text(f'{FORMAT}\n')
    sys.exit(bad != 0)


if __name__ == '__main__':
    main()
