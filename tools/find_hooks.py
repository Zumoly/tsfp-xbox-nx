"""Find the XDK 5849 library functions that src/recomp_manual.c overrides.

    python tools/find_hooks.py <default.xbe> <functions.json>

Each hook is located by bytes that do not move between titles (constants,
register offsets), then mapped to the function that contains the hit.
Prints one line per hook: name, hit address(es), containing function(s).
"""
import json
import re
import struct
import sys

xbe = open(sys.argv[1], 'rb').read()
funcs = json.load(open(sys.argv[2]))
base = struct.unpack_from('<I', xbe, 0x104)[0]
nsec, secha = struct.unpack_from('<II', xbe, 0x11C)

sections = []
for i in range(nsec):
    o = secha - base + i * 56
    fl, va, vsz, raw, rsz, nameaddr = struct.unpack_from('<6I', xbe, o)
    n = xbe[nameaddr - base:xbe.index(b'\0', nameaddr - base)].decode()
    sections.append((n, va, raw, rsz))

starts = sorted((int(f['start'], 16), int(f['end'], 16), f['name']) for f in funcs)


def owner(va):
    lo, hi = 0, len(starts)
    while lo < hi:
        m = (lo + hi) // 2
        if starts[m][0] <= va:
            lo = m + 1
        else:
            hi = m
    if lo and starts[lo - 1][0] <= va < starts[lo - 1][1]:
        return starts[lo - 1][2]
    return '?'


def find(pat, secs=None):
    """pat: regex over bytes. Returns VAs of matches in the given sections."""
    out = []
    for n, va, raw, rsz in sections:
        if secs and n not in secs:
            continue
        blob = xbe[raw:raw + rsz]
        for m in re.finditer(pat, blob, re.S):
            out.append(va + m.start())
    return out


def show(name, hits):
    owners = sorted({owner(h) for h in hits})
    print('%-22s %2d hit(s) %s -> %s' % (name, len(hits),
          ' '.join('%08X' % h for h in hits[:6]), ' '.join(owners[:6])))


CODE = ('.text', 'D3D', 'XGRPH', 'DSOUND', 'XMV', 'XPP')
show('memmove prologue', find(re.escape(bytes.fromhex('558BEC5756 8B750C 8B4D10 8B7D08')), CODE))
show('_ftol2 body', find(re.escape(bytes.fromhex('D9542418 DF7C2410 DF6C2410')), CODE))
show('ac97 reset', find(re.escape(bytes.fromhex('C6800B01C0FE02')), CODE))
show('dsp add 0x810', find(rb'\x81[\xC0-\xC7]\x10\x08\x00\x00|\x05\x10\x08\x00\x00', ('DSOUND',)))
show('ep watchdog cccccc', find(rb'\x81[\x38-\x3F\x78-\x7F].?\xCC\xCC\xCC\x00', ('DSOUND',)))
show('pfb 0x100410', find(re.escape(struct.pack('<I', 0x100410)), ('D3D',)))
show('pcrtc_intr 0x600100', find(re.escape(struct.pack('<I', 0x600100)), ('D3D',)))
show('pgraph_intr 0x400100', find(re.escape(struct.pack('<I', 0x400100)), ('D3D',)))
show('pgraph_nsrc 0x400108', find(re.escape(struct.pack('<I', 0x400108)), ('D3D',)))
show('pmc_intr 0x100', find(rb'\xF7[\x80-\x87]\x00\x01\x00\x00\x00\x00\x00\x01', ('D3D',)))
show('ret 8 in D3D', find(rb'\xC2\x08\x00', ('D3D',)))
