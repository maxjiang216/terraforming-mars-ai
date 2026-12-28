#!/usr/bin/env python3
"""One night of experiments with the real solo net (2026-12-27).

From the last net of data/solo_count: 9 rounds each of (a) the usual self-play, (b) with a random extra card in 30% of games,
(c) without selling cards. All are judged by the usual play on fresh deals. Then the best goes on, with every change that beat (a),
in larger rounds until --until. Restarting goes on where it stopped.
"""
import argparse
import datetime
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

BASE = Path('data/solo_count')
ROUNDS = 9
BRANCHES = {'control': '', 'gift': '--gift 0.3', 'nosale': '--no-sale'}
PLAY = '--missing 0.21 --vp 1 --full 1 --width 20 --buy 2 --grow 2 --grow-first 6 --spots 1 --gpu 1 --threads 96'.split()


def last(folder):
    return max(int(p.stem[1:]) for p in folder.glob('w*.bin'))


def branch_off(source, folder):
    if (folder / 'ready').exists():
        return
    folder.mkdir(parents=True, exist_ok=True)
    for f in [*source.glob('w*.bin'), *source.glob('games*.bin')]:
        if not (folder / f.name).exists():
            os.link(f, folder / f.name)  # files are replaced or removed, never changed
    shutil.copy(source / 'model.pt', folder / 'model.pt')
    (folder / 'ready').touch()


def train(folder, minutes, extra, **sizes):
    binary = Path(f'build/{folder.name}_run')
    if not binary.exists():
        shutil.copy('build/solo_night', binary)
    env = {**os.environ, 'DIR': str(folder), 'EXTRA': extra, **{k: str(v) for k, v in sizes.items()}}
    subprocess.run(['train/solo_map.sh', str(minutes)], env=env, check=True)


def score(net, games=6000):
    out = subprocess.run(['build/solo_night', 'eval', '--games', str(games), '--seed', '905000000', '--weights', str(net), *PLAY],
                         check=True, stdout=subprocess.PIPE, text=True).stdout
    print(net, out.splitlines()[0], flush=True)
    return float(re.search(r'score ([\d.]+)', out)[1])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--until', default='07:50')
    args = ap.parse_args()
    end = datetime.datetime.combine(datetime.date.today(), datetime.time.fromisoformat(args.until))
    first = last(BASE)
    print(f'start: w{first}, {score(BASE / f"w{first}.bin"):.2f}', flush=True)
    results = {}
    for name, extra in BRANCHES.items():
        folder = Path(f'data/solo_{name}')
        print(f'==== {name} {extra}', flush=True)
        branch_off(BASE, folder)
        train(folder, 130, f'{extra} --rounds {first + ROUNDS + 1}')
        done = last(folder)
        nets = range(max(first + 1, done - 2), done + 1)
        results[name] = sum(score(folder / f'w{r}.bin') for r in nets) / len(nets)  # one round alone is noisy
        print(f'==== {name}: mean of the last {len(nets)} nets {results[name]:.2f}', flush=True)
    best = max(results, key=results.get)
    extra = ' '.join(BRANCHES[n] for n in ('gift', 'nosale') if results[n] > results['control'])
    print(f'==== {json.dumps(results)}; going on from {best} with "{extra}"', flush=True)
    folder = Path('data/solo_night')
    branch_off(Path(f'data/solo_{best}'), folder)
    left = int((end - datetime.datetime.now()).total_seconds() / 60)
    if left > 25:
        train(folder, left, extra, GAMES=160000, STEPS=2400, WINDOW=2)
    for r in sorted({last(Path(f'data/solo_{best}')), last(folder)}):
        score(folder / f'w{r}.bin', 10000)


if __name__ == '__main__':
    main()
