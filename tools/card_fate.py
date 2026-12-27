#!/usr/bin/env python3
"""What becomes of bought cards in games of `build/solo show`: tools/card_fate.py GAMES [show options]

Played, sold in the generation of purchase (with or without new cards in between), sold later, or kept unused.
"""
import collections
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

SEED = 900010000


def fates(seed):
    out = subprocess.run(['build/solo', 'show', '--seed', str(seed), *sys.argv[2:]], capture_output=True, text=True, check=True).stdout
    generation, offers, held, count = 0, 0, {}, collections.Counter()
    for line in out.splitlines():
        line = line.strip()
        if m := re.match(r'Gen (\d+)', line):
            generation = int(m[1])
        elif line.startswith('buys'):
            offers += 1
            for name in re.findall(r'\[(.*?)\]', line):
                held[name] = (generation, offers)
        elif line.startswith('keeps'):
            offers += 1
        elif m := re.match(r'sell\[(.*)\]', line):
            if bought := held.pop(m[1], None):
                age = generation - bought[0]
                if age == 0:
                    count['sold at once' if bought[1] == offers else 'sold same generation, after new cards'] += 1
                else:
                    count['sold next generation' if age == 1 else 'sold later'] += 1
        elif m := re.match(r'\[(.*?)(?:: .*)?\]', line):
            if held.pop(m[1], None):
                count['played'] += 1
    count['never used'] += len(held)
    return count


def main():
    games = int(sys.argv[1])
    with ThreadPoolExecutor(16) as pool:
        total = sum(pool.map(fates, range(SEED, SEED + games)), collections.Counter())
    bought = sum(total.values())
    print(f'{games} games, {bought / games:.1f} cards bought per game')
    for name, n in total.most_common():
        print(f'  {name}: {100 * n / bought:.1f}% ({n / games:.2f} per game)')


main()
