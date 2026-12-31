#!/usr/bin/env python3
"""Training with locks (src/solo/lock.hpp, user's idea, 2026-12-27): once a plan wins whatever cards come up, play never gives
that up, so every such position is learned as a win.

From the last net of data/solo_night, rounds in turn for data/solo_lock_usual (1 + 1 per point) and data/solo_lock_light (a win 83.8 + 0.1 per
point; the same worth at 92 points). Then the last two nets of each and the starting net, with locks, on the same fresh deals. Running it
again goes on where it stopped.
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
WEIGHTS = {'usual': (1, 1), 'light': (0.1, 83.8)}
PLAY = '--missing 0.21 --full 1 --width 20 --buy 2 --grow 2 --grow-first 6 --spots 1 --lock 10 --gpu 1 --threads 96'.split()


def judge(net, weights, games):
    point, base = WEIGHTS[weights]
    out = subprocess.run(['build/solo_lock_usual_run', 'eval', '--games', str(games), '--seed', '950000000', '--weights', str(net),
                          '--vp', str(point), '--base', str(base), *PLAY], check=True, stdout=subprocess.PIPE, text=True).stdout
    print(f'{net} played with {weights} points: {out.splitlines()[0]}', flush=True)
    return [float(re.search(p, out)[1]) for p in (r'won ([\d.]+)%', r'score ([\d.]+)', r'VP when won ([\d.]+)')]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rounds', type=int, default=3, help='for each')
    ap.add_argument('--games', type=int, default=80000)
    ap.add_argument('--tests', type=int, default=10000)
    args = ap.parse_args()
    folders = {name: Path(f'data/solo_lock_{name}') for name in WEIGHTS}
    for folder in folders.values():
        branch_off(BASE, folder)
    for r in range(START + 1, START + args.rounds + 1):
        for name, folder in folders.items():
            point, base = WEIGHTS[name]
            print(f'==== {name}', flush=True)
            env = {**os.environ, 'DIR': str(folder), 'GAMES': str(args.games), 'WINDOW': '2',
                   'EXTRA': f'--point {point} --base {base} --lock 10 --rounds {r + 1}'}
            subprocess.run(['train/solo_map.sh', '60'], env=env, check=True)
    results = {}
    for name in WEIGHTS:
        done = last(folders[name])
        for r in (done, done - 1, START):
            results[f'w{r}', name] = judge(folders[name] / f'w{r}.bin', name, args.tests)
    for (name, weights), (won, score, vp) in results.items():
        print(f'==== {name}, {weights} points: won {won:.2f}%, score {score:.2f}, VP when won {vp:.1f}', flush=True)


if __name__ == '__main__':
    main()
