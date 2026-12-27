#!/bin/sh
# Titanium and steel strategies with metal valued at what it pays for (--metal 1).
# All corporations, width 1000. Summary: python3 train/sci.py runs/metal
runs wait sci > /dev/null 2>&1
B="./build/az_metal beam --width 1000 --weights data/w40.bin --rank policy --lambda 3 --threads 12"
go() { n=$1; shift; $B --tag "_metal_$n" "$@" > "runs/metal/w1000_$n.txt" < /dev/null; echo "done: $n"; }
cp runs/late/w1000_base.txt runs/metal/base.txt
go scoring_only --metal 1
go alloys_g1 --metal 1 --plan "Advanced Alloys:1"
go alloys_g2 --metal 1 --plan "Advanced Alloys:2"
go timine_g1 --metal 1 --plan "Titanium Mine:1"
go timine_alloys --metal 1 --plan "Titanium Mine:1,Advanced Alloys:2"
go rights_timine_alloys --metal 1 --plan "Mining Rights:1,Titanium Mine:1,Advanced Alloys:2"
go astmining_g2 --metal 1 --plan "Asteroid Mining:2"
go astmining_alloys --metal 1 --plan "Asteroid Mining:2,Advanced Alloys:2"
go elevator_g1 --metal 1 --plan "Space Elevator:1"
go elevator_g2 --metal 1 --plan "Space Elevator:2"
go elevator_mine --metal 1 --plan "Mine:1,Space Elevator:2"
python3 train/sci.py runs/metal
