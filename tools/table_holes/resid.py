import pickle,sys,collections,numpy as np
G=[]
f=open(sys.argv[1],'rb')
while True:
    try: G.append(pickle.load(f))
    except EOFError: break
n=5
def cl(v,g):
    v=np.array(v,float); g=np.array(g); m=v.mean(); s=np.bincount(g,weights=v-m,minlength=len(G)); return m,np.sqrt((s**2).sum())/len(v)
print('A. forecast minus result, by how long ago the player moved')
B=collections.defaultdict(lambda:([],[],[]))
for i,g in enumerate(G):
    last=[None]*n
    for s in g['steps']:
        if s[0]=='turn' and s[2][0]!='pass':
            for q in range(n):
                if last[q] is not None: last[q]+=1
            last[s[1]]=0
            for q in range(n):
                if last[q] is not None and last[q]<=4 and not s[11][q][4]:
                    B[last[q]][0].append(s[3][q][0]-g['win'][q]); B[last[q]][1].append(s[3][q][1]-g['margin'][q]); B[last[q]][2].append(i)
for k in sorted(B): print('  %d turns of others since own move: win %+5.2f +-%.2f  margin %+5.2f +-%.2f n%d'%(k,*[100*x for x in cl(B[k][0],B[k][2])],*cl(B[k][1],B[k][2]),len(B[k][0])))
# samples: every player once a generation, after the first turn made in it
X=[];Y=[];W=[];I=[];L=[];PM=[];names=None
R=['M€','steel','titanium','plants','energy','heat']
for i,g in enumerate(G):
    seen=set()
    for s in g['steps']:
        if s[0]!='turn' or s[4] in seen: continue
        seen.add(s[4]); P=s[11]; aw=s[10]
        for q in range(n):
            me=P[q]; ot=[P[k] for k in range(n) if k!=q]; best=max(range(n),key=lambda k:(k!=q)*1000+P[k][3]) ; bo=P[best]
            x={}
            for r in range(6): x['own '+R[r]]=me[0][r]; x['others most '+R[r]]=max(o[0][r] for o in ot); x['own prod '+R[r]]=me[1][r]; x['others most prod '+R[r]]=max(o[1][r] for o in ot)
            x['points ahead']=me[3]-bo[3]; x['own TR']=me[2]; x['own hand']=me[5]; x['others most hand']=max(o[5] for o in ot); x['own cards played']=me[6]; x['others most cards played']=max(o[6] for o in ot)
            x['own greeneries']=me[9]; x['own cities']=me[10]; x['others most greeneries']=max(o[9] for o in ot); x['others most cities']=max(o[10] for o in ot)
            tight=lead=0
            for a in range(5):
                m=me[7][a]; b=max(o[7][a] for o in ot)
                if aw[a]:
                    lead+=m>b; tight+=abs(m-b)<=1
            x['funded awards led']=lead; x['funded awards within 1']=tight; x['awards funded']=sum(map(bool,aw)); x['milestones left']=3-sum(map(bool,s[9]))
            near=sum(1 for a in range(5) if not s[9][a] and me[8][a]>=[35,3,3,8,16][a]); x['milestones claimable']=near if sum(map(bool,s[9]))<3 else 0
            x['steps left to end']=(19-(s[5]+30)//2)+(14-s[6])+(9-s[7]); x['generation']=s[4]; x['corp Tharsis']=me[11]=='Tharsis Republic'; x['corp PhoboLog']=me[11]=='PhoboLog'; x['corp Ecoline']=me[11]=='Ecoline'; x['corp CrediCor']=me[11]=='CrediCor'
            names=list(x); X.append(list(x.values())); Y.append(g['margin'][q]-s[3][q][1]); W.append(g['win'][q]-s[3][q][0]); I.append(i); L.append(g['gens']-s[4]); PM.append(s[3][q][1])
X=np.array(X,float);Y=np.array(Y);W=np.array(W);I=np.array(I);L=np.array(L);PM=np.array(PM)
print('\nB. size of the error in margin, by generations left (0: last)')
for k in range(0,9):
    m=L==k
    if m.sum()>100: print('  %d left: typical error %4.1f, spread of results %4.1f, explained %2.0f%%, bias %+.1f'%(k,Y[m].std(),(Y+PM)[m].std(),100*(1-Y[m].var()/(Y+PM)[m].var()),-Y[m].mean()))
print('\nC. can simple numbers predict the errors? (fit on 4/5 of the games, tested on the rest)')
Z=(X-X.mean(0))/(X.std(0)+1e-9)
for lab,m in (('all',L>=0),('3 or more generations left',L>=3),('1 or 2 left',(L>=1)&(L<3)),('last generation',L==0)):
    z,y,w,ii=Z[m],Y[m],W[m],I[m]; out=[]
    for t in (y,w):
        pr=np.zeros(len(t))
        for f5 in range(5):
            a=ii%5!=f5; A=np.c_[np.ones(a.sum()),z[a]]; D=np.eye(A.shape[1])*300; D[0,0]=0
            c=np.linalg.solve(A.T@A+D,A.T@t[a]); pr[~a]=np.c_[np.ones((~a).sum()),z[~a]]@c
        out.append(100*(1-((t-pr)**2).sum()/((t-t.mean())**2).sum()))
    print('  %-28s margin %.1f%% of the error, win %.1f%%  (n%d)'%(lab,*out,m.sum()))
    e=[]
    for j,nm in enumerate(names):
        v=z[:,j]*(y-y.mean()); mm,se=cl(v,ii); e.append((abs(mm/se) if se else 0,mm,nm))
    e.sort(reverse=True); print('     strongest: '+'; '.join('%s %+.2f (%.1f)'%(nm,mm,t) for t,mm,nm in e[:9]))
