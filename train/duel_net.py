#!/usr/bin/env python3
"""The net for two or more players: chance to win, margin, generations left.

duel_net.py --data a.bin b.bin ... --out w.bin --model m.pt [--steps N]
The data files come from `build/duel selfplay`. Batches are drawn evenly from base and Corporate Era games.
"""
import argparse
import os
import struct

import numpy as np
import torch
from torch import nn
from torch.nn import functional as F

OUTPUTS = 3
MARGIN, LEFT = 20, 10  # as in src/duel_play.cpp
# Extra targets (end_targets() there; the lead on each award and the cards played are saved but not used, user's choice): used in training only, export() leaves their head out.
SPACES, CARDS, KINDS, FUTURE = 61, 208, 8, 14
END = 12 + 10 + 10 + 10 + 2 * SPACES + CARDS
PARTS = (20, 5, 5, 10, 5, 5) * 2             # scale of: TR, greeneries, cities, cards, milestones, awards
AHEAD = (20, 5, 5, 8, 8, 10, 20) * 2         # of production and TR some generations later
HEADS = {'parts': 12, 'goals': 20, 'ahead': 5, 'map': SPACES * KINDS, 'cities': SPACES, 'future': FUTURE}


class Table:
    def __init__(self, path, device):
        with open(path, 'rb') as f:
            n, nx, self.inputs = struct.unpack('<qqq', f.read(24))
            get = lambda dtype, count: torch.from_numpy(np.fromfile(f, dtype, count)).to(device)
            self.end, self.game = get('<i8', n), get('<i4', n)
            self.win, self.margin, self.left, self.final_win, self.final_margin = (get('<f4', n) for _ in range(5))
            self.mode, self.index, self.value = get('u1', n), get('<i2', nx), get('<f2', nx)
        assert len(self.value) == nx, f'{path} is cut short'
        self.aux = os.path.exists(f'{path}.aux')
        if self.aux:
            with open(f'{path}.aux', 'rb') as f:
                rows, games, size, future, self.hand = struct.unpack('<5q', f.read(40))
                assert rows == n and size == END and future == FUTURE, f'{path}.aux does not fit'
                self.player = get('u1', n).long()
                self.future = get('<f2', n * future).view(n, future)
                self.ends = get('i1', -1).view(games, -1, size)  # game, seat

    def extra(self, rows):
        end = self.ends[self.game[rows].long(), self.player[rows]]
        return self.future[rows].float(), torch.split(end, [12, 10, 10, 5, 5, SPACES, SPACES, CARDS], 1)

    def batch(self, rows):
        start = torch.where(rows > 0, self.end[rows - 1], 0)
        size = self.end[rows] - start
        first = torch.cumsum(size, 0) - size
        at = torch.repeat_interleave(start - first, size) + torch.arange(int(size.sum()), device=rows.device)
        y = torch.stack([self.win[rows], self.margin[rows] / MARGIN, self.left[rows] / LEFT], 1)
        return (self.index[at].int(), self.value[at].float(), first.int()), y


class Net(nn.Module):
    def __init__(self, inputs, hidden, aux=False):
        super().__init__()
        self.body1 = nn.Parameter(torch.empty(inputs, hidden))
        nn.init.normal_(self.body1, std=(2 / 150) ** 0.5 / 2)  # about 150 inputs are not zero
        self.bias1 = nn.Parameter(torch.zeros(hidden))
        self.body2, self.head = nn.Linear(hidden, hidden), nn.Linear(hidden, OUTPUTS)
        if aux:
            self.extra = nn.Linear(hidden, sum(HEADS.values()))

    def forward(self, x):
        index, value, start = x
        h = F.embedding_bag(index, self.body1, start, mode='sum', per_sample_weights=value) + self.bias1
        return self.head(self.top(h))

    def top(self, h):
        return torch.relu(self.body2(torch.relu(h)))

    def both(self, x):
        index, value, start = x
        h = self.top(F.embedding_bag(index, self.body1, start, mode='sum', per_sample_weights=value) + self.bias1)
        return self.head(h), self.extra(h)


def export(net, path):
    with open(path + '.tmp', 'wb') as f:
        f.write(struct.pack('<4i', -5, *net.body1.shape, OUTPUTS))
        for t in (net.body1, net.bias1, net.body2.weight.T, net.body2.bias, net.head.weight.T, net.head.bias):
            f.write(t.detach().cpu().contiguous().numpy().astype('<f4').tobytes())
    os.replace(path + '.tmp', path)


