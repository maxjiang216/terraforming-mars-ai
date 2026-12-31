#!/usr/bin/env python3
"""Does a net see how two things go together? duel_probe.py POSITIONS NET.. (positions: one list of events a line, src/duel_advisor.hpp)

Each probe changes one thing with and without the other thing that matters, and gives the average difference of the
score (100 x chance to win + margin), from the flags of the phone game of 2026-12-28 (docs/DUEL.md). `right` is what it should be.
"""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    lines = [l.split('POS ')[-1].strip() for l in Path(sys.argv[1]).read_text().splitlines() if 'game' in l]
    for net in sys.argv[2:]:
        engine = subprocess.Popen([ROOT / 'build/table', 'advise', '--weights', net, '--limit', '1'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

        def ask(line):
            engine.stdin.write(line + '\n')
            engine.stdin.flush()
            return json.loads(engine.stdout.readline())

        ids = {n: i for i, n in enumerate(ask('cards')['cards'])}
        card = ids.__getitem__
        put = lambda who, name: f'table {who} {card(name)}'
        used = lambda name, x: f'act {card(name)} {x}'
        steel, money = (lambda n: f'set 0 stock1 {n}'), (lambda n: f'set 0 stock0 {n}')
        sinks = [put(0, 'Electro Catapult'), put(0, 'Space Elevator'), 'set 0 stock2 0']
        done = [used('Electro Catapult', 1), used('Space Elevator', 1)]
        found = {}

        def value(base, *more):
            a = ask(';'.join([base, *more, 'turn 1 2']))  # after our turn, as in training
            if 'view' not in a:
                raise LookupError
            return 100 * a['view'][0] + a['view'][1]

        for base in lines:
            def probe(name, f):
                try:
                    found.setdefault(name, []).append(f())
                except LookupError:
                    pass
            diff = lambda common, a, b: value(base, *common, *b) - value(base, *common, *a)
            probe('12 M€ more (the yardstick)', lambda: diff([*sinks, *done], [money(20)], [money(32)]))
            probe('2 steel, Catapult and Elevator used', lambda: diff([*sinks, *done, money(20)], [steel(0)], [steel(2)]))
            probe('2 steel, both unused (right: near 12 M€)', lambda: diff([*sinks, money(20)], [steel(0)], [steel(2)]))
            microbe = [put(0, 'Nitrite Reducing Bacteria')]
            count = lambda n: f"count {card('Nitrite Reducing Bacteria')} {n}"
            probe('first microbe, nobody has Ants', lambda: diff(microbe, [count(0)], [count(1)]))
            probe('first microbe, next player has Ants (right: about 0 or less)', lambda: diff([*microbe, put(1, 'Ants')], [count(0)], [count(1)]))
            eaters = [put(0, 'Regolith Eaters')]
            probe('Regolith Eaters unused against used, oxygen 4', lambda: diff([*eaters, 'set 0 oxygen 4'], [used('Regolith Eaters', 1)], [used('Regolith Eaters', 0)]))
            probe('the same, oxygen full (right: 0)', lambda: diff([*eaters, 'set 0 oxygen 14'], [used('Regolith Eaters', 1)], [used('Regolith Eaters', 0)]))
        print(net)
        for name, v in found.items():
            mean = sum(v) / len(v)
            error = (sum((x - mean) ** 2 for x in v) / len(v) / max(1, len(v) - 1)) ** .5
            print(f'  {mean:+6.2f} +- {error:.2f}  {name} ({len(v)})')
        engine.kill()


main()
