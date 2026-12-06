"""Code addresses taken as immediates by real instructions, that land in gaps.

    python tools/imm_seeds.py <default.xbe> <functions.json>

Disassembles every known function and collects `push imm32`, `mov reg, imm32`
and `mov [mem], imm32` whose value is inside a code section, is not a known
function start and is not inside any known function, and decodes as code.
Run 4's crash came from one of these: 0x00228E83 (`mov esi, 0x228e83` at
0x002298CC, a callback), after a jump table where gap_seeds' "right after a
ret" rule could not see it.
"""
import bisect
import json
import struct
import sys

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM

xbe = open(sys.argv[1], 'rb').read()
funcs = json.load(open(sys.argv[2]))
base = struct.unpack_from('<I', xbe, 0x104)[0]
nsec, secha = struct.unpack_from('<II', xbe, 0x11C)
secs = []
for i in range(nsec):
    fl, va, vsz, raw, rsz, na = struct.unpack_from('<6I', xbe, secha - base + i * 56)
    name = xbe[na - base:xbe.index(b'\0', na - base)].decode()
    secs.append((name, va, raw, rsz, bool(fl & 4)))
CODE = [s for s in secs if s[4] and s[0] != 'DOLBY' and not s[0].startswith('$$')]

ranges = sorted((int(f['start'], 16), int(f['end'], 16)) for f in funcs)
rstarts = [r[0] for r in ranges]
startset = set(rstarts)


def read(v, n):
    for _, va, raw, rsz, _ in secs:
        if va <= v < va + rsz:
            return xbe[raw + v - va: raw + min(v - va + n, rsz)]
    return b''


def in_code(v):
    return any(va <= v < va + rsz for _, va, _, rsz, _ in CODE)


def covered(v):
    i = bisect.bisect_right(rstarts, v) - 1
    return i >= 0 and ranges[i][0] <= v < ranges[i][1]


md = Cs(CS_ARCH_X86, CS_MODE_32)
md.detail = True
BAD = {'int3', 'hlt', 'in', 'out', 'insb', 'insd', 'outsb', 'outsd', 'cli', 'sti',
       'les', 'lds', 'arpl', 'bound', 'into', 'ljmp', 'lcall', 'enter', 'retf', 'iretd'}


def decodes(v):
    n = 0
    for i in md.disasm(read(v, 96), v):
        if i.mnemonic in BAD:
            return False
        n += 1
        if i.mnemonic in ('ret', 'jmp') or n >= 6:
            return True
    return False


found = {}
for a, b in ranges:
    for ins in md.disasm(read(a, b - a), a):
        if ins.mnemonic not in ('push', 'mov'):
            continue
        for op in ins.operands:
            if op.type != X86_OP_IMM:
                continue
            v = op.imm & 0xFFFFFFFF
            if v in startset or v < 0x11000 or not in_code(v) or covered(v):
                continue
            if decodes(v):
                found.setdefault(v, []).append(ins.address)

for v in sorted(found):
    print('0x%08X  from %s' % (v, ' '.join('0x%08X' % r for r in found[v][:4])))
print(len(found), 'candidates', file=sys.stderr)
