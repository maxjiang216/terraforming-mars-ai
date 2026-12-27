# Retest at width 1000: candidates, combinations and random control cards, 12 corporations, 3 paired settings.
import sys, random, json; sys.path.insert(0,'train'); import alpha
n=alpha.names(); ids={x:i for i,x in enumerate(n)}
aim=[3,5,4,3,3,5,5,4,4,4,4,3]
O,C,A,Q='Research Outpost','Earth Catapult','Anti-Gravity Technology','Quantum Extractor'
L=[[(O,1)],[("Inventors' Guild",1)],[(Q,1)],[(Q,2)],[(A,1)],[(A,2)],[(A,3)],[('Olympus Conference',1)],[('Olympus Conference',2)],[(C,1)],
 [('Sponsors',2)],[('Corporate Stronghold',2)],[('Greenhouses',3)],[('Bribed Committee',2)],[('Advanced Alloys',1)],[('Advanced Alloys',3)],[('Miranda Resort',2)],
 [('Dust Seals',3)],[('Land Claim',1)],[('Mineral Deposit',2)],[('Investment Loan',1)],[('Earth Office',1)],[("CEO's Favorite Project",2)],[('Trans-Neptune Probe',3)],
 [('AI Central',2)],[('Mass Converter',2)],
 [(O,1),(C,1)],[(O,1),(Q,1)],[(O,1),(A,2)],[(C,1),(A,2)],[(C,1),(Q,1)],[(Q,1),(A,2)],[(Q,2),(A,2)],[(C,1),(Q,2),(A,2)],[(C,1),(Q,2),(A,3)],[(O,1),(C,1),(Q,2),(A,2)],[(O,1),(C,1),(Q,1),(A,1)]]
used={x for p in L for x,_ in p}; r=random.Random(7)
ctl=[[(x,r.choice([1,2,3]))] for x in r.sample([x for x in n if x not in used],6)]
P=[[]]+L+ctl; json.dump(dict(P=P,nctl=len(ctl)),open('runs/holes/retest.json','w'))
with open('runs/holes/retest.jobs','w') as f:
    for p in P:
        a=','.join(f'{ids[x]}:{g}' for x,g in p) or '-'; b=','.join(f'{ids[x]}:20' for x,g in p) or '-'
        for s in(1,2,3):
            for c in range(12): f.write(f'{c} 1000 {aim[c]} 3 100 {0 if s==1 else 0.15} {s} {a} {b}\n')
