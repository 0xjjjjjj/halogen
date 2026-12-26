import importlib.util,collections,mmap,sys
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; v0=int(sys.argv[2]); v1=int(sys.argv[3])
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); cur=[]
def vtx(s):
    prim=s.prim
    if (prim>>4)&1 and (prim>>8)&1 and s.tag in ('PRE:314','PRE:3f14'):
        t0=s.tex0[(prim>>9)&1]; tbw=(t0>>14)&0x3f; th=(t0>>30)&15
        cur.append((t0, tbw>0 and (s.u/16.0>tbw*64)))
S.vertex=vtx; vs=0; lastt=None; run=0; pos=collections.Counter(); posall=collections.Counter()
while off<len(buf) and vs<v1:
    k=g.pgd.parse_packet(buf,off)
    if k['name']=='Transfer' and vs>=v0:
        cur.clear(); g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
        if cur:
            t=cur[0][0]; run = run+1 if t==lastt else 0; lastt=t
            bad=sum(b for _,b in cur)>2
            posall[min(run,5)]+=1; pos[min(run,5)]+=bad
    elif k['name']=='VSync': vs+=1
    off+=k['total_size']
for i in range(6): print('packet #%d after TEX0 change: %d packets, %d bad (%.1f%%)'%(i,posall[i],pos[i],100*pos[i]/max(1,posall[i])))
