import sys
exec(open(sys.argv[2]).read().split("print('A.")[0])
D={0:[],1:[]}; sp={0:[],1:[]}; dl=[]; early={0:[],1:[]}
for i,g in enumerate(G):
    P=g['steps'][-1][11]; c=[p[11] for p in P]; T='Tharsis Republic' in c; t=c.index('Tharsis Republic') if T else -1
    cnt=[0]*n
    for a,s in zip(g['steps'],g['steps'][1:]):
        if s[0]=='turn' and s[1]!=t:
            k=sum(x.startswith('project city') for x in s[2]); cnt[s[1]]+=k
            if T and k and 'project greenery' not in ' '.join(s[2]): dl.append((s[3][t][1]-a[3][t][1],s[3][t][0]-a[3][t][0],s[3][s[1]][0]-a[3][s[1]][0]))
    for q in range(n):
        if q!=t: D[T].append((P[q][10],i)); sp[T].append((cnt[q],i))
for T in (0,1): print('Tharsis in the game' if T else 'without Tharsis    ','games',len({i for _,i in D[T]}),'cities per other player %.2f +-%.2f'%cl(*zip(*D[T])),' of them standard project %.2f +-%.2f'%cl(*zip(*sp[T])))
dl=np.array(dl); print('one standard city of another player: forecast for Tharsis margin %+.2f win %+.1f%%, for the builder win %+.1f%% (n%d)'%(dl[:,0].mean(),100*dl[:,1].mean(),100*dl[:,2].mean(),len(dl)))
rest=[g for g in G if 'Tharsis Republic' not in [p[11] for p in g['steps'][-1][11]]]
