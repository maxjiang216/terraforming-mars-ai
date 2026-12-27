#!/bin/sh
# Repeat of the gen 2 result at width 4000, against an unforced run.
run() { tag=$1; shift; ./build/az_dom beam --width 4000 --weights data/w40.bin --rank policy --lambda 3 --threads 6 --tag _$tag "$@" > runs/ab/$tag.txt; }
run base4k & run algae2_4k --force "Arctic Algae" --force-gen 2 & wait
echo "columns: baseline, forced gen 2 (width 4000)"
grep " gen " runs/ab/algae2_4k.txt | sort | cut -c33-48 > runs/ab/a
grep " gen " runs/ab/base4k.txt | sort | cut -c1-48 | paste - runs/ab/a
