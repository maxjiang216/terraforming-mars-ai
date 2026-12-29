import pickle,sys,numpy as np
exec(open(sys.argv[2]).read().split("print('A.")[0])
a=[]
for i,g in enumerate(G):
    done=set()
    for s in g['steps']:
        if s[0]!='turn' or s[4]!=g['gens']: continue
        P=s[11]; q=s[1]
        if s[2][-1]!='pass' or q in done: continue
        done.add(q); live=[k for k in range(n) if k!=q and not P[k][4]]
        if not live: continue
        a.append((s[3][q][0],g['win'][q],s[3][q][1],g['margin'][q],max(P[k][0][0] for k in live),len(live),i,max(P[k][3]-P[q][3] for k in live)))
a=np.array(a); print('passed in the last generation while others still play:',len(a))
print('error of the margin',(a[:,3]-a[:,2]).std().round(2),'bias of win %.1f +-%.1f'%tuple(100*x for x in cl(a[:,0]-a[:,1],a[:,6].astype(int))))
for lo,hi in ((0,15),(15,23),(23,46),(46,999)):
    m=(a[:,4]>=lo)&(a[:,4]<hi); 
    if m.sum()>10: print('  richest still playing has %d-%d M€: n%d said %.0f%% happened %.0f%%; margin said %+.1f was %+.1f'%(lo,hi,m.sum(),100*a[m,0].mean(),100*a[m,1].mean(),a[m,2].mean(),a[m,3].mean()))
m=(a[:,0]>.4)&(a[:,0]<.95); print('  only when it says 40-95%%: n%d said %.0f%% happened %.0f%%'%(m.sum(),100*a[m,0].mean(),100*a[m,1].mean()))
for lo,hi in ((0,23),(23,999)):
    k=m&(a[:,4]>=lo)&(a[:,4]<hi); print('     richest still playing %d-%d M€: n%d said %.0f%% happened %.0f%%'%(lo,hi,k.sum(),100*a[k,0].mean(),100*a[k,1].mean()))
# M€ left unspent and tight endings
e=[(sorted(g['points'])[-1]-sorted(g['points'])[-2]) for g in G]; print('won by 0-2 points: %.0f%% of games, by 3-5: %.0f%%'%(100*np.mean(np.array(e)<=2),100*np.mean([(3<=x<=5) for x in e])))
