#!/usr/bin/env python3
"""Trains the net of the alpha run: policy, finishing time (48 classes) and VP.

alpha_net.py --policy policy.bin --values v1.bin v2.bin ... --out w.bin --model model.pt
             [--start data/w40.bin] [--steps N]
The data files are the tables that `build/alpha export` and `build/alpha search` write.
"""
import argparse
import os
import struct

import numpy as np
import torch
from torch import nn
from torch.nn import functional as F

FEATURES, MOVES, HIDDEN, TIMES = 64 + 3 * 208, 2 + 9 + 4 * 208, 256, 48


class Table:
    """Samples as columns on the GPU; see `Table` in src/selfplay/az.cpp."""

    def __init__(self, path, device):
        with open(path, 'rb') as f:
            n, nx, nm = struct.unpack('<qqq', f.read(24))
            get = lambda dtype, count: torch.from_numpy(np.fromfile(f, dtype, count)).to(device)
            self.x_end, self.m_end = get('<i8', n), get('<i8', n)
            self.x_value, self.group = get('<f4', nx), get('<i4', n)
            self.x_index, self.move = get('<i2', nx), get('<i2', nm)
            self.chosen, self.time, self.vp = get('<i2', n), get('<i2', n), get('<i2', n)
        assert len(self.vp) == n, f'{path} is cut short'

    def split(self):
        """Rows for training and for testing; whole games go to one side."""
        test = self.group % 10 == 0
        return torch.nonzero(~test)[:, 0], torch.nonzero(test)[:, 0]


def ragged(end, rows):
    """Flat positions of the rows' entries and the batch row each belongs to."""
    start = torch.where(rows > 0, end[rows - 1], 0)
    size = end[rows] - start
    row = torch.repeat_interleave(torch.arange(len(rows), device=rows.device), size)
    first = torch.repeat_interleave(start - (torch.cumsum(size, 0) - size), size)
    return first + torch.arange(len(row), device=rows.device), row, start


def inputs(table, rows, device):
    at, row, _ = ragged(table.x_end, rows)
    x = torch.zeros(len(rows), FEATURES, device=device)
    x[row, table.x_index[at].long()] = table.x_value[at]
    return x


class Net(nn.Module):
    def __init__(self):
        super().__init__()
        self.body1 = nn.Linear(FEATURES, HIDDEN)
        self.body2 = nn.Linear(HIDDEN, HIDDEN)
        self.policy = nn.Linear(HIDDEN, MOVES)
        self.time = nn.Linear(HIDDEN, TIMES)
        self.vp = nn.Linear(HIDDEN, 1)

    def forward(self, x):
        return torch.relu(self.body2(torch.relu(self.body1(x))))

    def layers(self):
        return self.body1, self.body2, self.policy, self.time, self.vp


def load_old(net, path):
    """Body and policy of an older net (w40.bin); its value head has no counterpart."""
    data = np.fromfile(path, '<f4')[3:]
    at = 0
    for layer in (net.body1, net.body2, net.policy):
        rows, columns = layer.weight.shape
        with torch.no_grad():
            layer.weight.copy_(torch.from_numpy(data[at:at + rows * columns].reshape(columns, rows).T.copy()))
            at += rows * columns
            layer.bias.copy_(torch.from_numpy(data[at:at + rows].copy()))
            at += rows


def export(net, path):
    with open(path + '.tmp', 'wb') as f:
        f.write(struct.pack('<iiiii', -2, TIMES, FEATURES, HIDDEN, MOVES))
        for layer in net.layers():
            f.write(layer.weight.detach().cpu().numpy().T.astype('<f4').tobytes())
            f.write(layer.bias.detach().cpu().numpy().astype('<f4').tobytes())
    os.replace(path + '.tmp', path)


