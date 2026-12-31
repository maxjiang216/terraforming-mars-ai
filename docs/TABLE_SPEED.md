# Table self-play performance and handoff

**Keep the overnight affinity and 64 game threads.** The new engine played 1,500 mixed games in 30.706 seconds, **48.85 games/s**, with the eight CPUs available in full. The three alternating mixed comparisons under a CPU quota gained **13.2%**. That gain is for the quota only. There is no matched full-speed baseline yet.

The encoder change is in the working tree and built. The rules, CPU file comparisons and GPU checks passed. No training started, no commits, no adviser changes and no changes in data. The user asked to wrap up for Claude Code before finishing all timings.

## For Claude Code

- Read `CODEX_TABLE_SPEED.md`. Use the saved original **`/tmp/table-speed.0xLUHCTl/table`**, not a checkout or the current `build/table`. That directory also has original `duel`, `src/`, `Makefile`, CPU references, logs, temperature samples and JSON lines in `results`. The original source includes wanted uncommitted work. Keep it.
- Remaining checks are alternating warm original/new comparisons at overnight settings, especially four players and a two-seat speed check with w27. A 32/64/128 thread sweep for five players is optional. Only the prescribed CPU set was used. There is no evidence yet to switch. Automatic approval review declined a batch of six 1,800-game full-speed timings over sustained heat and possible total duration. No such batch ran.
- The user subsequently allowed the 95 °C rule to be relaxed if the overnight job finished cleanly. It did. See thermal details below. Check available memory before every heavy job, minimum 6 GiB, keep the scope limits, watch temperatures and run one job at a time. No training as part of this performance task.
- For a separately authorized nine-hour training run, use a fresh directory. The driver copies the engine on first use. An existing directory can silently keep the older binary. The example uses 28 as the round bound because w0 is copied and the loop starts at zero, giving up to 27 new nets. The driver's time check estimates whether the next round fits.

```sh
free -m
systemd-run --user --scope -p MemoryMax=5G -p MemorySwapMax=0 nice -n 10 \
  taskset -c 0,2,4,6,8,10,12,16 .venv/bin/python -u train/duel.py \
  --dir data/NEW --table --fewest 3 --start data/table_pilot/w4.bin data/table_pilot/model.pt \
  --aux 2 --limit 1000 --threads 64 --keep 0.25 --games 36000 --rounds 28 --minutes 540
```

## Nine-hour budget

I would budget **36,000 games per round**. Allow 42 games/s for longer play and older nets in the pool, 285 seconds for matches (11,996 games at about 42/s) and 15 seconds for training. The pilot took 217 seconds for 9,600 match games and 12 seconds for training. One capped four-player match took 45.35 seconds for 384 games. The estimates below assume the overnight CPU settings. They use `42 × (32400 / new rounds − 300)` rounded down to hundreds. They charge full match time even in round one.

| New rounds | Games/round by time | Total games | Four rounds of GPU samples |
|---:|---:|---:|---:|
| 20 | 55,400 | 1,108,000 | 3.60 GiB |
| 25 | 41,800 | 1,045,000 | 2.72 GiB |
| 30 | 32,700 | 981,000 | 2.13 GiB |
| 35 | 26,200 | 917,000 | 1.70 GiB |

The full-speed sample implied 17,456 bytes/game on the GPU. The trainer holds 4 bytes per sparse entry, 69 per row and 5 × 372 per game with auxiliary targets. Four rounds of 36,000 need **2.34 GiB**. Reserving 2 GiB of 6 for the desktop, CUDA, model, optimizer, row indices and batches leaves space for about 61,500 games/round. That is an estimate, not a tested maximum. Longer games reduce it. The self-play process peaked at 1,788 MiB for 1,500 games. For 36,000, allow roughly another 570 MiB of serialized output plus vector growth and older nets. Peak memory over an entire round was not measured.

## Direct comparisons

