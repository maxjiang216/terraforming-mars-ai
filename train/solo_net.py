#!/usr/bin/env python3
"""The value net for the real solo game: win, missing steps, points, M€ left.

solo_net.py --data a.bin b.bin ... --out w.bin --model m.pt [--steps N] [--warm data/alpha_net.bin]
The data files come from `build/solo selfplay`.
"""
import argparse
import os
import struct

import numpy as np
import torch
from torch import nn
from torch.nn import functional as F

CARDS, SCALAR = 208, 128
FEATURES, OUTPUTS = SCALAR + 5 * CARDS, 4  # the old inputs; --features for others (SCALAR + 3 * CARDS + 366 now)
SCALE = (1, 10, 50, 100)  # as kScale in src/solo/solo.cpp


class Table:
    def __init__(self, path, device):
        with open(path, 'rb') as f:
            n, nx = struct.unpack('<qq', f.read(16))
            get = lambda dtype, count: torch.from_numpy(np.fromfile(f, dtype, count)).to(device)
            self.end, self.game = get('<i4', n).long(), get('<i4', n)
            self.index, self.value = get('<i2', nx), get('<f2', nx)
            self.missing, self.points, self.money, self.done = get('<i2', n), get('<i2', n), get('<i2', n), get('u1', n)
        assert len(self.done) == n, f'{path} is cut short'

    def batch(self, rows):
        start = torch.where(rows > 0, self.end[rows - 1], 0)
        size = self.end[rows] - start
        row = torch.repeat_interleave(torch.arange(len(rows), device=rows.device), size)
        at = torch.repeat_interleave(start - (torch.cumsum(size, 0) - size), size) + torch.arange(len(row), device=rows.device)
        x = torch.zeros(len(rows), FEATURES, device=rows.device)
        x[row, self.index[at].long()] = self.value[at].float()
        y = torch.stack([(self.missing[rows] == 0).float(), self.missing[rows] / SCALE[1],
                         self.points[rows] / SCALE[2], self.money[rows] / SCALE[3]], 1)
        return x, y, self.done[rows].bool()


class Net(nn.Module):
    def __init__(self, hidden):
        super().__init__()
        self.body1, self.body2 = nn.Linear(FEATURES, hidden), nn.Linear(hidden, hidden)
        self.head = nn.Linear(hidden, OUTPUTS)

    def forward(self, x):
        return self.head(torch.relu(self.body2(torch.relu(self.body1(x)))))


def load_warm(net, path):
    """Body of an ideal-luck net: what its inputs share with ours. The hand cards, which it never
    saw, start small, so that they do not disturb what is copied."""
    raw = open(path, 'rb').read()
    kind, _, features, hidden, _ = struct.unpack('<5i', raw[:20])
    assert kind == -2 and features == 64 + 3 * CARDS and hidden == net.body1.out_features
    data = np.frombuffer(raw, '<f4', offset=20)
    size = features * hidden
    w1 = torch.from_numpy(data[:size].reshape(features, hidden).copy())
    b1, rest = data[size:size + hidden], data[size + hidden:]
    # (ours, theirs, factor): theirs * factor, because some inputs are scaled differently.
    pairs = [(0, 1), (1, 2), (2, 3), (3, 4)] + [(5 + k, 6 + k) for k in range(13)] + [(18, 19), (19, 20), (20, 21), (21, 29)]
    pairs += [(22, 25), (23, 26), (24, 27), (25, 28)] + [(40 + k, 30 + k) for k in range(10)] + [(50 + k, 40 + k) for k in range(12)]
    with torch.no_grad():
        weight = net.body1.weight * 0.1
        for ours, theirs in pairs:
            weight[:, ours] = w1[theirs]
        weight[:, SCALAR:SCALAR + CARDS] = w1[64:64 + CARDS].T                       # in play
        weight[:, SCALAR + 3 * CARDS:SCALAR + 4 * CARDS] = w1[64 + 2 * CARDS:].T     # used, counters
        net.body1.weight.copy_(weight)
        net.body1.bias.copy_(torch.from_numpy(b1.copy()) + w1[0])                    # their constant input
        net.body2.weight.copy_(torch.from_numpy(rest[:hidden * hidden].reshape(hidden, hidden).T.copy()))
        net.body2.bias.copy_(torch.from_numpy(rest[hidden * hidden:hidden * hidden + hidden].copy()))


