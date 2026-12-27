#!/bin/sh
# Routes to the cards that need science tags, all corporations, width 1000.
runs wait late > /dev/null 2>&1
B="./build/az_sci beam --width 1000 --weights data/w40.bin --rank policy --lambda 3 --threads 12"
go() { n=$1; shift; $B --tag "_sci_$n" "$@" > "runs/sci/w1000_$n.txt" < /dev/null; echo "done: $n"; }
cp runs/late/w1000_base.txt runs/sci/base.txt
S="Research:1,Search For Life:1"
go ai_g2 --plan "$S,AI Central:2"
go ai_g3 --plan "$S,AI Central:3"
go quantum_g2 --plan "$S,Lagrange Observatory:1,Quantum Extractor:2"
go quantum_g3 --plan "$S,Lagrange Observatory:2,Quantum Extractor:3"
go quantum_mass_g3 --plan "$S,Lagrange Observatory:2,Quantum Extractor:2,Mass Converter:3"
go all_g3 --plan "$S,Lagrange Observatory:1,Quantum Extractor:2,Mass Converter:2,AI Central:3,Anti-Gravity Technology:3"
go all_g4 --plan "$S,Lagrange Observatory:2,Quantum Extractor:2,Mass Converter:3,AI Central:3,Anti-Gravity Technology:4"
go ai_first --plan "$S,AI Central:2,Quantum Extractor:3,Mass Converter:3,Lagrange Observatory:3,Anti-Gravity Technology:4"
for v in 3 6 10 15; do go bonus$v --science $v; done
python3 train/sci.py
