import importlib.util,collections,mmap,sys,struct
spec=importlib.util.spec_from_file_location('g',__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'gs_draw_stats.py')); g=importlib.util.module_from_spec(spec); spec.loader.exec_module(g)
f=sys.argv[1]; want=set(int(x) for x in sys.argv[2].split(','))
fh=open(f,'rb'); buf=mmap.mmap(fh.fileno(),0,access=mmap.ACCESS_READ); h=g.pgd.parse_header(buf); off=h['packet_offset']+(4194388 if h['state_size']==425 else 0)
st=g.State(); S=g.Stats(); S.vertex=lambda s:None; R={}; seen=collections.Counter(); tex=collections.Counter()
orig=g.write_reg
def wr(st_,stats,reg,lo,hi=None,packed=False):
    R[reg]=lo
    if reg==0x53 and (lo&3)==0:
        bb=R.get(0x50,0); dbp=(bb>>32)&0x3fff
        if dbp in want:
            tr=R.get(0x52,0); tp=R.get(0x51,0)
            seen[(dbp,(bb>>48)&0x3f,(bb>>56)&0x3f,tr&0xfff,(tr>>32)&0xfff,(tp>>32)&0x7ff,(tp>>48)&0x7ff)]+=1
    if reg in (6,7) and (lo&0x3fff) in want:
        tex[(lo&0x3fff,(lo>>14)&0x3f,(lo>>20)&0x3f,(lo>>26)&15,(lo>>30)&15)]+=1
    return orig(st_,stats,reg,lo,hi,packed)
g.write_reg=wr
while off<len(buf):
    k=g.pgd.parse_packet(buf,off)
    if k is None: break
    if k['name']=='Transfer': g.walk_transfer(buf,k['data_offset'],k['size'],st,S)
    off+=k['total_size']
print('uploads (dbp,dbw,dpsm,rrw,rrh,dsax,dsay):',seen.most_common(12))
print('TEX0 (tbp,tbw,psm,tw,th):',tex.most_common(12))
