import sys,json,os,subprocess; sys.path.insert(0,'train'); import alpha
names=alpha.names(); pool=alpha.read_games('data/alpha/pool.txt'); best={c:min((g[1],-g[3]) for g in pool if g[0]==c) for c in range(12)}
cand=[]
for jobs,files in(('screen.jobs',['screen.txt']),('retest.jobs',[f'part.0{k}.done' for k in range(4)])):
    J=[l.split() for l in open('runs/holes/'+jobs)]
    for k,f in enumerate(files):
        for l in open('runs/holes/'+f):
            v=[int(x) for x in l.split()]
            if v[1]<99: cand.append((v[0],v[1],-v[3],v,J[396*k+v[4]][7]))
os.makedirs('runs/holes/best',exist_ok=True)
for c in range(12):
    x=min((y for y in cand if y[0]==c),key=lambda y:y[1:3]); n=sum(y[0]==c and y[1]<best[c][0] for y in cand)
    plan=', '.join(f'{names[int(a.split(":")[0])]} g{a.split(":")[1]}' for a in x[4].split(',')) if x[4]!='-' else 'unforced'
    open('runs/holes/best/in.txt','w').write(' '.join(map(str,x[3]))+'\n')
    for f in os.listdir('runs/holes/best'):
        if f.startswith(f'c{c}_'): os.remove('runs/holes/best/'+f)
    subprocess.run(['build/alpha','lines','--games-in','runs/holes/best/in.txt','--out','runs/holes/best'])
    f=[f for f in os.listdir('runs/holes/best') if f.startswith(f'c{c}_')][0]
    t=subprocess.run(['build/trace','runs/holes/best/'+f],capture_output=True,text=True).stdout
    a=subprocess.run(['python3','tools/check_line.py'],input=t,capture_output=True,text=True).stdout.strip().splitlines()[-1]
    print(c,'pool gen %d VP %d'%(best[c][0],-best[c][1]),'| here gen %d VP %d'%(x[1],-x[2]),'| faster games',n,'|',plan,'|',a)
