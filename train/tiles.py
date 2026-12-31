#!/usr/bin/env python3
"""Rounds in which the net can learn every space (user's wish, 2026-12-27). In 30% of the self-play games (--spread) each tile
may go to the best spaces of each kind of bonus (--spots 4), and with chance --explore it is played on a random legal space.

Goes on from the last net of data/solo_improved in data/solo_tiles. Then the last two nets and the starting net on the same
fresh deals with --spots 1, 3 and 4 (before this training 4 lost about 5 points: the net had never seen such spaces).
Running it again goes on where it stopped.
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

BASE, FOLDER, BINARY = Path('data/solo_improved'), Path('data/solo_tiles'), Path('build/solo_tiles_run')
PLAY = '--missing 0.21 --vp 1 --full 1 --width 20 --buy 2 --grow 2 --grow-first 6 --lock 10 --gpu 1 --threads 96'.split()


def judge(net, spots, games):
    out = subprocess.run([BINARY, 'eval', '--games', str(games), '--seed', '961000000', '--weights', net, '--spots', str(spots), *PLAY],
                         check=True, stdout=subprocess.PIPE, text=True).stdout
    return re.search(r'won .*?VP when won [\d.]+', out)[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rounds', type=int, default=3)
    ap.add_argument('--games', type=int, default=80000)
    ap.add_argument('--tests', type=int, default=10000)
    ap.add_argument('--spread', type=float, default=0.3)
    ap.add_argument('--explore', type=float, default=0.05)
    args = ap.parse_args()
    first = FOLDER / 'start'
    if not first.exists():
        branch_off(BASE, FOLDER)
        first.write_text(str(last(BASE)))
    if not BINARY.exists():
        shutil.copy('build/solo_gpu', BINARY)
    start = int(first.read_text())
    env = {**os.environ, 'DIR': str(FOLDER), 'GAMES': str(args.games), 'WINDOW': '2',
           'EXTRA': f'--lock 10 --spread {args.spread} --explore {args.explore} --rounds {start + args.rounds + 1}'}
    subprocess.run(['train/solo_map.sh', '600'], env=env, check=True)
    done = last(FOLDER)
    for r in sorted({start, done - 1, done}):
        for spots in (1, 3, 4):
            print(f'==== w{r}, spots {spots}: {judge(FOLDER / f"w{r}.bin", spots, args.tests)}', flush=True)


if __name__ == '__main__':
    main()
