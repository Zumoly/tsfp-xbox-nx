"""Find code pointers in the XBE that land in gaps no detected function covers.

    python tools/gap_seeds.py <default.xbe> <functions.json> [--add <seed_functions.json>]

Every 4-byte word in every section (aligned and unaligned are both tried in
data sections; aligned only in code sections) whose value lies inside an
executable section, is not a known function start, and is not inside any
known function. The target must decode cleanly for 8 instructions and end no
earlier than the next known function. Seeds inside a function would split it,
so those are never proposed (Conker's notes: "a seed inside a function splits it").
All five runtime ICALL misses of runs 1-2 were this shape.
"""
import bisect
import json
import struct
import sys

from capstone import Cs, CS_ARCH_X86, CS_MODE_32

xbe = open(sys.argv[1], 'rb').read()
funcs = json.load(open(sys.argv[2]))
base = struct.unpack_from('<I', xbe, 0x104)[0]
nsec, secha = struct.unpack_from('<II', xbe, 0x11C)
secs = []
for i in range(nsec):
    fl, va, vsz, raw, rsz, na = struct.unpack_from('<6I', xbe, secha - base + i * 56)
    name = xbe[na - base:xbe.index(b'\0', na - base)].decode()
    secs.append((name, va, raw, rsz, bool(fl & 4)))      # flag 4: executable

CODE = [s for s in secs if s[4] and s[0] not in ('DOLBY',) and not s[0].startswith('$$')]
starts = sorted(int(f['start'], 16) for f in funcs)
ranges = sorted((int(f['start'], 16), int(f['end'], 16)) for f in funcs)
rstarts = [r[0] for r in ranges]
startset = set(starts)


def in_code(v):
    return any(va <= v < va + rsz for _, va, _, rsz, _ in CODE)


def covered(v):
    i = bisect.bisect_right(rstarts, v) - 1
    return i >= 0 and ranges[i][0] <= v < ranges[i][1]


def read(v, n):
    for _, va, raw, rsz, _ in secs:
        if va <= v < va + rsz:
            return xbe[raw + v - va: raw + min(v - va + n, rsz)]
    return b''


md = Cs(CS_ARCH_X86, CS_MODE_32)


ends = set(r[1] for r in ranges)


def boundary(v):
    """Right after a ret / ret n, int3 or nop padding, or where a known function ends."""
    if v in ends:
        return True
    b = read(v - 3, 3)
    if len(b) < 3:
        return False
    return b[2] in (0xC3, 0xCC, 0x90) or (b[0] == 0xC2 and b[2] == 0x00)


def decodes(v):
    nxt = starts[bisect.bisect_right(starts, v)] if bisect.bisect_right(starts, v) < len(starts) else v + 64
    ins = list(md.disasm(read(v, 64), v))
    if len(ins) < 8 and not any(i.mnemonic in ('ret', 'jmp') for i in ins):
        return False
    bad = ('int3', 'hlt', 'in', 'out', 'cli', 'sti', 'les', 'lds', 'arpl', 'bound', 'into', 'ljmp', 'lcall')
    for i in ins[:8]:
        if i.mnemonic in bad or i.address >= nxt:
            break
        if i.mnemonic in ('ret', 'jmp'):
            return True
    else:
        return True
    return False


found = {}
for name, va, raw, rsz, ex in secs:
    if name.startswith('$$') or name == '.XTLID':
        continue
    blob = xbe[raw:raw + rsz]
    step = 4 if ex else 1
    for off in range(0, len(blob) - 3, step):
        v = struct.unpack_from('<I', blob, off)[0]
        if v in startset or v < 0x11000 or not in_code(v) or covered(v):
            continue
        if not ex and off % 4 and (v & 0xF):
            continue                                  # unaligned words: only 16-aligned targets
        if boundary(v) and decodes(v):
            found.setdefault(v, []).append(va + off)

for v in sorted(found):
    print('0x%08X  from %s' % (v, ' '.join('0x%08X' % r for r in found[v][:4])))
print(len(found), 'candidates', file=sys.stderr)

if '--add' in sys.argv:
    path = sys.argv[sys.argv.index('--add') + 1]
    seeds = json.load(open(path))
    have = {int(e['start'], 16) for e in seeds if isinstance(e, dict) and 'start' in e}
    n = 0
    for v in sorted(found):
        if v in have:
            continue
        seeds.append({'start': '0x%08X' % v,
                      'note': 'tools/gap_seeds.py: pointer at %s to code in a gap no detected '
                              'function covers; decodes as code.' % ' '.join('0x%08X' % r for r in found[v][:3])})
        n += 1
    with open(path, 'w', newline='\n') as f:
        json.dump(seeds, f, indent=1)
        f.write('\n')
    print('added', n, 'seeds to', path, file=sys.stderr)