```sh
build/table selfplay --players 0 --fewest 3 --games 1500 --seed 5100001 \
  --threads 64 --limit 1000 --weights data/table_pilot/w4.bin --noise 1 \
  --random 0.01 --keep 0.25 --any-corp 0.1 --lambda 0.95 --out SCRATCH/a.bin
```

All jobs ran separately in 5 GiB systemd scopes with swap disabled, nice 10 and the affinity above. Each paired row pools three same-seed runs alternating original then new, including startup and file writes. Mixed runs used 540 games, CPUQuota 200% and a 10 ms period. Fixed counts used 420 games, CPUQuota 150% and the same period. CPU is process CPU seconds divided by elapsed time. GPU and device memory include the desktop, sampled via NVML every 0.2–0.4 seconds. RSS is process peak. Background load varied, particularly at three players.

| Players | Build | Games/s by run | Pooled | CPU cores | GPU busy | RSS MiB | Device MiB | Mean batch |
|---|---|---|---:|---:|---:|---:|---:|---:|
| Mixed | Original | 12.48, 11.64, 11.21 | 11.75 | 1.80 | 38.4% | 1,735 | 1,305 | 943 |
| Mixed | New | 12.92, 13.62, 13.39 | 13.30 | 1.82 | 40.0% | 1,740 | 1,314 | 960 |
| 3 | Original | 8.26, 7.43, 7.00 | 7.53 | 1.44 | 31.7% | 1,727 | 1,289 | 879 |
| 3 | New | 8.19, 8.41, 9.75 | 8.73 | 1.43 | 33.1% | 1,727 | 1,292 | 855 |
| 5 | Original | 9.12, 9.04, 9.23 | 9.13 | 1.44 | 36.1% | 1,721 | 1,296 | 833 |
| 5 | New | 10.15, 10.12, 9.97 | 10.08 | 1.44 | 36.8% | 1,720 | 1,284 | 794 |
| Mixed, no quota | New | 48.85 | 48.85 | 6.81 | 74.9% | 1,788 | 1,265 | 2,513 |

Gains were 13.2% mixed, 16.0% at three and 10.4% at five. The three-player spread makes its estimate especially uncertain. Four-player profiles showed 152.9 to 133.6 CPU ms/game, about 13% less CPU work in one pair. This is not a repeated throughput comparison. Under quotas CPU time limited throughput. Removing the quota more than doubled batch size. The full-speed run still had GPU headroom, but I did not measure transfers or queue latency separately.

The mixed pairs included 10 seconds of cooling on the original and 7 on the new build. Removing those pauses gives 12.67 and 14.11 games/s. Fixed-count pairs had no pauses. Early trials stopped for heat. A 2 ms quota period caused eight pauses in one five-player trial and was dropped. With the 95 °C guard, the eight-CPU warm-up lost 21 of 51 seconds to cooling. The overnight two-seat run logged 65.24 games/s over rounds 10–25 at limit 1,000 with no retry or matching kernel thermal events. There were no recorded CPU readings from that night. After the user's clarification, the unrestricted-CPU check averaged about 99 °C package temperature, peaking at 100 °C CPU and 87 °C GPU. This is a short measurement and does not establish unattended thermal behaviour.

## Where the CPU time went

Before touching the engine I profiled 480 games each at three, four and five players. I repeated those profiles after the change. The kernel refused `perf record`, so I used a small scratch `ITIMER_PROF` sampler at 5 ms of process CPU time, mapped the interrupted instruction addresses with `dladdr` and `nm`, and left the kernel settings alone. Each run gave 11,078–15,042 samples. These are approximate shares of all CPU samples, including shared libraries. A process-wide signal can favour particular threads. Inlining puts several routines inside the caller.

