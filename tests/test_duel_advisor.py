#!/usr/bin/env python3
"""Plays recorded games (tools/duel_games.py) through `duel advise` as each player and compares every position and choice.

test_duel_advisor.py NET [PART OF [GAMES]]   GAMES: output of `duel replay`, instead of the page's games; the part-th of `of` shares, to run several at once
"""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    net, part, of = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 0, int(sys.argv[3]) if len(sys.argv) > 3 else 1
    text = Path(sys.argv[4] if len(sys.argv) > 4 else ROOT / 'viewer/duel_games.js').read_text()
    games = json.loads(text[text.index('{'):text.rindex('}') + 1])['games']
    engine = subprocess.Popen([ROOT / 'build/duel', 'advise', '--weights', net], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def ask(line):
        engine.stdin.write(line + '\n')
        engine.stdin.flush()
        return json.loads(engine.stdout.readline())

    info = ask('cards')
    card, corp = {n: i for i, n in enumerate(info['cards'])}, {n: i for i, n in enumerate(info['corps'])}
    ids = lambda names: ' '.join(str(card[n]) for n in names)
    asked = same = 0
    for number, game in enumerate(games):
        for me in (0, 1):
            if (2 * number + me) % of != part:
                continue
            events, steps, i = [], game['steps'], 0

            def view(state):  # as the adviser must have it: we are player 0, the other hand is a number
                p = [dict(state['p'][me]), dict(state['p'][1 - me])]
                p[1]['hand'] = len(p[1]['hand'])
                p[1]['used'], p[0]['used'] = sorted(p[1]['used']), sorted(p[0]['used'])
                swap = lambda v: [0 if not x else 1 if x == me + 1 else 2 for x in v]
                turn = lambda q: q if me == 0 else 1 - q
                return dict(state, p=p, milestone=swap(state['milestone']), award=swap(state['award']), turn=turn(state['turn']), starter=turn(state['starter']))

            def compare(state, answer):
                nonlocal me
                want, got = view(state), dict(answer['state'])
                got['p'] = [dict(got['p'][0]), dict(got['p'][1], hand=len(got['p'][1]['hand']))]
                for q in got['p']:
                    q['used'] = sorted(q['used'])
                diff = [(k, want[k], got[k]) for k in want if want[k] != got[k] and k != 'p'] + [(q, k, want['p'][q][k], got['p'][q][k]) for q in (0, 1) for k in want['p'][q] if want['p'][q][k] != got['p'][q][k]]
                assert not diff, (number, me, i, events[-3:], diff)

            def choice(want, answer):
                nonlocal asked, same
                asked += 1
                same += want == answer
                return answer

            while i < len(steps):
                s = steps[i]
                if s['kind'] in ('start', 'buy'):
                    mine, foe = steps[i + me], steps[i + 1 - me]
                    if s['kind'] == 'start':
                        first = steps[0]['state']['starter']
                        name = mine['options'][0]['corp']
                        other = next(o['corp'] for o in mine['options'] + [{'corp': 'Ecoline'}, {'corp': 'Helion'}] if o['corp'] != name)
                        events += [f"game {game['corporate']} {int(first != me)}", f"mine {corp[name]} {corp[other]} {ids(mine['offered'])}"]
                        best = ask(';'.join(events))['options'][0]
                        choice((name, mine['took']), (best['corp'], best['take']))
                        events += [f"begin {corp[name]} {ids(mine['took'])}", f"foe {corp[foe['options'][0]['corp']]} {len(foe['took'])}"]
                    else:
                        events.append('offer ' + ids(mine['offered']))
                        choice(mine['took'], ask(';'.join(events))['options'][0]['take'])
                        events += ['take ' + ids(mine['took']), f"foebuy {len(foe['took'])}"]
                    i += 2
                    s = mine
                elif s['kind'] == 'turn':
                    if s['p'] == me:
                        choice(sorted(s['path']), sorted(ask(';'.join(events))['options'][0]['path']))  # the adviser may turn the two actions round
                    chosen, sold = s['options'][0]['moves'], 0
                    for m in chosen:
                        if s['p'] != me and m[0] == 6:  # sales of the other player are only counted
                            sold += 1
                            if not m[2]:
                                events.append(f'foesell {sold}')
                                sold = 0
                        elif s['p'] != me and m[0] == 12:
                            events.append(f'foediscard {int(m[1] != 255)}')
                        else:
                            events.append('move ' + ' '.join(map(str, m)))
                    i += 1
                elif s['kind'] == 'draw':
                    i += 1
                    if s['p'] == me:
                        events.append('reveal ' + ids(s['searched'] + s['drew'] + s['turned']))
                    elif s['searched']:
                        events.append('foesearch ' + ids(s['searched']))
                    elif s['turned']:
                        s = steps[i]
                        i += 1
                        events.append(f"foekeep {len(s['took'])}")
                    else:
                        continue  # nothing to enter
                else:
                    if s['p'] == me:
                        choice(s['took'], ask(';'.join(events))['options'][0]['take'])
                    events.append('take ' + ids(s['took']))
                    i += 1
                answer = ask(';'.join(events))
                assert 'error' not in answer, (number, me, i, answer, events[-3:])
                if not (i < len(steps) and steps[i]['kind'] == 'draw' and steps[i]['p'] != me and not steps[i]['turned'] and not steps[i]['searched']):
                    compare(s['state'], answer)
    print(f'ok: {same} of {asked} choices the same')


main()
