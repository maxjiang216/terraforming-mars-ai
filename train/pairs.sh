#!/bin/sh
# Pairs and triples of the cards that helped when forced early, width 4000.
# Summary: python3 train/sci.py runs/pairs
runs wait metal > /dev/null 2>&1
B="./build/az_metal beam --width 4000 --weights data/w40.bin --rank policy --lambda 3 --threads 12 --late-prior 0.01"
go() { n=$1; shift; $B --tag "_pairs_$n" "$@" > "runs/pairs/w4000_$n.txt" < /dev/null; echo "done: $n"; }
$B --tag _pairs_base > runs/pairs/base.txt < /dev/null
M="Media Group" A="Optimal Aerobraking" C="Earth Catapult"
go media1 --plan "$M:1"
go media1_aero1 --plan "$M:1,$A:1"
go media1_aero2 --plan "$M:1,$A:2"
go media1_aero3 --plan "$M:1,$A:3"
go media1_catapult1 --plan "$M:1,$C:1"
go media1_catapult2 --plan "$M:1,$C:2"
go catapult1_aero2 --plan "$C:1,$A:2"
go catapult1_media2_aero3 --plan "$C:1,$M:2,$A:3"
go media1_catapult2_aero3 --plan "$M:1,$C:2,$A:3"
python3 train/sci.py runs/pairs