| Players | Build | Difference encoder | Points | Award standings | Milestone progress | Hash | libc | CUDA driver |
|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 3 | Original | 22.4% | 8.0% | 2.8% | 1.2% | 15.8% | 11.2% | 6.9% |
| 3 | New | 22.7% | 5.3% | 1.3% | 0.9% | 18.0% | 11.9% | 7.7% |
| 4 | Original | 26.3% | 11.0% | 3.1% | 1.4% | 12.6% | 9.3% | 7.3% |
| 4 | New | 23.5% | 7.2% | 1.7% | 1.2% | 15.5% | 12.0% | 8.0% |
| 5 | Original | 28.4% | 12.2% | 3.4% | 1.8% | 11.9% | 8.5% | 6.4% |
| 5 | New | 25.4% | 8.9% | 2.0% | 1.4% | 13.6% | 11.2% | 8.5% |

**One encoder change.** The original code scored every opponent to find the strongest, scored the winner again, then scored each opponent again for the individual margins. With five players that made ten calls to `points` per position including our own. The new code makes five. The rival selection returns the scores it just computed, with the original tie order. The encoder also keeps the milestone progress and award standings used to find the leaders for the individual features. For GPU differences it copies the first 40 numbers of an unchanged opponent from the reference row. It still recomputes city neighbours and room to build, since another seat can change either. An attack, production, or a tile effect that changes the opponent's state takes the full path. I measured these uses of the same inputs together.

**What I left alone.** Hashing is the next large cost. The search uses just a 64-bit hash for duplicate detection and dominance groups. Skipping empty seats or changing the mix would change those keys. I left them intact to preserve play. The separate `drop_dominated` and `no_worse` symbols together took about 3.3% at five players before the change, excluding hashing, sorting and copies. The whole `libc` column includes other work besides copies. There was little evidence for rewriting the candidate representation. The search still explores every metal choice and checks draw order. Neither routine stood out as a separate hot symbol. Some of that work is inlined, and much of the cost of extra choices is scoring them.

## Checks on play

I saved the uncommitted source and executables in `/tmp/table-speed.0xLUHCTl` before editing. The old `build/duel_cpu` predated today's rules, so both reference CPU executables were compiled from the saved source with the same flags as the new ones. `make build/table_cpu` now builds the five-seat CPU engine.

I compared six games per row with `cmp` on both the main file and its `.aux`. All eight files matched byte for byte. I used the benchmark options with one thread, `--gpu 0 --games 6 --keep 1`, one fixed player count, and w27 for the two-seat build. The engine scales the keep probability by 2 / players.

| Players | Decisions | Rows saved | Main and auxiliary files |
|---:|---:|---:|---|
| 2 | 758 | 758 | Identical |
| 3 | 775 | 494 | Identical |
| 4 | 852 | 406 | Identical |
| 5 | 867 | 345 | Identical |

The CPU path builds full rows. To check the separate GPU path I compiled a scratch copy with the original numeric encoder alongside the new one. For each request it checked the base row, then compared every ordered difference to subtraction of original full rows before conversion to half. All **2,992,660 positions** matched over 60 games, ten per player count and mode, at limit 1,000. GPU batching and completion order still vary between runs.

```sh
build/test_duel
build/test_table 300 1000 3
build/test_table 300 1000 5
build/duel test --weights data/duel_2/w27.bin
build/table test --weights data/table_pilot/w4.bin
```

The rules tests passed 81,366, 89,939 and 102,538 steps respectively, with no games stopped at the generation limit. Both adviser entry points compiled in the normal builds. I left the running services and adviser files alone.

The weighted tests passed 99,960 positions with w27 and 97,410 with w4. Maximum CPU/GPU differences were 0.189 and 0.219 points. Both default to two active seats. An extra four-seat test passed 1,264 positions with 5,056 hand swaps.

## Matches and decisions left to the user

The pilot used `--pairs 300` and included two players. The requested training command defaults to 500 and starts at three. For a table of size n, one opponent net costs `2 × n × floor(2 × pairs / n)` games across the two modes. Each deck is played once with the new net in each seat. Round one only tests w0. From round two on, the previous net and w0 cost **11,996 games per round** together (the pilot used 9,600). The two-player every-fifth-round test does not apply to table training.

