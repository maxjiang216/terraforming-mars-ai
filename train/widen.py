#!/usr/bin/env python3
"""Turns a two-player net into one for 2 to 5 players (build/table): widen.py w27.bin OUT.bin, or model27.pt OUT.pt

Every opponent starts as a copy of the one opponent the net knows. src/duel_play.cpp divides the inputs on their
strength by their number, so two-player games come out the same. Inputs the old net did not have start at zero.
"""
import struct
import sys

import numpy as np

SEATS, SIDE, EXTRA, CARDS, TILES = 5, 54, 86, 208, 4 * 61
IN_PLAY = CARDS + 20 + 64  # cards, resources on them, actions used


def mapping():
    """For each new input the old one it copies, or -1."""
    span = lambda start, n: list(range(start, start + n))
    others = SEATS - 1
    new = span(0, 214) + span(214, SIDE) * others + span(268, 4) + [-1] * EXTRA  # numbers: ours, theirs, our hand
    new += span(272, CARDS) + span(480, IN_PLAY) + span(772, IN_PLAY) * others
    return np.array(new + span(1064, TILES) + span(1308, TILES) * others + span(1552, 61))


def main():
    source, target = sys.argv[1:]
    if source.endswith('.pt'):
        import torch
        net, at = torch.load(source, weights_only=True, map_location='cpu'), torch.from_numpy(mapping())
        assert len(net['body1']) == 1613, 'not a two-player net'
        net['body1'] = torch.where(at[:, None] >= 0, net['body1'][at], 0)
        return torch.save(net, target)
    data = open(source, 'rb').read()
    kind, inputs, hidden, outputs = struct.unpack('<4i', data[:16])
    assert (kind, inputs) == (-5, 1613), 'not a two-player net'
    weights = np.frombuffer(data, '<f4', offset=16)
    first, rest = weights[:inputs * hidden].reshape(inputs, hidden), weights[inputs * hidden:]
    at = mapping()
    wide = np.where(at[:, None] >= 0, first[at], 0).astype('<f4')
    with open(target, 'wb') as f:
        f.write(struct.pack('<4i', kind, len(at), hidden, outputs) + wide.tobytes() + rest.tobytes())
    print(f'{target}: {len(at)} inputs')


if __name__ == '__main__':
    main()
