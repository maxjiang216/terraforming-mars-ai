#!/usr/bin/env python3
"""Trains the policy/value network and exports weights for the C++ search.

train.py --out weights.bin [--init model.pt] [--steps N] data1.bin data2.bin ...
"""
import argparse
import struct

import numpy as np
import torch
from torch import nn

FEATURES, MOVES, HIDDEN = 64 + 3 * 208, 2 + 9 + 4 * 208, 256


def read(paths):
    """Returns per-sample (feature idx, feature val, move idx, move prob, z)."""
    feature = np.dtype([('i', '<i2'), ('v', '<f4')])
    out = []
    for path in paths:
        data = open(path, 'rb').read()
        at = 0
        while at < len(data):
            n, = struct.unpack_from('<h', data, at)
            x = np.frombuffer(data, feature, n, at + 2)
            at += 2 + 6 * n
            m, = struct.unpack_from('<h', data, at)
            p = np.frombuffer(data, feature, m, at + 2)
            at += 2 + 6 * m
            z, = struct.unpack_from('<f', data, at)
            at += 4
            out.append((x['i'], x['v'], p['i'], p['v'], z))
    return out


class Net(nn.Module):
    def __init__(self):
        super().__init__()
        self.body1 = nn.Linear(FEATURES, HIDDEN)
        self.body2 = nn.Linear(HIDDEN, HIDDEN)
        self.policy = nn.Linear(HIDDEN, MOVES)
        self.value = nn.Linear(HIDDEN, 1)

    def forward(self, x):
        h = torch.relu(self.body2(torch.relu(self.body1(x))))
        return self.policy(h), self.value(h).squeeze(1)


def batch(samples, rows, device):
    x = np.zeros((len(rows), FEATURES), np.float32)
    target = np.zeros((len(rows), MOVES), np.float32)
    legal = np.zeros((len(rows), MOVES), bool)
    z = np.zeros(len(rows), np.float32)
    for r, k in enumerate(rows):
        fi, fv, mi, mp, value = samples[k]
        x[r, fi] = fv
        target[r, mi] = mp
        legal[r, mi] = True
        z[r] = value
    return [torch.from_numpy(a).to(device) for a in (x, target, legal, z)]


def export(net, path):
    with open(path, 'wb') as f:
        f.write(struct.pack('<iii', FEATURES, HIDDEN, MOVES))
        for layer in (net.body1, net.body2, net.policy, net.value):
            # C++ stores weights as [input][output].
            f.write(layer.weight.detach().cpu().numpy().T.astype('<f4').tobytes())
            f.write(layer.bias.detach().cpu().numpy().astype('<f4').tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('data', nargs='+')
    ap.add_argument('--out', required=True)
    ap.add_argument('--init')
    ap.add_argument('--steps', type=int, default=2000)
    args = ap.parse_args()
    device = 'cuda' if torch.cuda.is_available() else 'cpu'
    torch.manual_seed(0)
    rng = np.random.default_rng(0)
    net = Net().to(device)
    if args.init:
        try:
            net.load_state_dict(torch.load(args.init, weights_only=True))
        except FileNotFoundError:
            print('no model at', args.init, '- starting fresh')
    samples = read(args.data)
    opt = torch.optim.AdamW(net.parameters(), lr=1e-3, weight_decay=1e-3)
    totals = np.zeros(2)
    for step in range(1, args.steps + 1):
        x, target, legal, z = batch(samples, rng.integers(len(samples), size=1024), device)
        logits, value = net(x)
        logp = torch.log_softmax(logits.masked_fill(~legal, -1e9), 1)
        policy_loss = -(target * logp).sum(1).mean()
        value_loss = ((torch.sigmoid(value) - z) ** 2).mean()
        opt.zero_grad()
        (policy_loss + 20 * value_loss).backward()
        opt.step()
        totals += [policy_loss.item(), value_loss.item()]
        if step % 500 == 0:
            print(f'step {step} policy {totals[0] / 500:.3f} value {totals[1] / 500:.5f}', flush=True)
            totals[:] = 0
    export(net, args.out)
    if args.init:
        torch.save(net.state_dict(), args.init)
    print('samples', len(samples), '->', args.out)


if __name__ == '__main__':
    main()