def extra_losses(out, table, rows):
    future, (parts, awards, milestones, ahead, _, space, cities, _) = table.extra(rows)
    out = dict(zip(HEADS, torch.split(out, list(HEADS.values()), 1)))
    scale = lambda v: torch.tensor(v, device=out['parts'].device, dtype=torch.float32)
    return {'parts': F.smooth_l1_loss(out['parts'], parts.float() / scale(PARTS)),
            'goals': F.binary_cross_entropy_with_logits(out['goals'], torch.cat([awards, milestones], 1).float()),
            'ahead': F.binary_cross_entropy_with_logits(out['ahead'], ahead.float() / 2),  # each award, funded or not
            'map': F.cross_entropy(out['map'].reshape(-1, KINDS), space.reshape(-1).long()),
            'cities': F.smooth_l1_loss(out['cities'], cities.float() / 2),
            'future': F.smooth_l1_loss(out['future'], future / scale(AHEAD))}


def losses(net, table, rows, extra=False):
    x, y = table.batch(rows)
    out, more = net.both(x) if extra else (net(x), None)
    if extra:
        return main_losses(out, y) + (extra_losses(more, table, rows),)
    return main_losses(out, y)


def main_losses(out, y):
    return (F.binary_cross_entropy_with_logits(out[:, 0], y[:, 0]), F.smooth_l1_loss(out[:, 1], y[:, 1]), F.smooth_l1_loss(out[:, 2], y[:, 2]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--data', nargs='+', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--model', required=True)
    ap.add_argument('--hidden', type=int, default=512)
    ap.add_argument('--steps', type=int, default=1200)
    ap.add_argument('--batch', type=int, default=4096)
    ap.add_argument('--lr', type=float, default=1e-3)
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--aux', type=float, default=0, help='weight of each extra target; 0: none')
    args = ap.parse_args()
    device = 'cuda' if torch.cuda.is_available() else 'cpu'
    torch.manual_seed(args.seed)
    tables = [Table(p, device) for p in args.data]
    assert not args.aux or all(t.aux for t in tables), 'games without extra targets'
    net = Net(tables[-1].inputs, args.hidden, args.aux > 0).to(device)
    if os.path.exists(args.model):
        net.load_state_dict(torch.load(args.model, weights_only=True, map_location=device))
    # Whole games are held out: 16 in a row have both modes and every number of players.
    held = lambda t: t.game % 320 < 16
    train = [(t, r) for t in tables for m in (0, 1) if len(r := torch.nonzero(~held(t) & (t.mode == m))[:, 0])]
    share = torch.tensor([1 / sum(int(u.mode[s[0]]) == int(t.mode[r[0]]) for u, s in train) for t, r in train])
    decay = [p for p in net.parameters() if p.dim() > 1]
    plain = [p for p in net.parameters() if p.dim() == 1]
    opt = torch.optim.AdamW([{'params': decay, 'weight_decay': 1e-2}, {'params': plain, 'weight_decay': 0}], lr=args.lr, fused=device == 'cuda')
    schedule = torch.optim.lr_scheduler.OneCycleLR(opt, args.lr, total_steps=args.steps, pct_start=0.1)
    for _ in range(args.steps):
        t, rows = train[int(torch.multinomial(share, 1))]
        win, margin, left, *more = losses(net, t, rows[torch.randint(len(rows), (args.batch,), device=device)], args.aux > 0)
        opt.zero_grad()
        (win + margin + 0.2 * left + (args.aux * sum(more[0].values()) if more else 0)).backward()
        nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        schedule.step()
    text = []
    with torch.no_grad():
        t = tables[-1]
        for mode, label in enumerate(('base', 'corporate')):
            for name, mask in (('train', ~held(t)), ('held out', held(t))):
                rows = torch.nonzero(mask & (t.mode == mode))[:, 0]
                if len(rows):
                    parts = losses(net, t, rows[torch.randint(len(rows), (16384,), device=device)], args.aux > 0)
                    text.append(f'{label} {name}: win {parts[0]:.3f} margin {parts[1]:.3f} left {parts[2]:.4f}' + ''.join(f' {k} {v:.3f}' for k, v in (parts[3].items() if args.aux else ())))
    print('  net', '; '.join(text), flush=True)
    torch.save(net.state_dict(), args.model + '.tmp')
    os.replace(args.model + '.tmp', args.model)
    export(net, args.out)


if __name__ == '__main__':
    main()
