#!/usr/bin/env python3
"""Search, keep the best games, train, repeat (the Gumbeldore recipe, arXiv 2403.15180).

Start:   run-exp alpha .venv/bin/python train/alpha.py        Restarting resumes.
Files in data/alpha: seed.txt (saved games), pool.txt (best games so far), wN.bin (nets),
vN.bin (labelled positions), eval.tsv (all test results).
A games file has one game per line: corp gen left vp group moves...
"""
import argparse
import os
import random
import subprocess
import time
from collections import defaultdict
from pathlib import Path

CORPS, CARDS, PLAY, USE = 12, 208, 11, 11 + 2 * 208
BIN = os.environ.get('ALPHA_BIN', 'build/alpha')
GPU = os.environ.get('ALPHA_GPU') == '1'  # needs build/alpha_gpu as ALPHA_BIN


def names():
    """Card names by position, from the generated card table."""
    import re
    return re.findall(r'c\.name = "([^"]+)"', Path('src/game/cards_data.cpp').read_text())


def read_games(path):
    games = []
    for line in open(path):
        v = [int(x) for x in line.split()]
        if v[1] > 20 or len(v) < 7:
            continue
        cards = frozenset((m - PLAY) % CARDS for m in v[5:] if PLAY <= m < USE)
        games.append((v[0], v[1], v[2], v[3], cards, v[5:]))
    return games


def key(g):
    return g[1] + min(g[2], 16) / 16 - g[3] / 1000  # time, then VP


def best_games(games, keep):
    """The best games of each corporation, no two with nearly the same cards."""
    out = []
    by_corp = defaultdict(list)
    for g in games:
        by_corp[g[0]].append(g)
    for corp in sorted(by_corp):
        kept = []
        for g in sorted(by_corp[corp], key=key):
            if len(kept) == keep:
                break
            if all(len(g[4] ^ k[4]) > 2 for k in kept):
                kept.append(g)
        out += kept
    return out


def write_games(path, games):
    with open(path + '.tmp', 'w') as f:
        for corp, gen, left, vp, cards, moves in games:
            group = hash(tuple(sorted(cards))) % 1000003  # decides which side of the test split it is on
            f.write(' '.join(map(str, [corp, gen, left, vp, group, *moves])) + '\n')
    os.replace(path + '.tmp', path)


def early_plays(game, last):
    """Cards of a game with the generation they were played in, up to generation `last`."""
    gen, research, out = 1, True, []
    for m in game[5]:
        if m == 0:
            gen, research = (gen, False) if research else (gen + 1, True)
        elif PLAY <= m < PLAY + CARDS and gen <= last:
            out.append((m - PLAY, gen))
    return out


def aims(pool):
    """One generation better than the best game so far, for each corporation."""
    return [min((g[1] for g in pool if g[0] == c), default=7) - 1 for c in range(CORPS)]


def make_jobs(rng, pool, ids, n, width, iteration):
    openings = [
        [('Media Group', 1), ('Optimal Aerobraking', 1)],
        [('Media Group', 1), ('Earth Catapult', 2), ('Optimal Aerobraking', 3)],
        [('Research', 1), ('Search For Life', 1), ('Olympus Conference', 1), ('Quantum Extractor', 2),
         ('Mass Converter', 2), ('Lagrange Observatory', 2), ('AI Central', 3), ('Anti-Gravity Technology', 4)],
    ]
    by_corp = defaultdict(list)
    for g in pool:
        by_corp[g[0]].append(g)
    jobs, aim = [], aims(pool)
    for i in range(n):
        corp, plan, like = i % CORPS, [], []
        r = rng.random()
        if r < 0.15:
            plan = [(ids[c], g) for c, g in rng.choice(openings)]
        elif r < 0.45 and by_corp[corp]:  # start like a good game, perhaps another corporation's
            source = by_corp[corp] if rng.random() < 0.7 else pool
            early = early_plays(rng.choice(source), rng.choice([1, 1, 2]))
            plan = early[:rng.randint(1, max(1, len(early)))]
        if rng.random() < 0.5:  # cards that get a bonus once in play: complements, not forced
            like = [(c, rng.choice([10, 20, 40])) for c in rng.sample(range(CARDS), rng.randint(1, 6))]
        mu = 0 if iteration == 1 else rng.choice([0, 10, 30, 100])
        text = lambda pairs: ','.join(f'{a}:{b}' for a, b in pairs) or '-'
        jobs.append((corp, width, max(1, aim[corp] + rng.choice([0, 0, 0, 1, -1])), rng.choice([1, 3, 3, 6, 10]), mu,
                     rng.choice([0, 0.15, 0.3]), iteration * 100000 + i, text(plan), text(like)))
    return jobs


def wait_for_memory(needed):
    """Other programs use this machine too: start a step only when it fits beside them."""
    said = False
    while True:
        info = dict(line.split(':') for line in open('/proc/meminfo'))
        free = int(info['MemAvailable'].split()[0]) / 1e6
        if free > needed:
            return
        if not said:
            print(f'  waiting for memory: {free:.1f} GB free, {needed:.1f} wanted', flush=True)
            said = True
        time.sleep(20)


def run_jobs(jobs, weights, out, threads, *more):
    wide = max(j[1] for j in jobs) > 1000  # a beam of width 4000 takes about 0.3 GB
    if GPU and 'w40' not in weights:  # more games than cores: most wait for the GPU at any time
        threads = 10 if wide else 56
        more += ('--gpu', '1')
    with open(out + '.jobs', 'w') as f:
        for j in jobs:
            f.write(' '.join(map(str, j)) + '\n')
    if wide:
        threads = min(threads, 10)
    wait_for_memory(6.0 if wide else 4.5)
    subprocess.run([BIN, 'search', '--jobs', out + '.jobs', '--weights', weights, '--games-out', out,
                    '--exact-hash', '1', '--late-prior', '0.01' if 'w40' in weights else '0',
                    '--threads', str(threads), *more], check=True)
    return [[int(x) for x in line.split()] for line in open(out)]


