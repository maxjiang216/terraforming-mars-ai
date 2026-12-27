#!/usr/bin/env python3
"""Full-width GPU search, one job at a time. ONLY when the user is away, nothing beside it (memory).

Start:    run-exp full train/full.sh        A restart skips finished jobs.
Trial:    .venv/bin/python train/full.py --width 100 --only 3,11 --out DIR --need 2
Results:  .venv/bin/python train/full.py --summary

The first start copies the program and the net to the output folder, so later builds and training
do not change a run. A job is finished (NAME.json) only after its game passed the independent audit,
or the search ended without a win. The first job is the pilot: see its peak memory in the log.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(__file__))
from alpha import CORPS, aims, names, read_games


def make_jobs(width):
    """(name, loose, job row), the most useful first: all corporations unforced, then their own aim, then openings."""
    ids = {n: i for i, n in enumerate(names())}
    aim = aims(read_games('data/alpha/pool.txt'))
    cards = lambda pairs: ','.join(f'{ids[c]}:{n}' for c, n in pairs)
    row = lambda c, target, plan='-', like='-': f'{c} {width} {target} 3 100 0 1 {plan} {like}'
    order = [3] + [c for c in range(CORPS) if c != 3]
    jobs = [(f'c{c}_open', 0, row(c, 6)) for c in order]
    jobs += [(f'c{c}_aim', 0, row(c, aim[c])) for c in order]
    trio = ['Earth Catapult', 'Quantum Extractor', 'Anti-Gravity Technology']  # in gen 1; few can afford it
    jobs += [(f'c{c}_trio', 1, row(c, aim[c], cards((t, 1) for t in trio), cards((t, 20) for t in trio))) for c in (3, 4)]
    # Best opening of the card test (runs/holes): each by the end of its generation.
    steps = [('Earth Catapult', 1), ('Quantum Extractor', 2), ('Anti-Gravity Technology', 3)]
    jobs += [(f'c{c}_steps', 1, row(c, aim[c], cards(steps), cards((t, 20) for t, _ in steps))) for c in order]
    return jobs


def available():
    info = dict(line.split(':') for line in open('/proc/meminfo'))
    return int(info['MemAvailable'].split()[0]) / 1e6


def run(name, loose, row, out, need):
    """Returns the result, or None if the job did not end well (it is tried again at a restart)."""
    waiting = False
    while available() < need:
        if not waiting:
            print(f'{name}: waiting for {need} GB of free memory, {available():.1f} now', flush=True)
        waiting = True
        time.sleep(20)
    base = f'{out}/{name}'
    with open(base + '.jobs', 'w') as f:
        f.write(row + '\n')
    start = time.time()
    with open(base + '.log', 'w') as log:  # out of memory should end this program, not another
        p = subprocess.Popen(['choom', '-n', '1000', '--', 'nice', '-n', '10', f'{out}/search', 'search', '--jobs', base + '.jobs',
                              '--weights', f'{out}/net.bin', '--gpu', '1', '--threads', '1', '--exact-hash', '1', '--late-prior', '0',
                              '--per-game', '0', '--loose', str(loose), '--games-out', base + '.part'], stdout=log, stderr=log)
        _, status, usage = os.wait4(p.pid, 0)
        p.returncode = os.waitstatus_to_exitcode(status)
    seconds, peak = time.time() - start, usage.ru_maxrss / 1e6
    lines = open(base + '.part').read().splitlines() if os.path.exists(base + '.part') else []
    if p.returncode or len(lines) != 1:
        print(f'{name}: FAILED, code {p.returncode}, {seconds:.0f} s, peak {peak:.2f} GB, see {base}.log', flush=True)
        return None
    v = [int(x) for x in lines[0].split()]
    result = dict(name=name, row=row, loose=loose, corp=v[0], gen=v[1], vp=v[3], money=0, seconds=round(seconds), peak_gb=round(peak, 2))
    if v[1] < 99:
        folder = base + '_line'
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(folder)
        subprocess.run([f'{out}/search', 'lines', '--games-in', base + '.part', '--out', folder], check=False)
        files = os.listdir(folder)
        trace = subprocess.run([f'{out}/trace', f'{folder}/{files[0]}'], capture_output=True, text=True).stdout if files else ''
        audit = subprocess.run([sys.executable, 'tools/check_line.py'], input=trace, capture_output=True, text=True).stdout
        if 'RESULT: OK' not in audit:
            print(f'{name}: FAILED THE AUDIT\n{audit[-500:]}', flush=True)
            return None
        shutil.copy(f'{folder}/{files[0]}', base + '.txt')
        shutil.rmtree(folder)
        result['money'] = json.loads(trace.splitlines()[-1])['stock'][0]  # after the last production
    with open(base + '.json.tmp', 'w') as f:
        json.dump(result, f)
    os.replace(base + '.json.tmp', base + '.json')
    os.remove(base + '.part')
    return result


def show(r):
    end = f'gen {r["gen"]:2d}  VP {r["vp"]:3d}  M€ {r["money"]:3d}' if r['gen'] < 99 else 'no win'
    return f'{r["name"]:12s} {end}  {r["seconds"]} s, peak {r["peak_gb"]} GB'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--width', type=int, default=30000)
    ap.add_argument('--only', help='corporations, e.g. 3,11')
    ap.add_argument('--out')
    ap.add_argument('--binary', default='build/alpha_gpu')
    ap.add_argument('--net', default='data/alpha_net30.bin', help='round 30, converted by free_setup_cards.py')
    ap.add_argument('--need', type=float, default=6, help='GB of free memory before a job starts')
    ap.add_argument('--summary', action='store_true')
    a = ap.parse_args()
    out = a.out or f'runs/full_w{a.width}'
    if not a.summary:
        os.makedirs(out, exist_ok=True)
        for source, name in ((a.binary, 'search'), (a.net, 'net.bin'), ('build/trace', 'trace')):
            if not os.path.exists(f'{out}/{name}'):
                shutil.copy2(source, f'{out}/{name}.tmp')
                os.replace(f'{out}/{name}.tmp', f'{out}/{name}')
        if not os.path.exists(f'{out}/jobs.json'):  # fixed too: the aims move with the training
            with open(f'{out}/jobs.json.tmp', 'w') as f:
                json.dump(make_jobs(a.width), f, indent=0)
            os.replace(f'{out}/jobs.json.tmp', f'{out}/jobs.json')
    jobs = json.load(open(f'{out}/jobs.json'))
    if a.only:
        jobs = [j for j in jobs if j[2].split()[0] in a.only.split(',')]
    results, failed = [], 0
    for k, (name, loose, row) in enumerate(jobs):
        if os.path.exists(f'{out}/{name}.json'):
            results.append(json.load(open(f'{out}/{name}.json')))
        elif not a.summary:
            r = run(name, loose, row, out, a.need)
            failed += r is None
            if r:
                results.append(r)
                print(f'{k + 1}/{len(jobs)}  {show(r)}', flush=True)
    print(f'\nBest first, {len(results)} of {len(jobs)} jobs:')
    for r in sorted(results, key=lambda r: (r['corp'], r['gen'], -r['vp'], -r['money'])):
        print('  ' + show(r))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
