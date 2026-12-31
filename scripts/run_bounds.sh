#!/bin/sh
cd "$(dirname "$0")/.." || exit 1
# Relaxed lower bounds per corporation. Plants and heat are exact; a run that
# hits the state limit still reports a valid (weaker) bound.
seq 0 11 | xargs -P 2 -I{} ./build/bound {}
