#!/usr/bin/env python3
# Simula, sobre o rastro [ut] da ROM com -DD2_UPTRACE, quantas cargas de janela (64x64 CI4) e de paleta (15 bancos da TMEM)
# o desenho faz com a politica atual e com o limite teorico (janela escolhida olhando a OT adiante; troca de banco de Belady).
# uso: python3 tools/upload_sim.py telemetria.log
import sys,collections
fr=collections.defaultdict(list)
for l in open(sys.argv[1]):
    if l.startswith('[ut]'):
        p=list(map(int,l.split()[1:])); fr[p[0]].append(p[1:])
def cur_place(u0,w,v0,h):
    def ax(u0,w):
        g=u0&~31
        if u0+w>g+64 or g+64>256: g=-1
        o=(u0+(w>>1))-32; o=max(0,min(192,o)); x=o&~15
        if u0<x: x=u0&~15
        if u0+w>x+64: x=((u0+w-64)+15)&~15
        if x+64>256: x=192
        if x<0: x=0
        return g if g>=0 else x
    return ax(u0,w),ax(v0,h)
def fits(win,q):
    px,py,cl,u0,v0,w,h=q
    return win and win[0]==px and win[1]==py and u0>=win[2] and u0+w<=win[2]+64 and v0>=win[3] and v0+h<=win[3]+64
def sim_win(seq,look):
    win=None;n=0
    for i,q in enumerate(seq):
        if fits(win,q): continue
        n+=1; px,py,cl,u0,v0,w,h=q
        if not look: win=(px,py)+cur_place(u0,w,v0,h); continue
        best=None
        lo_u=max(0,u0+w-64); hi_u=min(u0,192); lo_v=max(0,v0+h-64); hi_v=min(v0,192)
        cands=[(a,b) for a in range(lo_u,hi_u+1) for b in range(lo_v,hi_v+1)] or [cur_place(u0,w,v0,h)]
        for a,b in cands[::max(1,len(cands)//400)] + [cur_place(u0,w,v0,h)]:
            W=(px,py,a,b);r=0
            for qq in seq[i+1:i+200]:
                if fits(W,qq): r+=1
                elif qq[0]==px and qq[1]==py: break   # mesma pagina fora: perderia
                else: break
            if best is None or r>best[0]: best=(r,W)
        win=best[1]
    return n
def sim_tlut(seq,belady):
    banks=[None]*15; lru=[0]*15; n=0; t=0
    cl=[q[2] for q in seq]
    for i,c in enumerate(cl):
        t+=1
        if c in banks: lru[banks.index(c)]=t; continue
        n+=1
        if None in banks: j=banks.index(None)
        elif belady:
            def nxt(x):
                try: return cl.index(x,i+1)
                except ValueError: return 10**9
            j=max(range(15),key=lambda k:nxt(banks[k]))
        else: j=min(range(15),key=lambda k:lru[k])
        banks[j]=c; lru[j]=t
    return n
tot=collections.Counter()
for cc,seq in sorted(fr.items()):
    if len(seq)>2000: continue
    r=dict(calls=len(seq),win_atual=sim_win(seq,False),win_lookahead=sim_win(seq,True),tlut_lru=sim_tlut(seq,False),tlut_belady=sim_tlut(seq,True),paletas=len(set(q[2] for q in seq)),paginas=len(set((q[0],q[1]) for q in seq)))
    print(cc,r); tot.update(r)
print('total',dict(tot))
