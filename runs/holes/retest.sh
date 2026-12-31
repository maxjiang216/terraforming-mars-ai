#!/bin/sh
# Retest in 4 parts, low memory; a restart skips finished parts. Game index = line within the part.
cd /home/max/projects/terraforming-mars-ai/runs/holes || exit 1
[ -f part.00 ] || split -d -l 396 retest.jobs part.
for i in 00 01 02 03; do
  [ -s part.$i.done ] && continue
  while [ "$(awk '/MemAvailable/{print int($2/1000)}' /proc/meminfo)" -lt 3500 ]; do sleep 15; done
  choom -n 1000 -- nice -n 10 ./search_bin search --jobs part.$i --weights net.bin --games-out part.$i.txt \
    --exact-hash 1 --late-prior 0 --threads 14 --gpu 1 --loose 1 || exit 1
  [ "$(wc -l < part.$i.txt)" -eq "$(wc -l < part.$i)" ] || exit 1
  mv part.$i.txt part.$i.done; echo "part $i done"
done
