#!/bin/sh
# All 208 cards: (1) which prior to give cards the net never saw, against the old
# 190-card binary; (2) trial winners forced early at width 4000; (3) new cards
# forced at width 1000. Results in runs/late/, summary by train/late.py.
runs wait card-trials > /dev/null 2>&1
O="--weights data/w40.bin --rank policy --lambda 3 --threads 12"
go() { out=$1; shift; "$@" > "runs/late/$out.txt" < /dev/null; echo "done: $out"; }
go w2000_old190 ./build/az_dom beam --width 2000 $O --tag _late_old
for p in 0.01 0.05 0.2; do go w2000_prior$p ./build/az_all beam --width 2000 $O --late-prior $p --tag _late_p$p; done
go w4000_base ./build/az_all beam --width 4000 $O --tag _late_base
for t in "Media Group:1" "Media Group:2" "Earth Catapult:1" "Earth Catapult:2" "Optimal Aerobraking:1" "Optimal Aerobraking:2" "Optimal Aerobraking:3" "Arctic Algae:2"; do
    c=${t%:*}; g=${t#*:}; n=$(echo "$c" | tr -d ' ')
    go "w4000_$n.$g" ./build/az_all beam --width 4000 $O --force "$c" --force-gen $g --tag "_late_${n}_g$g"
done
go w1000_base ./build/az_all beam --width 1000 $O --tag _late_base
for c in "Hackers" "Olympus Conference" "Mars University" "Viral Enhancers" "Media Archives" "Greenhouses" "Energy Saving" "Extreme-Cold Fungus" "Nitrite Reducing Bacteria"; do
    n=$(echo "$c" | tr -d ' ')
    for g in 1 2 3; do go "w1000_$n.$g" ./build/az_all beam --width 1000 $O --force "$c" --force-gen $g --tag "_late_${n}_g$g"; done
done
python3 train/late.py
