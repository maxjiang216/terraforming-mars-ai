# Screen: every card forced by the end of gen 1, 2 or 3 (any order, 20 M€ ranking bonus), 12 corporations, width 300.
aim=[3,5,4,3,3,5,5,4,4,4,4,3]
with open('runs/holes/screen.jobs','w') as f:
    for s in range(1,9):
        for c in range(12): f.write(f'{c} 300 {aim[c]} 3 100 {0 if s==1 else 0.15} {s} - -\n')
    for card in range(208):
        for g in(1,2,3):
            for c in range(12): f.write(f'{c} 300 {aim[c]} 3 100 0 1 {card}:{g} {card}:20\n')
