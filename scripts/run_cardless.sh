#!/bin/sh
# Best cardless line for every corporation, one file each in lines/cardless/.
cd "$(dirname "$0")/.." || exit 1
seq 0 11 | xargs -P ${JOBS:-6} -I{} sh -c './build/solve ${WIDTH:-3000} 2 {} > lines/cardless/{}.txt; head -1 lines/cardless/{}.txt'
