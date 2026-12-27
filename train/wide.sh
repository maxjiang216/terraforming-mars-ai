#!/bin/sh
# Wide net-guided beam. Few threads: each corporation needs 1-2 GB.
set -e
for l in ${LAMBDAS:-10 3}; do
    echo "== policy lambda $l width ${WIDTH:-30000}"
    ./build/az beam --width ${WIDTH:-30000} --weights data/w40.bin --rank policy --lambda $l --threads 4 --tag "${TAG:-_order}"
done