def test(weights, name, width, settings, threads, folder, aim=None):
    """Every corporation, nothing forced, aiming for generation 6 or `aim`. Returns the games."""
    jobs = [(c, width, aim[c] if aim else 6, lam, mu, 0, 1, '-', '-') for lam, mu in settings for c in range(CORPS)]
    name += ' own aim' if aim else ''
    start = time.time()
    out = f'{folder}/test.txt'
    rows = sorted(run_jobs(jobs, weights, out, threads), key=lambda v: v[4])
    for k, (lam, mu) in enumerate(settings):
        part = rows[k * CORPS:(k + 1) * CORPS]
        gens = [min(v[1], 16) for v in part]
        exact = sum(min(v[1], 16) - 1 + min(v[2], 16) / 16 for v in part) / CORPS
        line = f'{name} width {width} lambda {lam} mu {mu}: mean gen {sum(gens) / CORPS:.2f}  time {exact:.2f}  ' \
               f'gens {" ".join(map(str, gens))}'
        print('  test', line, flush=True)
        with open(f'{folder}/eval.tsv', 'a') as f:
            print(name, width, lam, mu, f'{sum(gens) / CORPS:.3f}', f'{exact:.3f}', *gens, sep='\t', file=f)
    print(f'  test took {time.time() - start:.0f} s', flush=True)
    return read_games(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--folder', default='data/alpha')
    ap.add_argument('--iterations', type=int, default=30)
    ap.add_argument('--games', type=int, default=960)
    ap.add_argument('--width', type=int, default=300)
    ap.add_argument('--labels', type=int, default=60, help='labelled positions per game')
    ap.add_argument('--keep', type=int, default=150, help='games kept per corporation')
    ap.add_argument('--steps', type=int, default=2000)
    ap.add_argument('--threads', type=int, default=14)
    ap.add_argument('--test-width', type=int, default=1000)
    ap.add_argument('--wide', type=int, default=4000, help='width of the test every fifth iteration')
    a = ap.parse_args()
    d = a.folder
    card = names()
    assert len(card) == CARDS, len(card)
    ids = {n: i for i, n in enumerate(card)}
    pool_path = f'{d}/pool.txt'
    pool = read_games(pool_path if os.path.exists(pool_path) else f'{d}/seed.txt')
    pool = best_games(pool, a.keep)
    if not os.path.exists(f'{d}/eval.tsv'):
        test('data/w40.bin', 'w40', a.test_width, [(3, 0)], a.threads, d)
    for i in range(1, a.iterations + 1):
        weights = f'{d}/w{i}.bin'
        if os.path.exists(weights):
            continue
        start = time.time()
        rng = random.Random(i)
        old = 'data/w40.bin' if i == 1 else f'{d}/w{i - 1}.bin'
        jobs = make_jobs(rng, pool, ids, a.games, a.width, i)
        out = f'{d}/games{i}.txt'
        rows = run_jobs(jobs, old, out, a.threads, '--out', f'{d}/v{i}.bin', '--per-game', str(a.labels),
                        '--lambda', '3', '--mu', '0' if i == 1 else '30')
        by_mu = defaultdict(list)
        for v in rows:
            by_mu[jobs[v[4]][4]].append(min(v[1], 16))
        found = read_games(out)
        pool = best_games(pool + found, a.keep)
        write_games(pool_path, pool)
        first = {}
        for g in sorted(pool, key=key):
            first.setdefault(g[0], g)
        print(f'== iteration {i}: search {time.time() - start:.0f} s, finished {len(found)} of {len(jobs)}, mean gen by mu '
              + ', '.join(f'{m}: {sum(x) / len(x):.2f}' for m, x in sorted(by_mu.items())), flush=True)
        print('  pool: mean time %.2f, best gen/vp ' % (sum(map(key, pool)) / len(pool))
              + ' '.join(f'{first[c][1]}/{first[c][3]}' for c in sorted(first)), flush=True)
        subprocess.run([BIN, 'export', '--games-in', pool_path, '--out', f'{d}/policy.bin'], check=True)
        values = [f'{d}/v{k}.bin' for k in range(max(1, i - 7), i + 1)]
        subprocess.run(['.venv/bin/python', 'train/alpha_net.py', '--policy', f'{d}/policy.bin', '--values', *values,
                        '--out', weights + '.new', '--model', f'{d}/model.pt', '--start', 'data/w40.bin',
                        '--steps', str(a.steps), '--seed', str(i)], check=True)
        settings = [(3, 0), (3, 30), (3, 100)]
        games = test(weights + '.new', f'w{i}', a.test_width, settings, a.threads, d)
        games += test(weights + '.new', f'w{i}', a.test_width, settings[2:], a.threads, d, aims(pool))
        if i % 5 == 0:
            games += test(weights + '.new', f'w{i}', a.wide, settings[1:], a.threads, d)
            games += test(weights + '.new', f'w{i}', a.wide, settings[2:], a.threads, d, aims(pool))
        pool = best_games(pool + games, a.keep)
        write_games(pool_path, pool)
        os.replace(weights + '.new', weights)
        if os.path.exists(f'{d}/v{i - 8}.bin'):
            os.remove(f'{d}/v{i - 8}.bin')
        print(f'  iteration took {time.time() - start:.0f} s', flush=True)


if __name__ == '__main__':
    main()
