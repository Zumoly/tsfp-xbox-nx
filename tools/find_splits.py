"""Propose --coalesce-functions entries for functions split by weak entries.

A stub (unresolved target) inside function O, reached by a jump/jcc from a
fragment F that lies after O and was detected only by a weak method
(tail_jump_alias, seed_vtable_thunk, gap_prologue, cc_boundary, ...), means F is
O's continuation. Propose O.start..max(end) with every interior start, if no
interior has a prologue, callers or an external entry.
usage: find_splits.py stubs.c functions.json xrefs.json > entries.json"""
import json, re, sys, bisect, collections
stubs_c, fj, xj = sys.argv[1:4]
stubs = [int(m, 16) for m in re.findall(r'^void sub_([0-9A-F]{8})\(void\)', open(stubs_c).read(), re.M)]
F = json.load(open(fj))
info = {int(f['start'], 16): f for f in F}
rng = sorted((int(f['start'], 16), int(f['end'], 16)) for f in F)
st = [r[0] for r in rng]
def owner(v):
    i = bisect.bisect_right(st, v) - 1
    return rng[i] if i >= 0 and rng[i][0] <= v < rng[i][1] else None
def weak(a):
    f = info[a]
    return not (f.get('has_prologue') or f.get('called_by') or f.get('external_entry'))
by = collections.defaultdict(list)
for x in json.load(open(xj)):
    try: by[int(x['to'], 16)].append((int(x['from'], 16), x['type']))
    except Exception: pass
props = {}
for s in stubs:
    o = owner(s)
    if not o: continue
    for frm, t in by.get(s, []):
        if t not in ('jump', 'cond_jump'): continue
        fo = owner(frm)
        if not fo or fo[0] <= o[0]: continue
        start, end = o[0], max(o[1], fo[1])
        if start in props: start, end = start, max(end, props[start][1])
        props[start] = (start, end)
out, skipped = [], []
for start, (a, end) in sorted(props.items()):
    interior = [x for x in st if a < x < end]
    bad = [hex(x) for x in interior if not weak(x)]
    if bad:
        skipped.append((hex(a), hex(end), bad)); continue
    out.append({"start": "0x%08X" % a, "end": "0x%08X" % end,
                "coalesce_starts": ["0x%08X" % x for x in interior],
                "ignore_detection_method": True,
                "note": "auto (find_splits.py): stub inside reached by a jump from a later weak fragment"})
json.dump(out, sys.stdout, indent=1)
print("\n%d proposed, %d skipped (strong interior): %s" % (len(out), len(skipped), skipped), file=sys.stderr)
