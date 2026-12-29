#!/usr/bin/env python3
"""Plays recorded games (tools/duel_games.py) through `duel advise` as each player and compares every position and choice.

test_duel_advisor.py NET [PART OF [GAMES]]   GAMES: output of `duel replay`, instead of the page's games; the part-th of `of` shares, to run several at once
With LATER=1 what the others buy is entered as on the page: their hand sizes at our next turn; so are cards drawn with our last action.
PEEK=0 leaves out Chooser::draws_first, for games recorded before it.
Games of more than two players (`table replay --players N`) go through build/table.
"""
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    net, part, of = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 0, int(sys.argv[3]) if len(sys.argv) > 3 else 1
    text = Path(sys.argv[4] if len(sys.argv) > 4 else ROOT / 'viewer/duel_games.js').read_text()
    games = json.loads(text[text.index('{'):text.rindex('}') + 1])['games']
    n = len(games[0]['points'])
    engine = subprocess.Popen([ROOT / ('build/duel' if n == 2 else 'build/table'), 'advise', '--weights', net, '--peek', os.environ.get('PEEK', '1')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def ask(line):
        engine.stdin.write(line + '\n')
        engine.stdin.flush()
        return json.loads(engine.stdout.readline())

    info = ask('cards')
    card, corp = {n: i for i, n in enumerate(info['cards'])}, {n: i for i, n in enumerate(info['corps'])}
    ids = lambda names: ' '.join(str(card[n]) for n in names)
    asked = same = 0
    entered = 0  # draws entered later
    seen, off, worst = 0, 0, 0  # views of the net compared; more than 0.1 points away; the largest difference
    for number, game in enumerate(games):
        for me in range(n):
            if (n * number + me) % of != part:
                continue
            events, steps, i, later, waiting, late = [], game['steps'], 0, os.environ.get('LATER'), False, []

            turn_of = lambda q: (q - me) % n

            def view(state):  # as the adviser must have it: we are player 0, the other hand is a number
                p = [dict(state['p'][(me + k) % n]) for k in range(n)]
                for k, q in enumerate(p):
                    q['used'] = sorted(q['used'])
                    if k:
                        q['hand'] = len(q['hand'])
                turn = lambda q: (q - me) % n
                swap = lambda v: [0 if not x else turn(x - 1) + 1 for x in v]
                return dict(state, p=p, milestone=swap(state['milestone']), award=swap(state['award']), turn=turn(state['turn']), starter=turn(state['starter']))

            def compare(state, answer):
                nonlocal me
                want, got = view(state), dict(answer['state'])
                got['p'] = [dict(q, hand=len(q['hand'])) if k else dict(q) for k, q in enumerate(got['p'])]
                for q in got['p']:
                    q['used'] = sorted(q['used'])
                diff = [(k, want[k], got[k]) for k in want if want[k] != got[k] and k != 'p'] + [(q, k, want['p'][q][k], got['p'][q][k]) for q in range(n) for k in want['p'][q] if want['p'][q][k] != got['p'][q][k]]
                assert not diff, (number, me, i, events[-3:], diff)

            renamed = lambda step: re.sub(r'(on player )(\d)$', lambda m: m[1] + str(turn_of(int(m[2]) - 1) + 1), step)

            def judged(views, answer):  # equal only if the same cards are unseen, so a missed shuffle shows
                nonlocal seen, off, worst
                if 'view' in answer:
                    far = 100 * abs(views[me][0] - answer['view'][0]) + abs(views[me][1] - answer['view'][1])
                    seen, off, worst = seen + 1, off + (far > .1), max(worst, far)

            def advice():  # the recording says who placed which ocean
                answer = ask(';'.join(events))
                if answer.get('phase') == 'oceans':
                    events.append('placed')
                    return ask(';'.join(events))
                return answer

            def choice(want, answer):
                nonlocal asked, same
                asked += 1
                same += want == answer
                if want != answer and os.environ.get('SHOW'):
                    print(want, '->', answer)
                return answer

            while i < len(steps):
                s = steps[i]
                if late and (s['kind'] == 'buy' or s['kind'] == 'turn' and s['p'] == me):
                    assert ask(';'.join(events))['phase'] == 'drew', (number, me, i, events[-3:])
                    events.append('drew ' + ids(late))
                    late, entered = [], entered + 1
                if s['kind'] in ('start', 'buy'):
                    mine, foes = steps[i + me], [steps[i + (me + k) % n] for k in range(1, n)]
                    if s['kind'] == 'start':
                        first = steps[0]['state']['starter']
                        name = mine['options'][0]['corp']
                        other = next(o['corp'] for o in mine['options'] + [{'corp': 'Ecoline'}, {'corp': 'Helion'}] if o['corp'] != name)
                        table = f' 0 {n}' if n > 2 else ''
                        events += [f"game {game['corporate']} {(first - me) % n}{table}", f"mine {corp[name]} {corp[other]} {ids(mine['offered'])}"]
                        best = next((o for o in ask(';'.join(events))['options'] if o['corp'] == name), None)  # the recording may not name the other corporation
                        if best:  # else the made-up corporation fills the whole list
                            choice((name, mine['took']), (best['corp'], best['take']))
                        events += [f"begin {corp[name]} {ids(mine['took'])}"] + [f"foe {corp[foe['options'][0]['corp']]} {99 if later else len(foe['took'])}" for foe in foes]
                    else:
                        advice()
                        events.append('offer ' + ids(mine['offered']))
                        choice(mine['took'], ask(';'.join(events))['options'][0]['take'])
                        events += ['take ' + ids(mine['took'])] + (['foelater'] if later else [f"foebuy {len(foe['took'])}" for foe in foes])
                    i += n
                    s, waiting = steps[i - 1], bool(later)
                elif s['kind'] == 'turn':
                    if s['p'] == me and waiting:
                        waiting = False
                        events.append('hands ' + ' '.join(str(len(steps[i - 1]['state']['p'][(me + k) % n]['hand'])) for k in range(1, n)))
                    if s['p'] == me:
                        choice(sorted(map(renamed, s['path'])), sorted(advice()['options'][0]['path']))  # the adviser may turn the two actions round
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
                            events.append('move ' + ' '.join(str(turn_of(x) if k == 5 and x != 255 else x) for k, x in enumerate(m)))
                    i += 1
                elif s['kind'] == 'draw':
                    i += 1
                    if s['p'] == me and later and not s['searched'] and not s['turned'] and not ask(';'.join(events))['left']:
                        events.append('later')
                        late = s['drew']
                    elif s['p'] == me:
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
                    if waiting or late:
                        continue
                    compare(s['state'], answer)
                    judged(s['views'], answer)
    print(f'ok: {same} of {asked} choices the same; {off} of {seen} views differ, at most {worst:.2f}' + (f'; {entered} draws entered later' if entered else ''))


main()
