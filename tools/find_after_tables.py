"""Function starts hidden right after a jump table: for every
`jmp dword ptr [reg*4 + T]` (+ optional `movzx reg, byte ptr [reg + I]` index
table) in the disassembly, measure the tables (pointer entries back into the
same function; index bytes up to the preceding `cmp reg, N` + 1) and propose
the first non-padding address after them when no function starts there and it
lies inside some detected function (i.e. the table was decoded as code).
usage: find_after_tables.py default.xbe functions.json text.asm > seeds.json"""
import json, re, struct, sys, bisect
xbe, fj, asm = sys.argv[1:4]
d = open(xbe, 'rb').read()
off = lambda va: va - 0x12000 + 0x2000
F = json.load(open(fj))
rng = sorted((int(f['start'], 16), int(f['end'], 16)) for f in F)
st = [r[0] for r in rng]; starts = set(st)
def owner(v):
    i = bisect.bisect_right(st, v) - 1
    return rng[i] if i >= 0 and rng[i][0] <= v < rng[i][1] else None
cur = None; cmpn = None; out = {}
for line in open(asm, encoding='utf-8', errors='replace'):
    m = re.match(r'^sub_([0-9A-F]{8}):', line)
    if m: cur = int(m.group(1), 16); cmpn = None; continue
    m = re.match(r'^  0x([0-9A-F]{8})\s+[0-9a-f]+\s+(\S+)\s+(.*)', line)
    if not m or cur is None: continue
    ins, ops = m.group(2), m.group(3)
    c = re.match(r'e?\w+, (0x[0-9a-f]+|\d+)\s*$', ops)
    if ins == 'cmp' and c: cmpn = int(c.group(1), 0)
    t = None
    j = re.search(r'jmp\s*$', ins) and re.search(r'\[e\w\w\*4 \+ (0x[0-9a-f]+)\]', ops)
    if j: t = ('ptr', int(j.group(1), 16))
    k = ins == 'movzx' and re.search(r'byte ptr \[e\w\w \+ (0x[0-9a-f]+)\]', ops)
    if k and cmpn is not None: t = ('idx', int(k.group(1), 16))
    if not t or not (0x12000 <= t[1] < 0x27F640): continue
    kind, a = t
    o = owner(cur)
    if kind == 'ptr':
        n = 0
        while True:
            v = struct.unpack_from('<I', d, off(a + 4 * n))[0]
            if not (o and o[0] <= v < max(o[1], a)) and not (cur <= v < a): break
            n += 1
        end = a + 4 * n
    else:
        end = a + cmpn + 1
    e = end
    while d[off(e)] in (0xCC, 0x90): e += 1
    if e in starts or not owner(e) or e - end > 16: continue
    if d[off(e)] in (0x00,): continue
    out.setdefault(e, "auto (find_after_tables.py): code right after a %s table at 0x%08X in sub_%08X" % (kind, a, cur))
json.dump([{"start": "0x%08X" % a, "note": n} for a, n in sorted(out.items())], sys.stdout, indent=1)
print("\n%d candidates" % len(out), file=sys.stderr)
