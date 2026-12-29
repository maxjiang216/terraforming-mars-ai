# extract.py EXE NET PLAYERS SEED GAMES OUT: records games 40 at a time, keeps only what is needed. One batch in memory at once.
import time,json,sys,pickle,subprocess,os
exe,net,players,seed,games,out=sys.argv[1:7]; players,seed,games=int(players),int(seed),int(games)
def temp():
    t=[]
    for z in os.listdir('/sys/class/thermal'):
        try:
            if open(f'/sys/class/thermal/{z}/type').read().strip()=='x86_pkg_temp': t.append(int(open(f'/sys/class/thermal/{z}/temp').read())//1000)
        except OSError: pass
    return max(t,default=0)
hot=0; heats=[]
with open(out,'ab') as f:
    for k in range(0,games,20):
        n=min(20,games-k); tmp=out+'.json'
        subprocess.run([exe,'replay','--a',net,'--b',net]+(['--players',str(players)] if 'table' in exe else [])+['--games',str(n),'--corporate','1','--limit','1000','--threads','8','--seed',str(seed+k),'--out',tmp],check=True)
        now=temp(); hot=max(hot,now); heats.append(now)
        if now>=96: print('too hot, stopped after',k+n,'games',now); os.remove(tmp); break
        t0=time.time()
        while temp()>80 and time.time()-t0<15: time.sleep(1)
        with open(tmp) as j: data=json.load(j)
        os.remove(tmp)
        for g in data['games']:
            pts=g['points']; top=max(pts)
            st=[]
            for s in g['steps']:
                T=s['state']; st.append((s['kind'],s['p'],s.get('path'),s['views'],T['gen'],T['temp'],T['oxygen'],len(T['ocean']),T['turn'],T['milestone'],T['award'],[(p['stock'],p['prod'],p['tr'],p['points'],p['passed'],len(p['hand']),len(p['played']),[x[1] for x in p['goals']],[x[0] for x in p['goals']],len(p['green']),len(p['city']),p['corp']) for p in T['p']]))
            pickle.dump(dict(points=pts,win=[(p==top)/pts.count(top) for p in pts],margin=[p-max(x for i,x in enumerate(pts) if i!=q) for q,p in enumerate(pts)],gens=g['generations'],steps=st),f)
        del data
print(out,games,'temperatures',heats)
