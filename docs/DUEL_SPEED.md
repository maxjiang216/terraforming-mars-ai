# Duel self-play performance

**Use `taskset -c 0,2,4,6,8,10,12,16` and `--threads 64` for eight CPUs.** The working executable is `build/duel`. The requested 128-thread benchmark improved 18.2% on eight CPUs and 8.0% on twenty. The recommended setting matched the eight-CPU benchmark speed with about 340 MiB less process memory. The 27,000-game check sustained **78.54 games/s**.

## Nine-hour budget

Allowing 90 seconds per round for training and tests leaves `32,400 / rounds − 90` seconds for self-play per round. The figures below are time-based estimates rounded to the nearest hundred games. The long run is the closest measurement of sustained eight-CPU throughput. The two short-run columns use the direct comparison below.

| Rounds | Self-play seconds per round | 8 CPUs, long run | 8 CPUs, 75.30 games/s | 20 CPUs, 81.50 games/s | Sample memory at the long-run count |
|---:|---:|---:|---:|---:|---:|
| 20 | 1,530 | 120,200 | 115,200 | 124,700 | 6.63 GiB |
| 25 | 1,206 | 94,700 | 90,800 | 98,300 | 5.22 GiB |
| 30 | 990 | 77,800 | 74,500 | 80,700 | 4.29 GiB |

**For an unattended run, I would budget 60,000 games per round on eight CPUs** with the existing four-round training window. That projects to 3.31 GiB of training samples and leaves time for slower nets and larger test rounds. This is a planning estimate. I did not run training.

The limits are different for self-play and training. `train/duel_net.py` loads every table in the window onto the GPU. With the sampled files, the table tensors alone require about 14,801 bytes per game (4 bytes per sparse entry, 69 per row and 744 per game). Four rounds at the 20-round time budget already exceed the 6 GiB device. The 25-round target leaves under 0.8 GiB, less than the desktop and adviser were using together at the start. Even the 30-round target leaves limited room for CUDA, batches, optimizer state and changes in game length. The 90-second allowance is an assumption. Later rounds can use a pool of older nets and every fifth round adds a larger match. Existing run directories also retain their own copy of the engine.

## Direct comparison

Each row pools three 1,500-game runs at 128 threads. I alternated original and final in that order three times per CPU set. The laptop was already warm. The rates include process startup, loading the net and writing both files. Pooled throughput is 4,500 divided by the sum of elapsed seconds.

| CPUs | Build | Games/s by run | Pooled games/s | Mean CPU cores | Mean GPU busy | Peak RSS MiB | Peak device MiB | Mean batch |
|---|---|---|---:|---:|---:|---:|---:|---:|
| 8 | Original | 64.73, 63.36, 63.09 | 63.72 | 6.59 | 63.9% | 1,788 | 1,228 | 4,886 |
| 8 | Final | 76.83, 74.94, 74.17 | **75.30** | 5.51 | 75.7% | 1,700 | 1,234 | 5,490 |
| 20 | Original | 76.23, 75.26, 74.84 | 75.44 | 11.25 | 80.2% | 1,783 | 1,236 | 4,977 |
| 20 | Final | 81.86, 80.77, 81.87 | **81.50** | 7.75 | 86.0% | 1,693 | 1,260 | 4,826 |

These are **+18.2% on eight CPUs** and **+8.0% on all twenty**. With this net, the new eight-CPU build nearly matches the original using all twenty.

```sh
taskset -c 0,2,4,6,8,10,12,13 build/duel selfplay --games 1500 --seed 5100001 \
  --threads 128 --limit 1000 --weights data/duel_aux_test/start.w \
  --noise 1 --random 0.01 --keep 0.2 --any-corp 0.1 --out /tmp/duel_speed/a.bin
```

The original executable was saved as `/tmp/duel_speed/duel_base` before editing. For twenty CPUs I used `taskset -c 0-19`. Hardware was an i7-12700H with an RTX 3060 Laptop 6 GB. `runs` showed `duel-1` done before profiling. Timed jobs ran one at a time, separate from builds, profiling, tests and training. The desktop, adviser and servers stayed up. The GPU averaged 86–87 °C throughout the direct comparisons. Cooler starts were faster.

