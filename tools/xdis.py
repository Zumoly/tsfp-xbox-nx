"""python tools/xdis.py <default.xbe> <functions.json> <va> [<va> ...]: disassemble whole functions."""
import json, struct, sys
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
xbe = open(sys.argv[1], 'rb').read()
fn = {int(f['start'], 16): int(f['end'], 16) for f in json.load(open(sys.argv[2]))}
base = struct.unpack_from('<I', xbe, 0x104)[0]
nsec, secha = struct.unpack_from('<II', xbe, 0x11C)
secs = []
for i in range(nsec):
    fl, va, vsz, raw, rsz, na = struct.unpack_from('<6I', xbe, secha - base + i * 56)
    secs.append((va, raw, rsz))
def read(va, n):
    for sva, raw, rsz in secs:
        if sva <= va < sva + rsz:
            return xbe[raw + va - sva: raw + min(va - sva + n, rsz)]
md = Cs(CS_ARCH_X86, CS_MODE_32)
for a in sys.argv[3:]:
    va = int(a, 16); end = fn.get(va, va + 0x80)
    print('--- %08X..%08X' % (va, end))
    for ins in md.disasm(read(va, end - va), va):
        print('  %08X  %-8s %s' % (ins.address, ins.mnemonic, ins.op_str))
