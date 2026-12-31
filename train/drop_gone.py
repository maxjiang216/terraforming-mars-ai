#!/usr/bin/env python3
"""Goes on from a run whose nets had inputs for each gone card, with only their number instead.

drop_gone.py OLD_DIR NEW_DIR ROUND [--fresh] [--steps N]
Converts the games of the last four rounds up to ROUND, trains a net on them (from OLD_DIR/wROUND.bin, or from random weights
with --fresh) and writes it as w0.bin .. wROUND.bin, so that train/solo.py goes on with round ROUND + 1.
"""
import argparse
import struct
from pathlib import Path

import numpy as np
import torch

import solo_net
from solo_net import CARDS, SCALAR

FIRST, LAST = SCALAR + 3 * CARDS, SCALAR + 4 * CARDS  # inputs of the gone cards
COUNT = 123                                            # their number / 30, as in features() of src/solo/solo.cpp


def convert(old, new):
    with open(old, 'rb') as f:
        n, nx = struct.unpack('<qq', f.read(16))
        end, game = np.fromfile(f, '<i4', n), np.fromfile(f, '<i4', n)
        index, value = np.fromfile(f, '<i2', nx), np.fromfile(f, '<f2', nx)
        rest = f.read()
    gone = (index >= FIRST) & (index < LAST)
    so_far = np.concatenate([[0], np.cumsum(gone, dtype=np.int64)])
    start = np.concatenate([[0], end[:-1]])
    count = so_far[end] - so_far[start]
    row = np.repeat(np.arange(n, dtype=np.int32), end - start)
    first = gone & (so_far[1:] - so_far[start][row] == 1)  # becomes the number
    index = np.where(first, COUNT, np.where(index >= LAST, index - CARDS, index)).astype('<i2')
    value = value.copy()
    value[first] = (count[row[first]].astype(np.float32) / 30).astype('<f2')
    keep = ~gone | first
    end = np.cumsum(end - start - count + (count > 0)).astype('<i4')
    index, value = index[keep], value[keep]
    with open(str(new) + '.tmp', 'wb') as f:
        f.write(struct.pack('<qq', n, len(index)))
        for a in (end, game, index, value):
            f.write(a.tobytes())
        f.write(rest)
    Path(str(new) + '.tmp').rename(new)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('old', type=Path)
    ap.add_argument('new', type=Path)
    ap.add_argument('round', type=int)
    ap.add_argument('--fresh', action='store_true')
    ap.add_argument('--steps', type=int, default=2400)
    args = ap.parse_args()
    args.new.mkdir(parents=True, exist_ok=True)
    files = []
    for r in range(args.round - 3, args.round + 1):
        source = args.old / f'games{r}.bin'
        if source.exists():
            files.append(args.new / source.name)
            if not files[-1].exists():
                convert(source, files[-1])
    raw = (args.old / f'w{args.round}.bin').read_bytes()
    _, features, hidden, _ = struct.unpack('<4i', raw[:16])
    solo_net.FEATURES = features - CARDS
    torch.manual_seed(args.round)
    net = solo_net.Net(hidden)
    if not args.fresh:
        data = torch.from_numpy(np.frombuffer(raw, '<f4', offset=16).copy())
        with torch.no_grad():
            for layer, inputs in ((net.body1, features), (net.body2, hidden), (net.head, hidden)):
                outputs = layer.out_features
                weight, data = data[:inputs * outputs].view(inputs, outputs).T, data[inputs * outputs:]
                if layer is net.body1:
                    weight = torch.cat([weight[:, :FIRST], weight[:, LAST:]], 1)
                    weight[:, COUNT] = 0
                layer.weight.copy_(weight)
                layer.bias.copy_(data[:outputs])
                data = data[outputs:]
    net.cuda()
    tables = [solo_net.Table(f, 'cuda') for f in files]
    train = [torch.nonzero(t.game % 20 != 0)[:, 0] for t in tables]
    held = [torch.nonzero(t.game % 20 == 0)[:, 0][:30000] for t in tables]
    rate = 1e-3 if args.fresh else 5e-4
    opt = torch.optim.AdamW(net.parameters(), lr=rate, weight_decay=1e-2)
    schedule = torch.optim.lr_scheduler.OneCycleLR(opt, rate, total_steps=args.steps, pct_start=0.1)
    for step in range(args.steps):
        k = step % len(tables)
        win, missing, points, money = solo_net.losses(net, tables[k], train[k][torch.randint(len(train[k]), (4096,), device='cuda')], True)
        opt.zero_grad()
        (win + 2 * missing + points + 0.3 * money).backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        schedule.step()
    with torch.no_grad():
        parts = [[float(v) for v in solo_net.losses(net, t, r, True)] for t, r in zip(tables, held)]
    print([f.name for f in files], 'held out: win %.4f missing %.4f VP %.4f M€ %.4f' % tuple(sum(c) / len(c) for c in zip(*parts)))
    torch.save(net.state_dict(), args.new / 'model.pt')
    for r in range(args.round + 1):
        solo_net.export(net, str(args.new / f'w{r}.bin'))


if __name__ == '__main__':
    main()
