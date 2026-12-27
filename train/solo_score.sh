#!/bin/sh
# Self-play for points if won, 0 if lost, from the net data/solo_full/w5.bin (copied to data/solo_score/w0.bin).
# Arguments: minutes. Goes on after the last finished round.
B=build/solo_score_run
[ -e data/solo_score/w1.bin ] || $B eval --games 2000 --seed 900000000 --weights data/solo_score/w0.bin --missing 0.21 --vp 1 \
  --full 3000 --width 30 --buy 4 --gpu 1 --threads 96
exec .venv/bin/python train/solo.py --dir data/solo_score --binary $B --rounds 500 --minutes "${1:-30}" --games 10000 --steps 400 \
  --tests 2000 --window 4 --full 3000 --width 30 --buy 4 --score --gpu --threads 96