CPU cores are process user plus system CPU seconds divided by wall time. RSS is process peak resident memory from Linux resource usage. GPU utilization and memory are whole-device readings sampled with `nvidia-smi` every 0.5 s, including the desktop and resident adviser. Means average the three per-run measurements, peaks are maxima. Batch sizes come from the engine. The raw observations are in `/tmp/duel_speed/results` and the corresponding `.log`, `.gpu` and `.rss` files on this machine.

## Changes and evidence

Only `src/duel_play.cpp` changed in the engine. The existing `-march=native` build, scoring, search limits, random draws, file formats and command defaults remain in place.

1. **Encode GPU differences directly.** On the initial 650-game eight-CPU profile (`perf record -F 199 -e cpu-clock:u`), `inputs` accounted for 20.2% of user CPU samples and the two hot `evaluate` instantiations for 18.3%. The encoder now compares the 272 numeric inputs eight at a time, reuses the unseen-card totals when that set is unchanged, and computes the land mask once. For cards, action uses, counters and map layers it emits only differences. It still subtracts in float before conversion to half, with removals last in root order. Full rows and differences share one feature layout.
2. **Construct and filter candidates in place.** A fresh 900-game profile after the first change showed 13.9% in `memmove`, 10.8% in `actions` and 7.9% in `drop_dominated`. Breadth-first expansion writes completed candidates directly into the output. The second filter operates on the unscored suffix, the same group as before. This removes the copy out to a temporary vector and back. Scored candidates, their values and their order stay intact.

The incremental measurements used the same command. The second change was close to the cutoff during warm-up, so I also tested it with the order reversed at sustained temperature.

| Eight CPUs, 128 threads | Before games/s | After games/s | Gain |
|---|---:|---:|---:|
| Encoder, three pairs | 67.14 | 75.21 | 12.0% |
| In-place candidates, three pairs | 76.05 | 78.65 | 3.4% |
| In-place candidates, three reverse-order pairs | 72.03 | 76.81 | 6.6% |

Across the six pairs, in-place construction and filtering gained 5.0% and reduced peak RSS by 86 MiB. The comparison at the top measures the two changes together under sustained load. The incremental tests started at different temperatures.

For an extra twenty-CPU check I ran original, encoder only, then final, three times each at 128 threads. Their pooled rates were 75.49, 77.22 and 82.39 games/s respectively, giving incremental gains of 2.3% and 6.7%. The corresponding mean CPU use was 11.34, 8.93 and 7.82 cores and GPU use was 80.0%, 83.7% and 85.6%. Peak RSS was 1,785, 1,782 and 1,696 MiB.

## Settings and trials

I recommend **`taskset -c 0,2,4,6,8,10,12,16` with `--threads 64`** for the overnight eight-CPU job. These are the six fast cores with one thread each, plus one slower core from each L2 group. The original affinity ending in `12,13` is also a good choice. Differences of a couple of percent are within the variation on this laptop.

Each sweep entry used 1,500 games at the same seed and search settings. The first thread sweep used the requested affinity ending in `12,13`.

| Game threads | Games/s | Peak RSS MiB | Mean batch |
|---:|---:|---:|---:|
| 32 | 74.18 | 1,182 | 1,060 |
| 64 | 75.67 | 1,355 | 2,539 |
| 96 | 74.97 | 1,522 | 4,039 |
| 128 | 73.09 | 1,688 | 5,566 |
| 160 | 74.85 | 1,855 | 7,051 |
| 192 | 75.66 | 1,967 | 8,584 |
| 256 | 73.27 | 2,198 | 11,501 |

I compared CPU placements at 64 game threads, then reversed the order of the four fastest sets.

| CPUs | Games/s by run | Pooled games/s |
|---|---|---:|
| `0,2,4,6,8,10,12,16` | 78.92, 75.48 | 77.16 |
| `0,2,4,6,8,10,12,13` | 75.86, 75.29 | 75.57 |
| `0,2,4,6,12,13,16,17` | 75.67, 74.95 | 75.30 |
| `0,1,2,3,4,6,8,10` | 75.67, 74.36 | 75.01 |
| `12-19` | 69.21 | 69.21 |

