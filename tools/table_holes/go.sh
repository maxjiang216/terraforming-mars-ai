exec systemd-run --user --scope -q -p MemoryMax=3G -p MemorySwapMax=0 nice -n 10 taskset -c 12,13,14,15 "$@"
