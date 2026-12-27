#!/bin/sh
# Best cardless line for every corporation, one file each in lines/cardless/.
seq 0 11 | xargs -P ${JOBS:-6} -I{} sh -c './build/solve ${WIDTH:-3000} 2 {} > lines/cardless/{}.txt; head -1 lines/cardless/{}.txt'