def policy_loss(net, table, rows, device, smooth):
    logits = net.policy(net(inputs(table, rows, device)))
    at, row, start = ragged(table.m_end, rows)
    legal = torch.zeros_like(logits, dtype=torch.bool)
    legal[row, table.move[at].long()] = True
    move = table.move[start + table.chosen[rows]].long()
    logp = torch.log_softmax(logits.masked_fill(~legal, -1e9), 1)
    loss = -logp.gather(1, move[:, None])[:, 0]
    if smooth:  # a little probability for every legal move: no card is ruled out
        loss = (1 - smooth) * loss - smooth * (logp * legal).sum(1) / legal.sum(1)
    return loss.mean(), (logp.argmax(1) == move).float().mean()


def value_loss(net, table, rows, device, soft=True):
    h = net(inputs(table, rows, device))
    time = table.time[rows].long()
    logits = net.time(h)
    target = F.one_hot(time, TIMES).float()
    if soft:  # neighbouring classes are nearly right
        target = 0.6 * target + 0.2 * F.one_hot((time - 1).clamp(0), TIMES) + 0.2 * F.one_hot((time + 1).clamp(max=TIMES - 1), TIMES)
    loss = -(target * torch.log_softmax(logits, 1)).sum(1).mean()
    vp = table.vp[rows].float()
    known = vp >= 0
    vp_loss = (((net.vp(h)[:, 0] - vp / 100) ** 2) * known).sum() / known.sum().clamp(min=1)
    mean = (torch.softmax(logits, 1) * torch.arange(TIMES, device=device)).sum(1)
    return loss, vp_loss, mean, time


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--policy', required=True)
    ap.add_argument('--values', nargs='*', default=[])
    ap.add_argument('--out', required=True)
    ap.add_argument('--model', required=True)
    ap.add_argument('--start')
    ap.add_argument('--steps', type=int, default=1500)
    ap.add_argument('--seed', type=int, default=0)
    args = ap.parse_args()
    device = 'cuda' if torch.cuda.is_available() else 'cpu'
    torch.manual_seed(args.seed)
    net = Net().to(device)
    if os.path.exists(args.model):
        net.load_state_dict(torch.load(args.model, weights_only=True, map_location=device))
    elif args.start:
        load_old(net, args.start)
    policy = Table(args.policy, device)
    values = [Table(p, device) for p in args.values]
    train, test = policy.split()
    splits = [v.split() for v in values]
    sizes = torch.tensor([float(len(a)) for a, _ in splits])
    opt = torch.optim.AdamW(net.parameters(), lr=1e-3, weight_decay=1e-2)
    schedule = torch.optim.lr_scheduler.OneCycleLR(opt, 1e-3, total_steps=args.steps, pct_start=0.1)
    for _ in range(args.steps):
        loss, _ = policy_loss(net, policy, train[torch.randint(len(train), (1024,), device=device)], device, 0.02)
        if values:
            k = int(torch.multinomial(sizes, 1))
            rows = splits[k][0]
            time, vp, _, _ = value_loss(net, values[k], rows[torch.randint(len(rows), (1024,), device=device)], device)
            loss = loss + 0.5 * time + 5 * vp
        opt.zero_grad()
        loss.backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        schedule.step()
    net.eval()
    with torch.no_grad():
        text = []
        for name, rows in (('train', train), ('held out', test)):
            if len(rows):
                loss, hit = policy_loss(net, policy, rows[torch.randint(len(rows), (8192,), device=device)], device, 0)
                text.append(f'policy {name} {loss:.3f} (first choice {hit:.0%})')
        if values:
            rows = splits[-1][1]  # held-out games of the newest iteration
            _, vp, mean, time = value_loss(net, values[-1], rows, device, soft=False)
            r = torch.corrcoef(torch.stack([mean, time.float()]))[0, 1]
            text.append(f'time held out: error {(mean - time).abs().mean() / 4:.2f} gen, correlation {r:.2f}; '
                        f'VP error {100 * vp.sqrt():.1f}')
    print('  net:', '; '.join(text), flush=True)
    torch.save(net.state_dict(), args.model + '.tmp')
    os.replace(args.model + '.tmp', args.model)
    export(net, args.out)


if __name__ == '__main__':
    main()