def export(net, path):
    with open(path + '.tmp', 'wb') as f:
        f.write(struct.pack('<4i', -4, FEATURES, net.body1.out_features, OUTPUTS))
        for layer in (net.body1, net.body2, net.head):
            f.write(layer.weight.detach().cpu().numpy().T.astype('<f4').tobytes())
            f.write(layer.bias.detach().cpu().numpy().astype('<f4').tobytes())
    os.replace(path + '.tmp', path)


def losses(net, table, rows, won_only=False):
    x, y, done = table.batch(rows)
    out = net(x)
    open_ = (~done).float()  # once Mars is terraformed, win and missing steps are known
    mean = lambda v: (v * open_).sum() / open_.sum().clamp(min=1)
    # Points and M€ count only if the game is won: the search multiplies them by the chance of that.
    count = y[:, 0] if won_only else torch.ones_like(open_)
    points = lambda k: (F.smooth_l1_loss(out[:, k], y[:, k], reduction='none') * count).sum() / count.sum().clamp(min=1)
    return (mean(F.binary_cross_entropy_with_logits(out[:, 0], y[:, 0], reduction='none')),
            mean(F.smooth_l1_loss(out[:, 1], y[:, 1], reduction='none')),
            points(2), points(3))


def main():
    global FEATURES
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', nargs='+', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--model', required=True)
    ap.add_argument('--warm')
    ap.add_argument('--hidden', type=int, default=256)
    ap.add_argument('--steps', type=int, default=1500)
    ap.add_argument('--batch', type=int, default=4096)
    ap.add_argument('--lr', type=float, default=1e-3)
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--won-points', action='store_true', help='learn points and M€ from won games only')
    ap.add_argument('--features', type=int, default=FEATURES)
    args = ap.parse_args()
    FEATURES = args.features
    assert not args.warm or FEATURES == SCALAR + 5 * CARDS, '--warm knows the old inputs only'
    device = 'cuda' if torch.cuda.is_available() else 'cpu'
    torch.manual_seed(args.seed)
    net = Net(args.hidden).to(device)
    if os.path.exists(args.model):
        net.load_state_dict(torch.load(args.model, weights_only=True, map_location=device))
    elif args.warm:
        load_warm(net, args.warm)
    tables = [Table(p, device) for p in args.data]
    train = [torch.nonzero(t.game % 20 != 0)[:, 0] for t in tables]  # whole games are held out
    sizes = torch.tensor([float(len(t)) for t in train])
    opt = torch.optim.AdamW(net.parameters(), lr=args.lr, weight_decay=1e-2)
    schedule = torch.optim.lr_scheduler.OneCycleLR(opt, args.lr, total_steps=args.steps, pct_start=0.1)
    for _ in range(args.steps):
        k = int(torch.multinomial(sizes, 1))
        win, missing, points, money = losses(net, tables[k], train[k][torch.randint(len(train[k]), (args.batch,), device=device)], args.won_points)
        opt.zero_grad()
        (win + 2 * missing + points + 0.3 * money).backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        schedule.step()
    with torch.no_grad():
        text = []
        held = torch.nonzero(tables[-1].game % 20 == 0)[:, 0]
        for name, rows in (('train', train[-1]), ('held out', held)):
            if len(rows):
                parts = losses(net, tables[-1], rows[torch.randint(len(rows), (16384,), device=device)], args.won_points)
                text.append(f'{name}: win {parts[0]:.4f} missing {parts[1]:.4f} VP {parts[2]:.4f} M€ {parts[3]:.4f}')
    print('  net', '; '.join(text), flush=True)
    torch.save(net.state_dict(), args.model + '.tmp')
    os.replace(args.model + '.tmp', args.model)
    export(net, args.out)


if __name__ == '__main__':
    main()
