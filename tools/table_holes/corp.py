import sys,collections
exec(open(sys.argv[2]).read().split("print('A.")[0])
C=collections.defaultdict(list)
for i,g in enumerate(G):
    s=next(s for s in g['steps'] if s[0]=='turn')
    c=[p[11] for p in g['steps'][-1][11]]; ci=[0]*5
    for q in range(n):
        P=g['steps'][-1][11]; others=sum(P[k][10] for k in range(n) if k!=q)
        C[c[q]].append((g['win'][q],s[3][q][0],g['margin'][q],i,P[q][10],others))
for k,v in sorted(C.items(),key=lambda x:-np.mean([y[0] for y in x[1]])):
    a=np.array(v); m,e=cl(a[:,0],a[:,3].astype(int)); print('%-32s n%3d won %3.0f%% +-%2.0f  expected at the start %3.0f%%  margin %+5.1f  own cities %.1f others %.1f'%(k,len(a),100*m,100*e,100*a[:,1].mean(),a[:,2].mean(),a[:,4].mean(),a[:,5].mean()))
