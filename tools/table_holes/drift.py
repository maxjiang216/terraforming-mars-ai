import pickle,sys,collections,numpy as np
def load(p):
    f=open(p,'rb')
    while True:
        try: yield pickle.load(f)
        except EOFError: return
G=list(load(sys.argv[1])); n=len(G[0]['points']); print(len(G),'games',n,'players')
def line(name,v,g):   # mean with error from games
    v=np.array(v); g=np.array(g); m=v.mean(0); u=np.unique(g); s=np.array([(v[g==x]-m).sum(0) for x in u]); e=np.sqrt((s**2).sum(0))/len(v)
    print('%-34s n%6d  win %+6.2f +-%4.2f   margin %+5.2f +-%4.2f'%(name,len(v),100*m[0],100*e[0],m[1],e[1]), '  <<' if abs(m[0])>3.5*e[0] and abs(m[0])>.01 or abs(m[1])>3.5*e[1] and abs(m[1])>.25 else '')
# 1. forecast against result, by part of the game
print('\n1. forecast minus result (0 = fair)')
B=collections.defaultdict(lambda:([],[]))
for i,g in enumerate(G):
    N=len(g['steps'])
    for t,s in enumerate(g['steps']):
        if s[0]=='start': continue
        for q in range(n):
            d=(s[3][q][0]-g['win'][q],s[3][q][1]-g['margin'][q]); left=g['gens']-s[4]
            for k in ('part %d of 5'%(5*t//N+1),'last generation' if left<=0 else 'last but one' if left==1 else None):
                if k: B[k][0].append(d); B[k][1].append(i)
for k in sorted(B): line(k,*B[k])
print('\n2. calibration: said -> happened')
P=np.array([(s[3][q][0],g['win'][q]) for g in G for s in g['steps'] if s[0]!='start' for q in range(n)])
for a,b in ((0,.02),(.02,.05),(.05,.1),(.1,.2),(.2,.35),(.35,.5),(.5,.65),(.65,.8),(.8,.9),(.9,.97),(.97,1.01)):
    m=(P[:,0]>=a)&(P[:,0]<b)
    if m.sum(): print('  %3.0f-%3.0f%%: said %5.1f happened %5.1f  n%d'%(100*a,min(100,100*b),100*P[m,0].mean(),100*P[m,1].mean(),m.sum()))
# 3. jumps: what the forecast does on average when something happens
print('\n3. mean jump of the forecast when something happens (fair = 0)')
J=collections.defaultdict(lambda:([],[]))
def word(p):
    a=p[0]; 
    for w in ('play','use','project','claim','fund','sell','pass'): 
        if a.startswith(w): return w if w!='project' else ' '.join(a.split()[:2])
    return a.split()[0]
for i,g in enumerate(G):
    S=g['steps']
    for a,b in zip(S,S[1:]):
        if a[0]=='start': continue
        gen=b[4]!=a[4]
        for q in range(n):
            d=(b[3][q][0]-a[3][q][0],b[3][q][1]-a[3][q][1]); me=b[1]==q
            if b[0]=='turn': ks=[('own ' if me else 'other ')+word(b[2])]+(['new generation: '+('all')] if gen else [])
            else: ks=[('own ' if me else 'other ')+b[0]]
            if gen: ks=['generation ends']
            for k in ks: J[k][0].append(d); J[k][1].append(i)
for k in sorted(J): 
    if len(J[k][0])>=60: line(k,*J[k])