I repeated the leading settings on the affinity ending in `12,16`, rotating the thread order. Each 64-thread run was preceded by the original binary at that setting.

| Build | Threads | Games/s by run | Pooled games/s | CPU cores | GPU busy | Peak RSS MiB | Peak device MiB |
|---|---:|---|---:|---:|---:|---:|---:|
| Original | 64 | 65.58, 65.17, 64.45 | 65.06 | 6.46 | 67.3% | 1,400 | 1,326 |
| Final | 64 | 76.05, 74.55, 75.29 | **75.29** | 5.41 | 78.4% | 1,358 | 1,329 |
| Final | 128 | 78.45, 73.81, 73.45 | 75.17 | 5.40 | 75.8% | 1,693 | 1,326 |
| Final | 192 | 75.10, 73.45, 73.09 | 73.87 | 5.33 | 73.7% | 1,969 | 1,319 |

I ruled out the all-slow set and higher game-thread counts for this workload. Larger batches cost memory and did not improve sustained throughput in the sweep. With the copy change at the 5% cutoff and less than 4% separating the whole thread sweep, I stopped there. I did not try changes to CUDA synchronization, inference worker count, the hash function, candidate representation, compiler flags or PGO.

## Correctness

Before editing, after the encoder change and after the in-place change I ran the following checks. The original executable supplied the reference files. Each version passed.

```sh
make build/duel build/test_duel
build/duel selfplay --games 12 --seed 5000001 --threads 1 --gpu 0 --limit 300 \
  --weights data/duel_aux_test/start.w --noise 1 --random 0.01 --keep 0.2 \
  --any-corp 0.1 --out /tmp/duel_speed/copy.bin
build/test_duel 100 1
build/duel test --games 12 --weights data/duel_aux_test/start.w
node tests/test_duel_page.js data/duel_pilot/w3.bin 21 2
```

- `cmp` matched both CPU files byte for byte at each stage, 284 saved positions from 1,449 decisions. SHA-256 hashes for the main and auxiliary files respectively were `df65a121c526df9daea3e9a4e0380b27b185fbb16cc48672559472c3489c3eab` and `590505b24c1dde15aa14660a8a2eb565d30feee490e326db1306e70924799df4`.
- The rules test checked 163 cards against solo and 28,325 random steps over 100 games. The engine test covered 1,254 positions, 2,508 opponent-hand swaps and 21 dropped turns. All 1,613 inputs remained present. The largest reported GPU versus CPU score difference stayed at 0.085 points.
- The Node adviser test completed 255 and 352 steps with scores of 111–49 and 132–67, including 43 draft picks in game two. It used its own engine and the test's browser stand-in.
- The engine test now also checks ordered GPU differences against subtraction of full rows. A separate instrumented build compared the first change with the original input routine for every GPU request over 64 self-play games at limit 1,000. All 3,125,572 rows agreed on indices, order and fp16 values. No rounding change was retained. Multithreaded GPU games still vary with batching and completion order.
- A second single-threaded CPU check used eight games, seed 5100001, `data/duel_pilot/w3.bin`, `--limit 1000 --lambda 0.95 --keep 1`, and the same exploration options. Both files again matched the original in both builds, including all 1,061 decisions.

## Long-run check

The final self-play job used the benchmark arguments with `--games 27000 --threads 64` and CPUs `0,2,4,6,8,10,12,16`. It exited successfully after 343.786 seconds, split evenly between the two modes. No crashes, hangs or games stopped at the generation limit. The GPU scored 1,288,061,243 positions in batches averaging 2,705. Mean CPU use was 5.54 cores, mean GPU utilization 81.6%, and peak device memory 1,292 MiB.

Process RSS grew from 1,321 MiB at 10 seconds to 1,453 at 120, 1,592 at 240 and 1,671 at 300, peaking at 1,734 MiB. The engine buffers the output until the end. Growth of roughly 413 MiB is consistent with 377 MiB of serialized data plus allocation overhead. No accelerating growth was apparent. A single run cannot exclude a small leak.

I checked both file lengths and headers, monotone row offsets, valid feature indices, finite targets and records for all 27,000 games. The files contain 666,312 saved rows and 83,390,531 sparse entries. The main file was 339.1 MiB and the auxiliary file 37.6 MiB.
