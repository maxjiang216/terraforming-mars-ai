# True solo search and overnight training

The objective is to finish all three parameters by the end of generation 14. The value network ranks unfinished positions by predicted win probability with a small penalty for missing steps. A completed planet takes priority, then points and remaining money. The search stops at the next unknown draw or the end of a generation. It never reads ahead in the deck. The first ten cards and both corporation choices still get exhaustive purchase scoring with search enabled.

## What changed

- The search keeps a reusable array of bucket heads and a chain of incomparable resource vectors for each position key. When a stronger position arrives, it unlinks the weaker one and marks its node. Existing children can still trace their moves back through that node. Each accepted state counts toward the cap, even after a later improvement. The 64-bit keys use hardware block mixing where supported.
- Workers share spare blocks of 256 end positions. Filtering moves small indices, and a worker gives blocks back on both success and fallback. This avoids growing a vector of full game states to each thread's high-water mark.
- Move generation reuses a buffer, checks only the actual hand and relevant played cards, and caches the top tile space by the complete board layout. CPU inference collects positive activations eight at a time.
- The two inference threads keep their own fixed CUDA buffers. Workers pack eight sparse inputs at a time. The GPU scatters 32-bit indices directly and applies ReLU in place. The model, feature set, FP16 inference, search limit, beam fallback and training file format are unchanged.
- The training loop reserves the test seed range starting at 900000000. Previously round 90 would have trained on evaluation deals. Earlier rounds keep their original seeds. The loop now reports self-play throughput and GPU batch sizes.

## Checks

```sh
make build/solo build/solo_gpu
make test
python3 -m unittest tests.test_solo
build/solo check --games 20 --seed 900000000 --weights data/solo_full/w2.bin \
  --missing 0.003 --full 30000 --width 30 --threads 2
```

The CPU comparison covered 1,076 searches and 832,578 brute-force end positions. Both binaries kept 62,842 end positions, with 108 metal-payment exceptions and zero unexplained misses in this sample. The check now fails if it compares nothing. The 100 fixed CPU deals with the same settings had identical corporation, missing steps, VP and money before and after. A single-worker CPU run with round 5 exploration produced byte-identical training files on 24 games (472 positions).

The existing search has limits. It fixes tile placement and some choices on cards, and orders sales before other actions. As documented in HANDOFF.md, payment order can change the split between metal and cash. The brute-force check skips large trees. The search still identifies transpositions by a 64-bit hash, so collisions are possible.

## Measurements

The machine has an i7-12700H, 15 GiB RAM and a 6 GiB laptop RTX 3060. The baseline is a copy of the original GPU binary. Both versions used the same 256-unit `data/solo_full/w4.bin`, `--gpu 1 --full 30000 --width 30` and a process niceness of 10. Times include startup and writing results. RSS is peak resident memory from wait4. GPU memory is sampled per process with nvidia-smi and only covers inference. The Python training step runs separately.

For evaluation on seeds 900000000–900001999 with `--missing 0.003`, all three configurations won the same 1,389 games (69.45%) and had the same remaining step counts on every deal. At 96 workers the results differed on VP or money on three deals. Changing the optimized binary from 96 to 48 workers also changed nine such rows. This is consistent with different batch shapes in FP16 inference. There is no measured improvement in win rate from the optimization itself.

| GPU evaluation | Wall time | CPU user time | Peak RAM | GPU memory |
| --- | ---: | ---: | ---: | ---: |
| Original, 96 workers | 27.89 s | 200.8 s | 3,566 MiB | 262 MiB |
| Optimized, 96 workers | 12.57 s | 121.7 s | 1,628 MiB | 256 MiB |
| Optimized, 48 workers | 13.26 s | 122.2 s | 1,268 MiB | 256 MiB |

Another solo job overlapped the original evaluation. Use the repeated self-play runs below for throughput comparisons. Other programs also used the laptop during testing.

Each self-play trial used 1,500 games and the round 5 exploration settings. The run order was optimized 96, original 96, optimized 64, optimized 48, original 96, optimized 96.

| Self-play | Games/s | CPU user time | Peak RAM | GPU memory |
| --- | ---: | ---: | ---: | ---: |
| Original, 96 workers | 96.2, 94.4 | 168.9, 168.9 s | 3,424–3,515 MiB | 262–264 MiB |
| Optimized, 96 workers | 140.4, 142.6 | 103.5, 102.6 s | 1,628–1,629 MiB | 256 MiB |
| Optimized, 64 workers | 137.3 | 102.6 s | 1,383 MiB | 256 MiB |
| Optimized, 48 workers | 130.9 | 103.0 s | 1,258 MiB | 256 MiB |

With 96 workers the same 3,000 games took 21.20 s versus 31.48 s, about 48% more games per second. Comparing saved samples by game, one to three of 1,500 games differed between the first baseline and either optimized trial. One win changed in the first trial, none in the second. Even the two baseline trials differed on one game's samples. More self-play per hour is the measured gain. The latest training result of 70.70% is from the existing round 5 net in `runs/solo-full.log`, trained before these changes.

To repeat a self-play timing from the repository root, write to a fresh temporary directory.

```sh
bench=$(mktemp -d)
/usr/bin/time -v nice -n 10 build/solo_gpu selfplay --weights data/solo_full/w4.bin \
  --games 1500 --seed 50000001 --missing 0.0065536 --noise 0.004 --random 0.01 \
  --full 30000 --width 30 --gpu 1 --threads 96 --out "$bench/games.bin"
```

## Overnight run

Use 96 workers for maximum measured throughput or 64 if sharing the machine. Keep the 256-unit network and 20,000 games per round for this checkpoint. RAM for saved samples scales with games per round. Training loads the replay window onto the GPU, so doubling both games and window would quadruple the replay storage. More rounds keep that window bounded. The trainer retains the exported weights of each round and rolls off older game files.

The following example resumes `data/solo_full` for roughly eight hours using the existing experiment launcher. Only one trainer should write that directory at a time. `--rounds` is the total round limit including existing files. `--minutes` checks the longest observed round before starting another and can overrun if later rounds get more expensive. The optimized executable is `build/solo_gpu`. The previous `build/solo_gpu_run` is a separate copy.

```sh
make build/solo_gpu
run-exp solo-overnight nice -n 10 .venv/bin/python train/solo.py \
  --dir data/solo_full --rounds 500 --minutes 480 --games 20000 --steps 400 \
  --tests 2000 --window 4 --full 30000 --width 30 --gpu --threads 96
```

Track the fixed-deal evaluation win rate and held-out win loss in `runs/solo-overnight.log`. For comparing candidate checkpoints selected from this log, use a fresh set of deals, for example `--seed 901000000 --games 5000`, inside the reserved block. No win-rate gain from additional rounds is guaranteed.
