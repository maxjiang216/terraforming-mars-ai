#!/usr/bin/env python3
"""Self-play and training in turn for the real solo game. Restarting resumes.

solo.py --dir data/solo_x [--rounds 10] [--games 4000] [--warm data/alpha_net.bin]
To go on from another run's net, copy its last wN.bin to w0.bin and its model.pt into the new folder.
Round r plays with net r-1 (round 0: the hand-made score), then trains net r on the last rounds' games.
"""
import argparse
import struct
import subprocess
import sys
import time
from pathlib import Path

TEST_SEED = 900_000_000  # deals kept for tests: self-play never uses them
SEED_BLOCK = 10_000_000


def selfplay_seed(r):
    # Reserve one whole block for evaluation, including seed TEST_SEED.
    # Rounds 0..89 retain their original first seed.
    return 1 + (r + int(r >= TEST_SEED // SEED_BLOCK)) * SEED_BLOCK


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dir', required=True)
    ap.add_argument('--rounds', type=int, default=10)
    ap.add_argument('--games', type=int, default=4000)
    ap.add_argument('--width', type=int, default=0)
    ap.add_argument('--full', type=int, default=0, help='full search up to so many positions (needs --width 30 or so beyond)')
    ap.add_argument('--gpu', action='store_true', help='use GPU inference (defaults to build/solo_gpu)')
    ap.add_argument('--window', type=int, default=4, help='rounds of games to train on')
    ap.add_argument('--steps', type=int, default=600)
    ap.add_argument('--hidden', type=int, default=256)
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--tests', type=int, default=2000)
    ap.add_argument('--binary')
    ap.add_argument('--minutes', type=float, default=1e9, help='start no round that would end later than this')
    ap.add_argument('--warm')
    ap.add_argument('--buy', type=int, default=0, help='sets of cards whose follow-up is searched before buying')
    ap.add_argument('--score', action='store_true', help='play for points if won, 0 if lost, instead of the win first')
    ap.add_argument('--point', type=float, default=1, help='with --score: worth of a point in the search')
    ap.add_argument('--base', type=float, default=1, help='with --score: worth of a win before its points (84 with --point 0.1 keeps the scale)')
    ap.add_argument('--grow', type=int, default=0, help='with --buy: also search no card, each card alone and up to so many sets of good ones (three times as many for the first ten cards)')
    ap.add_argument('--gift', type=float, default=0, help='share of self-play games that must take one random card and keep it')
    ap.add_argument('--no-sale', action='store_true', help='no selling of cards in self-play')
    ap.add_argument('--spots', type=int, default=0, help='other spaces to try for each tile, up to 3')
    ap.add_argument('--spread', type=float, default=0, help='share of self-play games that try the best spaces of each kind of bonus for each tile')
    ap.add_argument('--explore', type=float, default=0, help='in those games: chance that a tile goes to a random legal space')
    ap.add_argument('--lock', type=int, default=0, help='width of the search for a certain win, which is then never given up (src/solo/lock.hpp)')
    ap.add_argument('--rescue', type=int, default=0, help='self-play: lost games in which a search of this width finds a lock are played again from there, and both endings learned')
    args = ap.parse_args()
    if args.binary is None:
        args.binary = 'build/solo_gpu' if args.gpu else 'build/solo'
    if not (0 < args.games < SEED_BLOCK and 0 < args.tests <= SEED_BLOCK):
        ap.error('games must be 1..9999999 and tests 1..10000000 to keep deals separate')
    if min(args.threads, args.window, args.steps) < 1:
        ap.error('threads, window and steps must be positive')
    folder = Path(args.dir)
    folder.mkdir(parents=True, exist_ok=True)

    def run(*command):
        text = subprocess.run([str(c) for c in command], check=True, stdout=subprocess.PIPE, text=True).stdout.rstrip()
        print(text, flush=True)

    search = ['--full', args.full, '--width', args.width, '--gpu', int(args.gpu), '--buy', args.buy, '--vp', args.point if args.score else 0, '--base', args.base]
    if args.grow:
        search += ['--grow', args.grow, '--grow-first', 3 * args.grow]
    if args.spots:
        search += ['--spots', args.spots]
    if args.lock:
        search += ['--lock', args.lock]
    features = 1118  # kFeatures in src/solo/solo.cpp; a folder begun with older inputs keeps them
    if (folder / 'w0.bin').exists():
        features = struct.unpack('<4i', (folder / 'w0.bin').open('rb').read(16))[1]
    worth = 70 if args.score else 1  # of a win, on the scale of the search
    began, longest = time.monotonic(), 0
    for r in range(args.rounds):
        net = folder / f'w{r}.bin'
        if net.exists():
            continue
        start = time.monotonic()
        if start - began + longest > 60 * args.minutes:
            print('out of time')
            break
        print(f'== round {r}', flush=True)
        data = folder / f'games{r}.bin'
        speed = 'reused'
        if not data.exists():
            command = [args.binary, 'selfplay', '--games', args.games, '--seed', selfplay_seed(r), '--threads', args.threads,
                       '--out', data]
            if r:  # the price of a missing step falls as wins take over
                command += ['--weights', folder / f'w{r - 1}.bin', '--missing', worth * (0.003 if args.score else max(0.002, 0.02 * 0.8 ** r)),
                            '--noise', worth * 0.004, '--random', 0.01, *search,
                            *(['--gift', args.gift] if args.gift else []), *(['--no-sale', 1] if args.no_sale else []), *(['--rescue', args.rescue] if args.rescue else []),
                            *(['--spread', args.spread] if args.spread else []), *(['--explore', args.explore] if args.explore else [])]
            else:
                command += ['--noise', 4, '--random', 0.03]
            run(*command)
            speed = f'{args.games / (time.monotonic() - start):.1f} games/s'
        played = time.monotonic()
        files = [folder / f'games{k}.bin' for k in range(max(0, r - args.window + 1), r + 1)]
        files = [f for f in files if f.exists()]
        command = [sys.executable, 'train/solo_net.py', '--data', *files, '--out', net, '--model', folder / 'model.pt',
                   '--steps', args.steps, '--hidden', args.hidden, '--seed', r, '--features', features, '--won-points']
        run(*command, *(['--warm', args.warm] if args.warm else []))
        trained = time.monotonic()
        run(args.binary, 'eval', '--games', args.tests, '--seed', TEST_SEED, '--weights', net, '--missing', worth * 0.003, '--threads', args.threads, *search)
        finished = time.monotonic()
        print(f'  play {played - start:.0f} s, train {trained - played:.0f} s, test {finished - trained:.0f} s ({speed})', flush=True)
        longest = max(longest, finished - start)
        old = folder / f'games{r - args.window}.bin'
        if old.exists():
            old.unlink()


if __name__ == '__main__':
    main()
