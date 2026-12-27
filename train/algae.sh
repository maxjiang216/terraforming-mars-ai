#!/bin/sh
# Is Arctic Algae worth it? Baseline is runs/ab/d1.txt (same settings).
run() { tag=$1; shift; ./build/az_dom beam --width 2000 --weights data/w40.bin --rank policy --lambda 3 --threads 7 --tag _$tag "$@" > runs/ab/$tag.txt; }
run algae1 --force "Arctic Algae" --force-gen 1 & run algae2 --force "Arctic Algae" --force-gen 2 & wait
run potential --potential 1 & run algae1p --force "Arctic Algae" --force-gen 1 --potential 1 & wait
echo "columns: baseline, forced gen 1, forced gen 2, potential only, forced gen 1 + potential"
g() { grep " gen " runs/ab/$1.txt | sort | cut -c33-48; }
g algae1 > runs/ab/a; g algae2 > runs/ab/b; g potential > runs/ab/c; g algae1p > runs/ab/d
grep " gen " runs/ab/d1.txt | sort | cut -c1-48 | paste - runs/ab/a runs/ab/b runs/ab/c runs/ab/d
