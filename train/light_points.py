#!/usr/bin/env python3
"""Does the win rate rise when points count 10 times less against winning? (user's idea, 2026-12-27)

From the last net of data/solo_night, rounds in turn for data/solo_light (a win 83.8 + 0.1 per point) and data/solo_usual (1 + 1 per
point; the same worth at 92 points), so that stopping at any time leaves a fair comparison. Then the last nets of both on the same
fresh deals. Running it again goes on where it stopped.
"""
import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from night import branch_off, last

BASE = Path('data/solo_night')
START = 30
WEIGHTS = {'light': (0.1, 83.8), 'usual': (1, 1)}
PLAY = '--missing 0.21 --full 1 --width 20 --buy 2 --grow 2 --grow-first 6 --spots 1 --gpu 1 --threads 96'.split()


def judge(net, weights, games):
    point, base = WEIGHTS[weights]
    out = subprocess.run(['build/solo_light_run', 'eval', '--games', str(games), '--seed', '925000000', '--weights', str(net),
                          '--vp', str(point), '--base', str(base), *PLAY], check=True, stdout=subprocess.PIPE, text=True).stdout
    print(f'{net} played with {weights} points: {out.splitlines()[0]}', flush=True)
    return [float(re.search(p, out)[1]) for p in (r'won ([\d.]+)%', r'score ([\d.]+)', r'VP when won ([\d.]+)')]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rounds', type=int, default=4, help='for each')
    ap.add_argument('--games', type=int, default=80000)
    ap.add_argument('--tests', type=int, default=10000)
    args = ap.parse_args()
    folders = {name: Path(f'data/solo_{name}') for name in WEIGHTS}
    for folder in folders.values():
        branch_off(BASE, folder)
    for r in range(START + 1, START + args.rounds + 1):
        for name, folder in folders.items():
            point, base = WEIGHTS[name]
            print(f'==== {name}', flush=True)
            env = {**os.environ, 'DIR': str(folder), 'GAMES': str(args.games), 'WINDOW': '2',
                   'EXTRA': f'--point {point} --base {base} --rounds {r + 1}'}
            subprocess.run(['train/solo_map.sh', '60'], env=env, check=True)
    results = {}
    for name, weights in (('light', 'light'), ('usual', 'usual'), ('usual', 'light')):
        done = last(folders[name])
        got = [judge(folders[name] / f'w{r}.bin', weights, args.tests) for r in (done, done - 1)]
        results[name, weights] = [sum(x) / len(x) for x in zip(*got)]
    for (name, weights), (won, score, vp) in results.items():
        print(f'==== trained {name}, played {weights}: won {won:.2f}%, score {score:.2f}, VP when won {vp:.1f}', flush=True)


if __name__ == '__main__':
    main()
