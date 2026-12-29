#!/usr/bin/env python3
"""Shows a position flagged on the two-player page, with today's advice: duel_flag.py [-1] [--net FILE] [--top 10] [--file web/duel_flags.jsonl]

duel_flag.py --live [--at K]: the game on the page now (web/server.py saves it to data/duel_live), or as it was after K events.

The number counts from 0, -1 is the last flag. Without --net: the net the flag was made with.
"""
import argparse
import json
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RES = ('M€', 'steel', 'titanium', 'plants', 'energy', 'heat')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('number', nargs='?', type=int, default=-1)
    ap.add_argument('--net')
    ap.add_argument('--top', type=int, default=10)
    ap.add_argument('--file', type=Path, default=ROOT / 'web/duel_flags.jsonl')
    ap.add_argument('--live', action='store_true')
    ap.add_argument('--at', type=int)
    args = ap.parse_args()
    if args.live:
        saved = max((ROOT / 'data/duel_live').glob('*.txt'), key=lambda p: p.stat().st_mtime, default=None)
        if saved is None:
            raise SystemExit('no game saved yet: reload the page')
        nets = sorted((ROOT / 'data').glob('duel*/w[0-9]*.bin'), key=lambda p: p.stat().st_mtime)
        events = saved.read_text().strip().split(';')
        flag = {'time': time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(saved.stat().st_mtime)), 'net': str(nets[-1].relative_to(ROOT)),
                'note': f'live game, {len(events)} events', 'game': ';'.join(events[:args.at])}
    else:
        flag = [json.loads(l) for l in args.file.read_text().splitlines()][args.number]
    game = flag['game'].split(';')[0].split()
    many = len(game) > 4 and int(game[4]) > 2  # game CORPORATE STARTER DRAFT PLAYERS
    net = args.net or flag['net']
    if many and 'table' not in net:
        net = str(max((ROOT / 'data').glob('table*/w[0-9]*.bin'), key=lambda p: p.stat().st_mtime).relative_to(ROOT))
    print(f"{flag['time']}  {flag['net']}\nNOTE: {flag['note']}\nGAME: {flag['game']}\n")
    out = subprocess.run([ROOT / ('build/table' if many else 'build/duel'), 'advise', '--weights', net, '--limit', '30000', '--sets', '16'], input=flag['game'] + '\n', capture_output=True, text=True, cwd=ROOT).stdout
    a = json.loads(out)
    if 'error' in a:
        raise SystemExit(a['error'])
    s = a['state']
    print(f"{'Corporate Era' if a['corporate'] else 'base'}, generation {s['gen']}, {a['phase']}, {s['temp']} C, oxygen {s['oxygen']}, oceans {len(s['ocean'])}, net now {a.get('view')}")
    for who, p in zip(['WE'] + (['THEY'] if len(s['p']) == 2 else [f'PLAYER {q}' for q in range(1, len(s['p']))]), s['p']):
        print(f"{who} {p['corp']}: TR {p['tr']}, {p['points']} points, " + ', '.join(f'{n} {x} ({y:+})' for n, x, y in zip(RES, p['stock'], p['prod'])))
        print('  hand: ' + (', '.join(p['hand']) if who == 'WE' else f"{len(p['hand'])} cards") + '\n  in play: ' + ', '.join(p['played']) + (f"  resources {p['on']}" if p['on'] else ''))
        print(f"  greeneries {p['green']}, cities {p['city']}, other {p['special']}")
    print(f"milestones {s['milestone']}, awards {s['award']}, oceans {s['ocean']}\n")
    for o in a.get('options', [])[:args.top]:
        what = ' | '.join(o['path']) if 'path' in o else f"{o.get('corp', '')}: {', '.join(o['take']) or 'nothing'}"
        print(f"{o.get('played', o['score']):7.1f}  win {100 * o['win']:.0f}%  margin {o['margin']:+.1f}  {what}")
    for p in a.get('picks', []):
        print(p)


main()
