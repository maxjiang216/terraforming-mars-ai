#!/usr/bin/env python3
"""A few more rounds with everything new (user, 2026-12-27): locks, the rules of that afternoon, and in 30% of the
self-play games 3 other spaces tried for each tile (--spread), so that the net learns what they are worth.

Goes on from the last net of data/solo_lock_usual in data/solo_improved. Then the last two nets and the starting net on the
same fresh deals, with 1 and with 3 other spaces. Running it again goes on where it stopped.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from night import branch_off, last

BASE, FOLDER, BINARY = Path('data/solo_lock_usual'), Path('data/solo_improved'), Path('build/solo_improved_run')
PLAY = '--missing 0.21 --vp 1 --full 1 --width 20 --buy 2 --grow 2 --grow-first 6 --lock 10 --gpu 1 --threads 96'.split()


def judge(net, spots, games):
    out = subprocess.run([BINARY, 'eval', '--games', str(games), '--seed', '960000000', '--weights', net, '--spots', str(spots), *PLAY],
                         check=True, stdout=subprocess.PIPE, text=True).stdout
    return re.search(r'won .*?VP when won [\d.]+', out)[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rounds', type=int, default=3)
    ap.add_argument('--games', type=int, default=80000)
    ap.add_argument('--tests', type=int, default=10000)
    ap.add_argument('--spread', type=float, default=0.3)
    args = ap.parse_args()
    first = FOLDER / 'start'
    if not first.exists():
        branch_off(BASE, FOLDER)
        first.write_text(str(last(BASE)))
    if not BINARY.exists():
        shutil.copy('build/solo_gpu', BINARY)
    start = int(first.read_text())
    env = {**os.environ, 'DIR': str(FOLDER), 'GAMES': str(args.games), 'WINDOW': '2',
           'EXTRA': f'--lock 10 --spread {args.spread} --rounds {start + args.rounds + 1}'}
    subprocess.run(['train/solo_map.sh', '600'], env=env, check=True)
    done = last(FOLDER)
    for r in sorted({start, done - 1, done}):
        for spots in (1, 3):
            print(f'==== w{r}, {spots} other spaces: {judge(FOLDER / f"w{r}.bin", spots, args.tests)}', flush=True)


if __name__ == '__main__':
    main()
