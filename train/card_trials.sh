#!/bin/sh
# Forces each card of train/cards.txt to be the first play of generation 1, 2
# or 3, for every corporation, and compares with an unforced search.
runs wait "${AFTER:-algae2}" > /dev/null 2>&1
B="./build/az_dom beam --width ${WIDTH:-1000} --weights data/w40.bin --rank policy --lambda 3 --threads 12"
$B --tag _trial_base > runs/cards/base.txt
n=0
while IFS= read -r card; do
    n=$((n+1))
    for g in 1 2 3; do
        $B --tag "_trial_${n}_g$g" --force "$card" --force-gen $g > "runs/cards/$card.$g.txt" < /dev/null
    done
    echo "done: $card"
done < train/cards.txt
python3 train/card_trials.py
