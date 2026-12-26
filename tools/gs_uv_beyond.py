import importlib.util,collections,mmap,sys
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; v0=int(sys.argv[2]); v1=int(sys.argv[3])
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); B=collections.defaultdict(lambda:[0,0,0])
def vtx(s):
    prim=s.prim
    if (prim>>4)&1 and (prim>>8)&1:
        t0=s.tex0[(prim>>9)&1]; tw=(t0>>26)&15; tbw=(t0>>14)&0x3f; psm=(t0>>20)&0x3f
        if tbw==0: return
        u=s.u/16.0; W=tbw*64
        k=(s.tag,tw,tbw,psm); B[k][0]+=1; B[k][1]+= u>W; B[k][2]=max(B[k][2],u)
S.vertex=vtx; vs=0
while off<len(buf) and vs<v1:
    k=g.pgd.parse_packet(buf,off)
    if k['name']=='Transfer' and vs>=v0: g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
    elif k['name']=='VSync': vs+=1
    off+=k['total_size']
for k,(n,b,m) in sorted(B.items(),key=lambda kv:-kv[1][0])[:14]:
    print(k,'verts',n,'u>bufwidth',b,'%.1f%%'%(100*b/n),'max u %.0f texels (buf %d, 2^tw %d)'%(m,k[2]*64,1<<k[1]))
