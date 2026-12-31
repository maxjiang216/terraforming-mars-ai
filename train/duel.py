#!/usr/bin/env python3
"""Self-play and training in turn (docs/DUEL.md). Restarting resumes.

duel.py --dir data/duel_x [--rounds 20] [--games 20000] [--minutes 480]
With --table 2 to 5 players in turn, from a net made by train/widen.py (--start w0.bin model.pt), tested for each number.
Round 0 plays with the hand-made score; round r with net r-1, a share of the games against older nets.
The program and the trainer are copied into the folder at the start, so rebuilding does not disturb a run.
"""
import argparse
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

TEST_SEED = 900_000_000  # decks kept for tests: self-play never uses them
SEED_BLOCK = 1_000_000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dir', required=True)
    ap.add_argument('--rounds', type=int, default=20)
    ap.add_argument('--games', type=int, default=20000)
    ap.add_argument('--first', type=int, help='games of round 0 (default: as --games)')
    ap.add_argument('--minutes', type=float, default=1e9, help='start no round that would end later than this')
    ap.add_argument('--window', type=int, default=4, help='rounds of games to train on')
    ap.add_argument('--passes', type=float, default=0.6, help='over the window, a round; more memorises the results of games (docs/DUEL.md)')
    ap.add_argument('--hidden', type=int, default=512)
    ap.add_argument('--keep', type=float, default=0.2, help='share of positions saved')
    ap.add_argument('--decay', type=float, default=0.95, help='lambda from round 3 on; 1: the final result alone')
    ap.add_argument('--aux', type=float, default=0, help='weight of the extra targets of train/duel_net.py; 0: none')
    ap.add_argument('--noise', type=float, default=1.0)
    ap.add_argument('--limit', type=int, default=3000)
    ap.add_argument('--threads', type=int, default=128)
    ap.add_argument('--pairs', type=int, default=500, help='test pairs a mode, each round against the previous net')
    ap.add_argument('--big', type=int, default=2000, help='the same every 5 rounds, against the net 5 rounds back')
    ap.add_argument('--plateau', type=float, default=0, help='if a net wins less than this %% against the one 5 rounds back: first 1.5 times the games '
                    '(same number of positions saved, for GPU memory), next time --limit 3000; 0: never')
    ap.add_argument('--table', action='store_true', help='2 to 5 players: build/table')
    ap.add_argument('--fewest', type=int, default=2, help='with --table: the smallest number of players')
    ap.add_argument('--start', nargs=2, metavar=('NET', 'MODEL'), help='stand for round 0')
    args = ap.parse_args()
    if not (0 < args.games <= SEED_BLOCK and args.rounds < TEST_SEED // SEED_BLOCK):
        ap.error('too many games or rounds to keep decks separate')
    folder = Path(args.dir)
    folder.mkdir(parents=True, exist_ok=True)
    binary = folder / 'duel'
    if not binary.exists():
        shutil.copy2('build/table' if args.table else 'build/duel', binary)
    if args.start and not (folder / 'w0.bin').exists():
        shutil.copy2(args.start[1], folder / 'model.pt')
        shutil.copy2(args.start[0], folder / 'w0.bin')
    if not (folder / 'duel_net.py').exists():
        shutil.copy2('train/duel_net.py', folder / 'duel_net.py')

    def run(*command):
        subprocess.run([str(c) for c in command], check=True)

    net = lambda r: folder / f'w{r}.bin'
    grown = folder / 'grown.txt'  # how often it has levelled off; survives a restart

    def grow():
        steps = int(grown.read_text()) if grown.exists() else 0
        games = min(SEED_BLOCK, int(args.games * 1.5)) if steps else args.games
        return steps, games, args.keep * args.games / games, max(args.limit, 3000) if steps > 1 else args.limit
    began, longest = time.monotonic(), 0
    for r in range(args.rounds):
        if net(r).exists():
            continue
        start = time.monotonic()
        if start - began + longest > 60 * args.minutes:
            print('out of time')
            break
        steps, games, keep, limit = grow()
        print(f'== round {r}' + (f' ({games} games, keep {keep:.3f}, limit {limit})' if steps else ''), flush=True)
        data = folder / f'games{r}.bin'
        if not data.exists():
            command = [binary, 'selfplay', '--games', games if r else args.first or args.games, '--seed', 1 + r * SEED_BLOCK, '--threads', args.threads,
                       '--out', data, '--keep', keep, '--limit', limit, '--any-corp', 0.1, '--players', 0 if args.table else 2]
            if args.table:
                command += ['--fewest', args.fewest]
            if r:
                command += ['--weights', net(r - 1), '--noise', args.noise, '--random', 0.01, '--lambda', args.decay if r >= 3 else 1]
                old = [net(k) for k in sorted({r - 2, r - 4, r - 8}) if k >= 0]
                if old:
                    command += ['--pool', ','.join(map(str, old)), '--pool-share', 0.2]
            else:
                command += ['--noise', 3, '--random', 0.03]
            run(*command)
        played = time.monotonic()
        files = [folder / f'games{k}.bin' for k in range(max(0, r - args.window + 1), r + 1)]
        files = [f for f in files if f.exists()]
        rows = sum(struct.unpack('<q', f.open('rb').read(8))[0] for f in files)
        run(sys.executable, folder / 'duel_net.py', '--data', *files, '--out', net(r), '--model', folder / 'model.pt', '--hidden', args.hidden, '--seed', r, '--aux', args.aux,
            '--steps', max(300, int(args.passes * rows / 4096)))
        trained = time.monotonic()
        test = [binary, 'match', '--a', net(r), '--seed', TEST_SEED, '--threads', args.threads, '--limit', args.limit]
        if args.table:  # the first net is the yardstick; about as many games for every number of players
            for n in range(args.fewest, 6):
                for other in sorted({0, r - 1}):
                    print(f'-- {n} players, w{r} against w{other} in all other seats', flush=True)
                    run(*test, '--players', n, '--b', net(other), '--pairs', args.pairs * 2 // n)
        else:
            run(*test, '--b', net(r - 1) if r else 'none', '--pairs', args.pairs)
        if not args.table and r and r % 5 == 0:
            print(f'-- against w{r - 5}', flush=True)
            text = subprocess.run([str(c) for c in test + ['--b', net(r - 5), '--pairs', args.big]], check=True, stdout=subprocess.PIPE, text=True).stdout
            print(text, flush=True)
            wins = [float(w) for w in re.findall(r'A wins ([\d.]+)%', text)]
            if wins and sum(wins) / len(wins) < args.plateau and steps < 2:
                grown.write_text(str(steps + 1))
                print(f'-- levelling off ({sum(wins) / len(wins):.1f}%), next: {grow()[1:]} (games, keep, limit)', flush=True)
        shutil.copy2(folder / 'model.pt', folder / f'model{r}.pt')
        finished = time.monotonic()
        print(f'  play {played - start:.0f} s, train {trained - played:.0f} s ({rows} positions), test {finished - trained:.0f} s', flush=True)
        longest = max(longest, finished - start)
        old = folder / f'games{r - args.window}.bin'
        if old.exists():
            old.unlink()
            Path(f'{old}.aux').unlink(missing_ok=True)


if __name__ == '__main__':
    main()