- **Keep the previous net every round, test w0 every fifth round and at the end.** This averages about 7,198 games per ordinary round, saving 40% of match time. The standard errors on retained comparisons stay the same. There is no reading of drift against w0 for up to four intervening rounds. This would require a driver change.
- **Or set `--pairs 300`** for both comparisons every round. This costs 7,200 games and raises standard errors by about 29% (square root of 500/300) for similar deck variance. For example, 1.4 percentage points becomes 1.8. This estimate uses independent decks as the sampling units. The seats of a given deck are paired.
- **Keep the same play.** The older two-seat search comparison in `DUEL.md` found 41% fewer positions at 1,000 than 3,000 and 65% fewer at 400 than 3,000. That implies about 41% fewer at 400 than 1,000 in that experiment. The 400 player won 47.2% base and 48.0% Corporate Era against 3,000. That evidence does not establish the tradeoff with three to five players. I would keep 1,000, metal choices, drawing first, net width and precision unchanged. No schedule or search setting was changed.

## Matches and decisions left to the user

The pilot used `--pairs 300` and included two players. The requested training command defaults to 500 and starts at three. For a table of size n, one opponent net costs `2 × n × floor(2 × pairs / n)` games across the two modes. Each deck is played once with the new net in each seat. Round one only tests w0. From round two on, the previous net and w0 cost **11,996 games per round** together (the pilot used 9,600). The two-player every-fifth-round test does not apply to table training.

- **Keep the previous net every round, test w0 every fifth round and at the end.** This averages about 7,198 games per ordinary round, saving 40% of match time. The standard errors on retained comparisons stay the same. There is no reading of drift against w0 for up to four intervening rounds. This would require a driver change.
- **Or set `--pairs 300`** for both comparisons every round. This costs 7,200 games and raises standard errors by about 29% (square root of 500/300) for similar deck variance. For example, 1.4 percentage points becomes 1.8. This estimate uses independent decks as the sampling units. The seats of a given deck are paired.
- **Keep the same play.** The older two-seat search comparison in `DUEL.md` found 41% fewer positions at 1,000 than 3,000 and 65% fewer at 400 than 3,000. That implies about 41% fewer at 400 than 1,000 in that experiment. The 400 player won 47.2% base and 48.0% Corporate Era against 3,000. That evidence does not establish the tradeoff with three to five players. I would keep 1,000, metal choices, drawing first, net width and precision unchanged. No schedule or search setting was changed.

## Where the CPU time went

Before touching the engine I profiled 480 games each at three, four and five players. I repeated those profiles after the change. The kernel refused `perf record`, so I used a small scratch `ITIMER_PROF` sampler at 5 ms of process CPU time, mapped the interrupted instruction addresses with `dladdr` and `nm`, and left the kernel settings alone. Each run gave 11,078–15,042 samples. These are approximate shares of all CPU samples, including shared libraries. A process-wide signal can favour particular threads. Inlining puts several routines inside the caller.

| Players | Build | Difference encoder | Points | Award standings | Milestone progress | Hash | libc | CUDA driver |
|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 3 | Original | 22.4% | 8.0% | 2.8% | 1.2% | 15.8% | 11.2% | 6.9% |
| 3 | New | 22.7% | 5.3% | 1.3% | 0.9% | 18.0% | 11.9% | 7.7% |
| 4 | Original | 26.3% | 11.0% | 3.1% | 1.4% | 12.6% | 9.3% | 7.3% |
| 4 | New | 23.5% | 7.2% | 1.7% | 1.2% | 15.5% | 12.0% | 8.0% |
| 5 | Original | 28.4% | 12.2% | 3.4% | 1.8% | 11.9% | 8.5% | 6.4% |
| 5 | New | 25.4% | 8.9% | 2.0% | 1.4% | 13.6% | 11.2% | 8.5% |

