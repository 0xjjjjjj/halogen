import importlib.util,collections,mmap,sys
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; v0=int(sys.argv[2]); v1=int(sys.argv[3])
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); cur=[]
def vtx(s):
    prim=s.prim
    if (prim>>4)&1 and (prim>>8)&1 and s.tag in ('PRE:314','PRE:3f14'):
        t0=s.tex0[(prim>>9)&1]; tbw=(t0>>14)&0x3f; th=(t0>>30)&15
        bad = tbw>0 and (s.u/16.0>tbw*64 or s.v/16.0>(1<<th)*1.02)
        cur.append(bad)
S.vertex=vtx; vs=0; dec=collections.Counter(); fromend=collections.Counter(); sizes=collections.Counter(); nb=0; nt=0; badpk=0; pk=0
while off<len(buf) and vs<v1:
    k=g.pgd.parse_packet(buf,off)
    if k['name']=='Transfer' and vs>=v0:
        cur.clear(); g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
        if cur:
            pk+=1; n=len(cur); b=[i for i,x in enumerate(cur) if x]
            if b: badpk+=1; sizes[k['size']]+=1
            for i in b: dec[10*i//n]+=1; fromend[min(n-1-i,40)]+=1
            nb+=len(b); nt+=n
    elif k['name']=='VSync': vs+=1
    off+=k['total_size']
print('transfers',pk,'with bad',badpk,'bad verts',nb,'of',nt)
print('decile of position',sorted(dec.items()))
print('index from end',sorted(fromend.items())[:20])
print('sizes of bad transfers',sizes.most_common(8))
