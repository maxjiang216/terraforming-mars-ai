#!/bin/sh
# Self-play for points if won, 0 if lost, with the map inputs, a choice of space for tiles and points learned from won games only.
# Starts from data/solo_map/w0.bin (w5 of data/solo_full, converted and trained on saved games by train/new_inputs.py). Arguments: minutes. Goes on after the last finished round.
# DIR=data/solo_gone GONE=_gone: the same with inputs for the gone cards.
# Search by beam only (--full 1): as good as the full search in play, and faster. WIDTH=60 plays best but is half as fast.
D=${DIR:-data/solo_map}
B=build/$(basename $D)_run  # a copy, so that builds do not disturb the run
[ -e $B ] || cp build/solo_gpu$GONE $B
[ -e $D/w1.bin ] || $B eval --games 2000 --seed 900000000 --weights $D/w0.bin --missing 0.21 --vp 1 \
  --full 1 --width ${WIDTH:-20} --buy 2 --grow 2 --grow-first 6 --spots 1 --gpu 1 --threads 96
exec .venv/bin/python train/solo.py --dir $D --binary $B --rounds 500 --minutes "${1:-30}" --games ${GAMES:-80000} --steps ${STEPS:-1200} \
  $EXTRA --tests 2000 --window ${WINDOW:-4} --full 1 --width ${WIDTH:-20} --buy 2 --grow 2 --spots 1 --score --gpu --threads 96
