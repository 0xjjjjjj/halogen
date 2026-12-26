import importlib.util,collections,mmap,sys
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; v0=int(sys.argv[2]); v1=int(sys.argv[3])
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); cur=[]
def vtx(s):
    prim=s.prim
    if (prim>>4)&1 and (prim>>8)&1 and s.tag in ('PRE:314','PRE:3f14'):
        t0=s.tex0[(prim>>9)&1]; tbw=(t0>>14)&0x3f
        cur.append((t0, s.u/16.0, s.v/16.0, tbw>0 and s.u/16.0>tbw*64))
S.vertex=vtx; vs=0; pk=[]
while off<len(buf) and vs<v1:
    k=g.pgd.parse_packet(buf,off)
    if k['name']=='Transfer' and vs>=v0:
        cur.clear(); g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
        if cur: pk.append((vs,cur[0][0],max(c[1] for c in cur),max(c[2] for c in cur),sum(c[3] for c in cur)>2))
    elif k['name']=='VSync': vs+=1
    off+=k['total_size']
def d(t): return 'tbp%d tw%d th%d tbw%d'%(t&0x3fff,(t>>26)&15,(t>>30)&15,(t>>14)&0x3f)
shown=0
for i,(vs_,t,mu,mv,bad) in enumerate(pk):
    if bad and shown<10:
        j=i
        while j>0 and pk[j][1]==t: j-=1
        prev=pk[j]
        later=[p for p in pk[i+1:i+8] if p[1]==t and not p[4]]
        lu=max([p[2] for p in later],default=0); lv=max([p[3] for p in later],default=0)
        print('vs',vs_,'BAD',d(t),'maxu %.0f maxv %.0f'%(mu,mv),'| later good maxu %.0f maxv %.0f'%(lu,lv),'| prev material',d(prev[1]),'maxu %.0f maxv %.0f'%(prev[2],prev[3]))
        shown+=1
