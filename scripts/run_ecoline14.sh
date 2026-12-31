#!/bin/bash
# Ecoline without cards, gen 14: every final ocean layout (220), overnight.
# Pass 1 looks for a win at a middling width; pass 2 is wide, so that layouts may
# run dry with nothing cut. Finished parts are skipped on a restart.
# Limits of the search: no cities, at most 1 power plant, usual neutral setup.
# Settings: THREADS, W1, W2 (widths), S1, S2 (seconds per ranking), MEM (KB), ONLY (layouts), OUT.
set -u
cd "$(dirname "$0")/.."
OUT=${OUT:-runs/ecoline14}; export THREADS=${THREADS:-16} MALLOC_ARENA_MAX=4 OMP_WAIT_POLICY=passive
mkdir -p "$OUT"
g++ -std=c++20 -O3 -march=native -fopenmp -pthread -Isrc -o "$OUT/search" src/search/layout_search.cpp src/game/game.cpp src/game/board.cpp || exit 1
ulimit -v "${MEM:-6500000}"
sets=${ONLY:-$(cut -d' ' -f2 lines/cardless/ecoline14_order.txt)}
part() {  # name set seconds width expansions rankings
    local log="$OUT/$1_$2.log"
    grep -qs "^set" "$log" && return
    RANKS=$6 "$OUT/search" beam 14 "$2" "$3" "$OUT/win_$1_$2" "$4" "$5" > "$log.part" 2>&1 || echo "FAILED (memory?)" >> "$log.part"
    grep -q FAILED "$log.part" || mv "$log.part" "$log"
    grep -hE "^set|FAILED" "$log" "$log.part" 2>/dev/null | sed "s/^/$1 /"
}
for s in $sets; do part first "$s" "${S1:-120}" "${W1:-20000}" 100000 02; done
for s in $sets; do
    grep -q "RAN DRY" "$OUT/first_$s.log" 2>/dev/null && continue
    part wide "$s" "${S2:-900}" "${W2:-100000}" 3000000 0
done
echo "== summary"
echo "ran dry: $(grep -l 'RAN DRY' "$OUT"/first_*.log "$OUT"/wide_*.log 2>/dev/null | sed 's/.*_//' | sort -u | wc -l) layouts"
echo "wins:"; for f in "$OUT"/win_*.txt; do [ -f "$f" ] && echo "$f" && build/test_need_lines "$f"; done
exit 0
