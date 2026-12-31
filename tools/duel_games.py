#!/usr/bin/env python3
"""Plays games with all scores for viewer/duel.html: duel_games.py NET_A [NET_B] [--games 8] [--seed S] [--corporate 0|1]"""
import argparse
import json
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b', nargs='?')
    ap.add_argument('--games', type=int, default=8)
    ap.add_argument('--seed', type=int, default=930_000_001)
    ap.add_argument('--corporate', type=int, default=-1, help='-1: both in turn')
    args = ap.parse_args()
    raw = ROOT / 'viewer/duel_games.json'
    subprocess.run([ROOT / 'build/duel', 'replay', '--a', args.a, '--b', args.b or args.a, '--games', str(args.games), '--seed', str(args.seed),
                    '--corporate', str(args.corporate), '--out', raw], check=True)
    data = json.loads(raw.read_text())
    raw.unlink()
    write = lambda name, value: json.dumps(value, ensure_ascii=False, separators=(',', ':')).replace('<', '\\u003c').join((f'const {name} = ', ';\n'))
    (ROOT / 'viewer/duel_games.js').write_text(write('DATA', data))
    texts, corps = {}, {}
    for line in (ROOT / 'cards/cards.md').read_text().splitlines():
        cells = [c.strip() for c in re.split(r'(?<!\\)\|', line)]
        if len(cells) > 8 and cells[4] in ('EVENT', 'AUTOMATED', 'ACTIVE') and cells[3].isdigit():
            texts[cells[2]] = dict(cost=int(cells[3]), type=cells[4].lower(), tags=cells[5].lower(), text=cells[8])
        elif len(cells) > 6 and cells[3].isdigit():
            corps[cells[2]] = cells[5]
    (ROOT / 'viewer/duel_cards.js').write_text(write('CARDS', texts) + write('CORPS', corps))
    for g in data['games']:
        print('corporate' if g['corporate'] else 'base     ', ' : '.join(map(str, g['points'])), f"in {g['generations']} generations, {len(g['steps'])} steps")


main()
