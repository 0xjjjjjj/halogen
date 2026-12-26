import importlib.util,collections,mmap,sys
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; v0=int(sys.argv[2]); v1=int(sys.argv[3])
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); cur=[]
def vtx(s):
    prim=s.prim
    if (prim>>4)&1 and (prim>>8)&1 and s.tag in ('PRE:314','PRE:3f14'):
        t0=s.tex0[(prim>>9)&1]; tbw=(t0>>14)&0x3f
        cur.append((t0&0x3fff, tbw>0 and s.u/16.0>tbw*64, s.tag))
S.vertex=vtx; vs=0; T=collections.defaultdict(lambda:[0,0]); seq=[]
while off<len(buf) and vs<v1:
    k=g.pgd.parse_packet(buf,off)
    if k['name']=='Transfer' and vs>=v0:
        cur.clear(); g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
        if cur:
            tb=collections.Counter(t for t,b,_ in cur).most_common(1)[0][0]; bad=sum(b for t,b,_ in cur)>2
            T[(tb,cur[0][2])][0]+=1; T[(tb,cur[0][2])][1]+=bad
            if vs==v0+5: seq.append((tb,'B' if bad else '.'))
    elif k['name']=='VSync': vs+=1
    off+=k['total_size']
for k,(n,b) in sorted(T.items(),key=lambda kv:-kv[1][1])[:15]: print(k,'packets',n,'bad',b)
print('frame seq', ' '.join('%d%s'%x for x in seq[:200]))
