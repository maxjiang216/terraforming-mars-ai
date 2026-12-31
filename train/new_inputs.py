#!/usr/bin/env python3
"""Moves a net of the real solo game to the inputs with the map and without the "playable" flags and the gone cards.

new_inputs.py OLD.pt NEW_DIR [--data OLD_GAMES...]    writes NEW_DIR/w0.bin and NEW_DIR/model.pt
New inputs start at zero. A card in hand takes over its flag's weights times --share, the part of
the time the flag was on. With --data it then trains on games saved with the old inputs (their map inputs are 0).
"""
import argparse
from pathlib import Path

import torch

import solo_net
from solo_net import CARDS, SCALAR

ap = argparse.ArgumentParser()
ap.add_argument('old')
ap.add_argument('folder')
ap.add_argument('--data', nargs='*', default=[])
ap.add_argument('--gone', action='store_true', help='keep the gone cards (build/solo_gpu_gone)')
ap.add_argument('--steps', type=int, default=900)
ap.add_argument('--share', type=float, default=0.5)
args = ap.parse_args()
state = torch.load(args.old, weights_only=True, map_location='cpu')
old = state['body1.weight']
assert old.shape[1] == SCALAR + 5 * CARDS
at = lambda k: old[:, SCALAR + k * CARDS:SCALAR + (k + 1) * CARDS]
state['body1.weight'] = torch.cat([old[:, :SCALAR], at(0), at(1) + args.share * at(2), at(3), *([at(4)] if args.gone else []), torch.zeros(len(old), 6 * 61)], 1)
state['body1.weight'][:, 116:SCALAR] = 0  # were never used
solo_net.FEATURES = state['body1.weight'].shape[1]
net = solo_net.Net(len(old))
net.load_state_dict(state)
if args.data:
    torch.manual_seed(0)
    net.cuda()
    solo_net.FEATURES = old.shape[1]
    tables = [solo_net.Table(p, 'cuda') for p in args.data]
    plain = solo_net.Table.batch
    def batch(table, rows):
        x, y, done = plain(table, rows)
        cards = lambda k: x[:, SCALAR + k * CARDS:SCALAR + (k + 1) * CARDS]
        return torch.cat([x[:, :SCALAR], cards(0), cards(1), cards(3), *([cards(4)] if args.gone else []), x.new_zeros(len(x), 6 * 61)], 1), y, done
    solo_net.Table.batch = batch
    train = [torch.nonzero(t.game % 20 != 0)[:, 0] for t in tables]
    held = [torch.nonzero(t.game % 20 == 0)[:, 0] for t in tables]
    def report(name):
        with torch.no_grad():
            parts = [[float(v) for v in solo_net.losses(net, t, r[:16384], True)] for t, r in zip(tables, held)]
        print(name, 'held out: win %.4f missing %.4f VP %.4f M€ %.4f' % tuple(sum(c) / len(c) for c in zip(*parts)))
    report('converted')
    opt = torch.optim.AdamW(net.parameters(), lr=5e-4, weight_decay=1e-2)
    schedule = torch.optim.lr_scheduler.OneCycleLR(opt, 5e-4, total_steps=args.steps, pct_start=0.1)
    for step in range(args.steps):
        k = step % len(tables)
        win, missing, points, money = solo_net.losses(net, tables[k], train[k][torch.randint(len(train[k]), (4096,), device='cuda')], True)
        opt.zero_grad()
        (win + 2 * missing + points + 0.3 * money).backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        schedule.step()
    report('trained')
    solo_net.FEATURES = state['body1.weight'].shape[1]
folder = Path(args.folder)
folder.mkdir(parents=True, exist_ok=True)
assert not (folder / 'w0.bin').exists(), 'folder already has a net'
torch.save(net.state_dict(), folder / 'model.pt')
solo_net.export(net, str(folder / 'w0.bin'))
