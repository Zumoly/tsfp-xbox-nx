"""Find function starts tools.disasm missed in an XBE.
  1. code right after int3 (0xCC) padding, 16-aligned, not inside any known function
  2. dwords in any section that point into executable sections at a spot no
     function covers and that follows a ret / ret N / int3 / jmp
Prints JSON seed entries. Usage: find_missed_funcs.py default.xbe functions.json"""
import json, struct, sys, bisect
xbe, fj = sys.argv[1], sys.argv[2]
d = open(xbe, 'rb').read()
base = struct.unpack_from('<I', d, 0x104)[0]
n = struct.unpack_from('<I', d, 0x11C)[0]; sh = struct.unpack_from('<I', d, 0x120)[0] - base
secs = []
for i in range(n):
    fl, va, vs, ra, rs, na = struct.unpack_from('<6I', d, sh + i * 56)
    secs.append((d[na - base:d.index(b'\0', na - base)].decode(), va, vs, ra, rs, fl))
CODE = {'.text', 'DSOUND', 'XGRPH', 'D3D', 'XPP', 'XMV', 'XONLINE', 'XNET'}  # TSFP sections
code = [s for s in secs if s[0] in CODE]
F = json.load(open(fj))
rng = sorted((int(f['start'], 16), int(f['end'], 16)) for f in F)
starts = [a for a, _ in rng]
def covered(v):
    i = bisect.bisect_right(starts, v) - 1
    return i >= 0 and rng[i][0] <= v < rng[i][1]
def byte(v):
    for nm, va, vs, ra, rs, fl in code:
        if va <= v < va + rs: return d[ra + v - va]
    return None
def incode(v):
    return any(va <= v < va + rs for nm, va, vs, ra, rs, fl in code)
known_starts = set(starts)
found = {}
# 1. after int3 padding
for nm, va, vs, ra, rs, fl in code:
    for o in range(16, rs, 16):
        if d[ra + o - 1] == 0xCC and d[ra + o - 2] == 0xCC and d[ra + o] not in (0xCC, 0x00) and (va + o) not in known_starts:
            found.setdefault(va + o, 'after int3 padding in ' + nm + ('' if not covered(va + o) else ' (inside a detected function)'))
# 1b. a function that starts on int3 padding: the real entry is the first non-CC byte
for a, e in rng:
    if byte(a) == 0xCC:
        v = a
        while v < e and byte(v) == 0xCC: v += 1
        if v < e and v not in known_starts:
            found.setdefault(v, 'function 0x%08X starts on int3 padding' % a)
# 2. code pointers in data
known = set(starts)
for nm, va, vs, ra, rs, fl in secs:
    for o in range(0, rs - 3, 4):
        v = struct.unpack_from('<I', d, ra + o)[0]
        if not incode(v) or v in known or covered(v): continue
        p = byte(v - 1); p3 = byte(v - 3); p5 = byte(v - 5)
        if p in (0xC3, 0xCC) or p3 == 0xC2 or p5 == 0xE9:
            found.setdefault(v, 'pointer at 0x%08X (%s)' % (va + o, nm))
out = [{"start": "0x%08X" % a, "note": "auto: " + why} for a, why in sorted(found.items())]
json.dump(out, sys.stdout, indent=1)
print('\n', len(out), 'candidates', file=sys.stderr)