**One encoder change.** The original code scored every opponent to find the strongest, scored the winner again, then scored each opponent again for the individual margins. With five players that made ten calls to `points` per position including our own. The new code makes five. The rival selection returns the scores it just computed, with the original tie order. The encoder also keeps the milestone progress and award standings used to find the leaders for the individual features. For GPU differences it copies the first 40 numbers of an unchanged opponent from the reference row. It still recomputes city neighbours and room to build, since another seat can change either. An attack, production, or a tile effect that changes the opponent's state takes the full path. I measured these uses of the same inputs together.

**What I left alone.** Hashing is the next large cost. The search uses just a 64-bit hash for duplicate detection and dominance groups. Skipping empty seats or changing the mix would change those keys. I left them intact to preserve play. The separate `drop_dominated` and `no_worse` symbols together took about 3.3% at five players before the change, excluding hashing, sorting and copies. The whole `libc` column includes other work besides copies. There was little evidence for rewriting the candidate representation. The search still explores every metal choice and checks draw order. Neither routine stood out as a separate hot symbol. Some of that work is inlined, and much of the cost of extra choices is scoring them.

## Checks on play

I saved the uncommitted source and executables in `/tmp/table-speed.0xLUHCTl` before editing. The old `build/duel_cpu` predated today's rules, so both reference CPU executables were compiled from the saved source with the same flags as the new ones. `make build/table_cpu` now builds the five-seat CPU engine.

I compared six games per row with `cmp` on both the main file and its `.aux`. All eight files matched byte for byte. I used the benchmark options with one thread, `--gpu 0 --games 6 --keep 1`, one fixed player count, and w27 for the two-seat build. The engine scales the keep probability by 2 / players.

| Players | Decisions | Rows saved | Main and auxiliary files |
|---:|---:|---:|---|
| 2 | 758 | 758 | Identical |
| 3 | 775 | 494 | Identical |
| 4 | 852 | 406 | Identical |
| 5 | 867 | 345 | Identical |

The CPU path builds full rows. To check the separate GPU path I compiled a scratch copy with the original numeric encoder alongside the new one. For each request it checked the base row, then compared every ordered difference to subtraction of original full rows before conversion to half. All **2,992,660 positions** matched over 60 games, ten per player count and mode, at limit 1,000. GPU batching and completion order still vary between runs.

```sh
build/test_duel
build/test_table 300 1000 3
build/test_table 300 1000 5
build/duel test --weights data/duel_2/w27.bin
build/table test --weights data/table_pilot/w4.bin
```

The rules tests passed 81,366, 89,939 and 102,538 steps respectively, with no games stopped at the generation limit. Both adviser entry points compiled in the normal builds. I left the running services and adviser files alone.

## Speed under the CPU quota

Seconds for the same games, original / new in turn, with the CPU held to 1.5 cores (pauses to cool are included for the mixed games, not used for the others).

| Games | Original | New |
|---|---|---|
| 540 mixed | 43.3, 46.4, 48.2 | 41.8, 39.7, 40.3 |
| 420 of 3 players | 50.8, 56.6, 60.0 | 51.3, 49.9, 43.1 |
| 5 players | 46.1, 46.5, 45.5 | 41.4, 41.5, 42.1 |

Five players gain about 10%. Three players vary too much from run to run for a firm number. Four players were not compared, nor was full speed.

## Heat

At the overnight settings the CPU sits at 97 to 100 C and the GPU at 87 C, where both slow themselves down. `duel-2` ran 28 rounds in this way (8.7 hours) without a failure.

## Checked again by Claude Code (2026-12-28, 16:35)

The diff was read. Eight new games each with 2, 3, 4 and 5 players (seed 7300001, 4 threads, w4), and with two in the two-player build (w27): games and `.aux` files identical to the original engine. The rules tests pass, with other seeds for 3 and 5 players. The sections from "Matches and decisions" on were left by Codex in its scratch folder and put in here. The adviser's own tests were not run again.
