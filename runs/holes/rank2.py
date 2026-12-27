import sys,json,statistics as st; sys.path.insert(0,'train'); import alpha
M=json.load(open('runs/holes/retest.json')); P=M['P']; J=[l.split() for l in open('runs/holes/retest.jobs')]; R={}
for k in range(4):
    for l in open(f'runs/holes/part.0{k}.done'):
        v=l.split(); i=396*k+int(v[4]); R[i]=(int(v[1]),min(int(v[1]),16)-1+min(int(v[2]),16)/16,int(v[3]))
assert len(R)==len(J)
T=lambda p,s,c:R[p*36+s*12+c]
short=['Cred','Eco','Hel','IC','Inv','Min','Pho','Tha','Thor','UNMI','Sat','Ter']
print('unforced gens by setting:'); 
for c in range(12): print(' ',short[c],[T(0,s,c)[:2] for s in range(3)])
pool=alpha.read_games('data/alpha/pool.txt'); ids={n:i for i,n in enumerate(alpha.names())}; early=[(g[0],dict(reversed(alpha.early_plays(g,20)))) for g in pool]
rows=[]
for p in range(1,len(P)):
    d=[];per={}
    for c in range(12):
        x=[T(p,s,c)[1]-T(0,s,c)[1] for s in range(3) if T(p,s,c)[0]<99]
        if x: per[c]=(st.mean(x),len(x)); d+=x
    # best-of-3 generation against unforced best-of-3
    bg={c:min(T(p,s,c)[0] for s in range(3))-min(T(0,s,c)[0] for s in range(3)) for c in range(12)}
    use=st.mean(all(e.get(ids[x],99)<=g for x,g in P[p]) for c,e in early)
    lab=' + '.join(f'{x} g{g}' for x,g in P[p]); rows.append((st.mean(d) if d else 9,lab,len(d),sum(x<-.05 for x in d),sum(x>.05 for x in d),per,bg,use,p>=len(P)-M['nctl']))
for r in sorted(rows,key=lambda r:r[0]):
    good=' '.join(f'{short[c]}{m:+.2f}' for c,(m,n) in sorted(r[5].items(),key=lambda x:x[1]) if m<-.15 and n>=2)
    print('%s%+.2f fin %2d/36 better %2d worse %2d use %3d%% | %s | %s | best gen: %s'%('CTRL ' if r[8] else '',r[0],r[2],r[3],r[4],100*r[7],r[1],good,' '.join(f'{short[c]}{x:+d}' for c,x in r[6].items() if x<0)))
