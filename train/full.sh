#!/bin/sh
# Full-width run of the best openings, all corporations. ONLY when the user is away, nothing beside it (memory).
# Start:   run-exp full train/full.sh        Trial: WIDTH=20 CORPS=11 OUT=/tmp/x sh train/full.sh
# Summary: grep vp runs/full/*.txt           Already finished parts are skipped on a restart.
W=${WIDTH:-30000}; OUT=${OUT:-runs/full}; mkdir -p "$OUT"
go() {
  n=$1; c=$2; shift 2
  [ -f "$OUT/$n.done" ] && return
  ./build/az_full beam --width "$W" --weights data/w40.bin --rank policy --lambda 3 --threads 4 --late-prior 0.01 \
    ${c:+--corps "$c"} --tag "_full${W}_$n" "$@" > "$OUT/$n.txt" < /dev/null && touch "$OUT/$n.done"
  echo "done: $n"
}
S="Research:1,Search For Life:1,Olympus Conference:1"
E="Lagrange Observatory:2,AI Central:3,Anti-Gravity Technology:4"
A1="Earth Office:1,Media Group:1,Business Contacts:1,$S,Quantum Extractor:1,Mass Converter:1,Optimal Aerobraking:1,Technology Demonstration:1"
go media_catapult_aero "$CORPS" --plan "Media Group:1,Earth Catapult:2,Optimal Aerobraking:3"
go sci_aero1 "${CORPS:-11}" --plan "$A1,$E"
go sci_fast "${CORPS:-0,11}" --plan "$S,Quantum Extractor:1,Mass Converter:1,$E"
go sci_slow "$CORPS" --plan "$S,Quantum Extractor:2,Mass Converter:2,$E"
go media_aero "$CORPS" --plan "Media Group:1,Optimal Aerobraking:1"
