import sys; sys.path.insert(0,'train'); import alpha, statistics as st
n=alpha.names(); J=[l.split() for l in open('runs/holes/screen.jobs')]; R={}
for l in open('runs/holes/screen.txt'):
    v=l.split(); R[int(v[4])]=min(int(v[1]),16)-1+min(int(v[2]),16)/16
base={c:[R[i] for i in range(96) if J[i][0]==str(c)] for c in range(12)}
b={c:st.mean(x) for c,x in base.items()}; sd={c:st.stdev(x) for c,x in base.items()}
print('base',{c:(round(b[c],2),round(sd[c],2),min(base[c])) for c in b})
pool=alpha.read_games('data/alpha/pool.txt'); N={c:sum(g[0]==c for g in pool) for c in range(12)}
use={}
for g in pool:
    for card,gen in dict(reversed(alpha.early_plays(g,20))).items():
        for q in(1,2,3):
            if gen<=q: use[card,q,g[0]]=use.get((card,q,g[0]),0)+1/N[g[0]]
rows=[]
for card in range(208):
    for gi,g in enumerate((1,2,3)):
        k=96+(card*3+gi)*12; d={c:R[k+c]-b[c] for c in range(12)}
        ok={c:x for c,x in d.items() if R[k+c]<14.9}
        better=[c for c in ok if R[k+c]<min(base[c])]   # beats the best of 8 baselines
        low=sum(use.get((card,g,c),0) for c in ok)/max(1,len(ok))
        rows.append((card,g,ok,better,low,sum(min(x,1) if c in ok else 1 for c,x in d.items())/12))
print('null rate: chance a baseline beats the other 7 =',1/8)
def show(rs):
    for card,g,ok,bt,low,m in rs:
        print('%-28s g%d fin %2d  mean(fin) %+.2f  beats all 8 base: %2d  use %3d%%  '%(n[card],g,len(ok),st.mean(ok.values()) if ok else 9,len(bt),100*low),' '.join('%d:%+.2f'%(c,ok[c]) for c in bt))
print('== by corps beaten'); show(sorted(rows,key=lambda r:(-len(r[3]),r[5]))[:45])
print('== rarely used (<25%), by corps beaten'); show(sorted([r for r in rows if r[4]<.25],key=lambda r:(-len(r[3]),r[5]))[:30])
print('== biggest single gains'); 
x=sorted(((ok[c],n[card],g,c,use.get((card,g,c),0)) for card,g,ok,bt,low,m in rows for c in bt))[:35]
for d,a,g,c,u in x: print('%+.2f %-28s g%d corp %d use %d%%'%(d,a,g,c,100*u))
