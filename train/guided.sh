#!/bin/sh
# Compare net-guided beam search variants against the plain heuristic beam.
set -e
W=data/w40.bin
for l in 0 1 3 10 30; do
    echo "== policy lambda $l"
    ./build/az beam --width ${WIDTH:-3000} --weights $W --rank policy --lambda $l --threads 12
done
echo "== value"
./build/az beam --width ${WIDTH:-3000} --weights $W --rank value --threads 12
