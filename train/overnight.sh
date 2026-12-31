#!/bin/bash
# train/duel.py until MINUTES from now, started again where it stopped if it fails (docs/DUEL.md).
#   train/overnight.sh MINUTES ARGS_OF_duel.py...
end=$(( $(date +%s) + $1 * 60 )); shift
for try in 1 2 3 4 5 6; do
    left=$(( (end - $(date +%s)) / 60 ))
    [ "$left" -gt 0 ] || break
    .venv/bin/python -u train/duel.py --minutes "$left" "$@" && exit 0
    echo "-- failed at $(date +%H:%M), try $try; again in 60 s"
    sleep 60
done
exit 1
