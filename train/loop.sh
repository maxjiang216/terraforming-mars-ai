#!/bin/sh
# Warm start from beam search, then self-play / train iterations.
# Run from the project directory. Restarting resumes after the last iteration.
set -e
PY=.venv/bin/python
ITERS=${ITERS:-40}
mkdir -p data lines
if [ ! -f data/w0.bin ]; then
    echo "== beam baselines"
    ./build/az beam --width 3000
    ./build/az beam --width 20000
    echo "== warm start"
    ./build/az imitate --games 8000 --width 60 --out data/imitate.bin
    $PY train/train.py --steps 8000 --out data/w0.bin --init data/model.pt data/imitate.bin
fi
i=1
while [ $i -le $ITERS ]; do
    if [ ! -f data/w$i.bin ]; then
        echo "== iteration $i"
        ./build/az selfplay --games 720 --sims 200 --weights data/w$((i-1)).bin --seed $i --out data/self$i.bin
        # Train on the last six iterations; keep the beam data for the first few.
        files=""
        j=$i
        while [ $j -ge 1 ] && [ $j -gt $((i-6)) ]; do files="$files data/self$j.bin"; j=$((j-1)); done
        if [ $i -le 4 ]; then files="$files data/imitate.bin"; fi
        $PY train/train.py --steps 2500 --out data/w$i.bin --init data/model.pt $files
        printf 'eval (no noise) '
        ./build/az selfplay --games 96 --sims 400 --weights data/w$i.bin --noise 0 --seed 999
        rm -f data/self$((i-6)).bin
    fi
    i=$((i+1))
done
