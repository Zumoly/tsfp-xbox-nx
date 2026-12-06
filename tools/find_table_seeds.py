"""Seeds that are switch jump tables or their case labels (not functions).

usage: python find_table_seeds.py default.xbe config/seed_functions.json out_bad.json
A table is the imm32 of a real `jmp [reg*4+T]`; entries must point within 32 KB of
the jmp. 11-19: 43 such seeds split sub_00157840 and hid sub_00131370."""
import sys,struct,json,re
d=open(sys.argv[1],'rb').read()
base=struct.unpack_from('<I',d,0x104)[0]
nsec=struct.unpack_from('<I',d,0x11C)[0]; sh=struct.unpack_from('<I',d,0x120)[0]-base
secs=[struct.unpack_from('<IIIII',d,sh+i*56) for i in range(nsec)]
_,tva,tvs,tra,trs=[s for s in secs if s[1]==0x12000][0]
t=d[tra:tra+trs]
def u32(va): return struct.unpack_from('<I',t,va-tva)[0]
tables={}
for m in re.finditer(rb'\xff\x24[\x85\x8d\x95\x9d\xad\xb5\xbd]',t):
    T=struct.unpack_from('<I',t,m.end())[0]
    if tva<=T<tva+trs: tables[T]=tva+m.start()
spans=[]
for T,site in sorted(tables.items()):
    n=0
    while n<256:
        v=u32(T+4*n)
        if not (abs(v-site)<0x8000): break
        n+=1
    spans.append((T,T+4*n,site))
seeds=json.load(open(sys.argv[2]))
bad=[]
for s in seeds:
    if 'start' not in s: continue
    a=int(s['start'],16)
    m=re.match(r'auto: pointer at 0x([0-9A-F]+) \(\.text\)',s.get('note',''))
    why=None
    for T,E,site in spans:
        if T<=a<E: why='in table %X (jmp at %X)'%(T,site)
        if m and T<=int(m.group(1),16)<E: why='case label of table %X (jmp at %X)'%(T,site)
    if why: bad.append(s['start']); print(s['start'],why,'|',s.get('note','')[:50])
json.dump(bad,open(sys.argv[3],'w')); print(len(bad))
