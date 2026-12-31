#!/usr/bin/env python3
"""One-time change to a net trained while Indentured Workers and Dust Seals were banned.

Their "used" inputs were 1 in every position it saw, and are 0 now. Moves those two input
weights into the bias, so that the net's answers stay the same until it learns the cards.

Usage: .venv/bin/python train/free_setup_cards.py FOLDER     model.pt, the newest wN.bin, vN.bin
       .venv/bin/python train/free_setup_cards.py IN.bin OUT.bin                       one net

Run it on a folder only once, before the first round with the new engine and with no
training running: later tables hold real uses of the cards, which it would erase.
"""
import os
import re
import sys
from pathlib import Path

import numpy as np

SCALARS, CARDS = 64, 208


def columns():
    names = re.findall(r'c\.name = "([^"]+)"', (Path(__file__).parent.parent / 'src/game/cards_data.cpp').read_text())
    assert len(names) == CARDS
    return [SCALARS + CARDS + names.index(n) for n in ('Indentured Workers', 'Dust Seals')]


def replace(path, write):
    write(f'{path}.tmp')
    os.replace(f'{path}.tmp', path)


def net(source, target):
    data = np.fromfile(source, '<f4')
    head = data[:5].view('<i4')
    assert head[0] == -2, 'only nets of train/alpha_net.py'
    features, hidden = int(head[2]), int(head[3])
    assert features == SCALARS + 3 * CARDS
    weight = data[5:5 + features * hidden].reshape(features, hidden)  # views into data
    bias = data[5 + features * hidden:][:hidden]
    for c in columns():
        bias += weight[c]
        weight[c] = 0
    replace(target, lambda p: data.tofile(p))


def table(path):
    data = np.fromfile(path, np.uint8)
    n, nx, _ = (int(v) for v in data[:24].view('<i8'))
    at = 24 + 16 * n
    value = data[at:at + 4 * nx].view('<f4')
    at += 4 * nx + 4 * n
    index = data[at:at + 2 * nx].view('<i2')
    hit = np.isin(index, columns())
    assert hit.sum() == 2 * n, f'{path}: the cards are not always used, already converted?'
    value[hit] = 0
    replace(path, lambda p: data.tofile(p))


def main():
    if len(sys.argv) == 3:
        return net(*sys.argv[1:])
    import torch
    folder = Path(sys.argv[1])
    done = folder / 'setup_cards_freed'
    assert not done.exists(), 'already converted'
    for path in folder.glob('v*.bin'):
        table(path)
    newest = max(folder.glob('w*.bin'), key=lambda p: int(p.stem[1:]))
    net(newest, newest)
    state = torch.load(folder / 'model.pt', weights_only=True, map_location='cpu')
    for c in columns():
        state['body1.bias'] += state['body1.weight'][:, c]
        state['body1.weight'][:, c] = 0
    replace(folder / 'model.pt', lambda p: torch.save(state, p))
    done.touch()
    print('converted', newest)


main()
