#!/bin/sh
# Pairs of early winners, and the science route, width 4000, on the engine with
# Mohole Area fixed. Summary: python3 train/sci.py runs/pairs
runs wait metal > /dev/null 2>&1
B="./build/az_loose beam --width 4000 --weights data/w40.bin --rank policy --lambda 3 --threads 12"
go() { n=$1; shift; $B --tag "_pairs_$n" "$@" > "runs/pairs/w4000_$n.txt" < /dev/null; echo "done: $n"; }
L="--late-prior 0.01"
$B $L --tag _pairs_base > runs/pairs/base.txt < /dev/null
M="Media Group" A="Optimal Aerobraking" C="Earth Catapult"
O="Research:1,Search For Life:1,Olympus Conference:1,Quantum Extractor:1,Mass Converter:1"
O2="Research:1,Search For Life:1,Olympus Conference:1,Quantum Extractor:2,Mass Converter:2"
E="Lagrange Observatory:2,AI Central:3,Anti-Gravity Technology:4"
go sci_fast $L --plan "$O,$E"
go sci_fast_p05 --late-prior 0.05 --plan "$O,$E"
go sci_slow $L --plan "$O2,$E"
go sci_slower $L --plan "$O2,Lagrange Observatory:3,AI Central:4,Anti-Gravity Technology:5"
go sci_media_aero $L --plan "$O,$M:2,$A:2,$E"
go sci_no_antigrav $L --plan "$O,$M:2,$A:2"
go media1 $L --plan "$M:1"
go media1_aero1 $L --plan "$M:1,$A:1"
go media1_aero2 $L --plan "$M:1,$A:2"
go media1_catapult1 $L --plan "$M:1,$C:1"
go media1_catapult2 $L --plan "$M:1,$C:2"
go catapult1_aero2 $L --plan "$C:1,$A:2"
go media1_catapult2_aero3 $L --plan "$M:1,$C:2,$A:3"
python3 train/sci.py runs/pairs
