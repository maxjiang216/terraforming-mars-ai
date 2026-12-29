# Task: make training for 3 to 5 players faster

Terraforming Mars AI. A net learns by self-play. Find out where the time goes when training for 3 to 5 players, make it faster, and prove that play has not changed. The aim is more training per hour on this one laptop.

Read first: `DUEL_SPEED.md` (your earlier work on two players, with method and results) and `DUEL.md` (the rest of the project; the section "Three to five players" and the top).

## Protect the machine: this comes first

The laptop went down today while several heavy jobs ran at once, probably from lack of memory. It has an i7-12700H (20 threads), **16 GB RAM with 2 GB swap**, and an RTX 3060 Laptop with **6 GB**. The user works on it.

- One heavy job at a time. Never run builds, benchmarks, profiles or tests side by side.
- Look at `free -m` before each heavy job. Do not start with less than 6 GB available.
- Give every heavy job a limit: `systemd-run --user --scope -p MemoryMax=5G -p MemorySwapMax=0 nice -n 10 taskset -c 0,2,4,6,8,10,12,16 ...`
- Watch CPU and GPU temperature. Stop and let it cool if the CPU stays above 95 °C.
- Benchmarks of about a minute. No training run and nothing over 10 minutes without asking the user.
- Do not install or build a browser, and leave the `ig` content blocking on this machine alone (`/etc/ig/agent-rules.md`).
- Do not stop programs you did not start. Do not delete anything in `data/`.

## How it works now

- `build/table` is the engine for up to 5 players: the same source as `build/duel` (2 players), built with `-DSEATS=5`. Rules in `src/duel.cpp`, `src/duel.hpp`; inputs, search and self-play in `src/duel_play.cpp`; the net on the GPU in `src/duel_net.cpp`.
- For each turn the search lists all turns of one or two actions with every tile space, drops dominated ones, and the net scores the rest. No tree, no sampling. `--limit 1000` caps the positions a turn.
- The net: 3469 inputs (1613 with two players, one block for each opponent), 512, 512. One full position goes to the GPU, the rest as differences from it.
- `train/duel.py` runs rounds: self-play, training (`train/duel_net.py`), test matches.

Time of the last pilot round (36,000 games of 2 to 5 players, `runs/table-pilot.log`):

| part | seconds | share |
|---|---:|---:|
| self-play | 729 | 76% |
| test matches | 217 | 23% |
| training, 2.85 million positions | 12 | 1% |

That is about 49 games a second. The engine has changed since, so measure again: how much metal to pay is now a choice of the search (about 8% slower), and `Chooser::draws_first` is new.

The run to make faster, **not to be started by you**:

```sh
train/duel.py --dir data/NEW --table --fewest 3 --start data/table_pilot/w4.bin data/table_pilot/model.pt \
  --aux 2 --limit 1000 --threads 64 --keep 0.25 --games 36000 --rounds N
```

Benchmark for self-play (choose `--games` so that it takes about a minute, write to a scratch folder):

```sh
build/table selfplay --players 0 --fewest 3 --games 1500 --seed 5100001 --threads 64 --limit 1000 \
  --weights data/table_pilot/w4.bin --noise 1 --random 0.01 --keep 0.25 --any-corp 0.1 --lambda 0.95 --out SCRATCH/a.bin
```

## What to look into

Profile before changing anything, separately for 3, 4 and 5 players. Then follow what the profile says. Ideas, none of them tested:

1. **Work that grows with the seats.** `Duel` holds all 5 seats even with 3 players: copying, comparing and hashing it, `drop_dominated`, and building the input differences may all pay for that.
2. **Inputs of opponents.** Within one turn most of the opponents' blocks do not change. Is any of it still worked out again for each position?
3. **New search steps.** The cost of the metal choices and of `draws_first`, and whether they can reach the same result with less work.
4. **GPU use.** Batch size, waiting between threads, transfer, and whether the GPU or the CPU is the limit. Best `--threads` and CPU set for 5 players, which may differ from two.
5. **Test matches, 23% of a round.** For each number of players both w0 and the previous net are tested. Suggest a cheaper schedule and say how much certainty it costs. A suggestion only: the user decides.
6. **Memory.** RAM of self-play, and how many games fit on the GPU in training. That may limit the games a round before speed does.

Say plainly if something is not worth doing.

## Rules for changes

- **Play must stay the same**: same turns, scores, choices and random draws, same file formats and defaults. A faster way that changes play (a smaller `--limit`, a smaller net, other precision) goes in the report as a suggestion with numbers, not into the code.
- Many changes in the working tree are **not committed**. They are wanted. Do not revert, stash, reformat or commit them. Before you start, copy `build/table` and `src/` to a scratch folder as the baseline.
- Change only what speed needs, in the engine and build files. Keep the two-player build working and not slower: `build/duel` shares the source.
- Keep it readable: short code, no new dependencies.
- Leave the adviser alone (`src/duel_advisor.hpp`, `web/`), but it must still build.

## Proof, for every change you keep

1. The same games as the baseline, byte for byte, for 3, 4 and 5 players and for two. GPU batches vary from run to run, so do this on the CPU: `build/duel_cpu` exists, a `-DSEATS=5` version of it does not yet. Compare the `.aux` files too.
2. `build/test_duel` and `build/test_table GAMES SEED PLAYERS` (3 and 5), then `build/duel test --weights data/duel_2/w27.bin` and `build/table test --weights data/table_pilot/w4.bin`.
3. Speed: baseline and new in turn, at least three times each, laptop warm, same seed. Give games a second, CPU and GPU use, peak RAM and GPU memory. Drop a change that gains less than about 3%, unless it makes the code simpler.

## Report

Write `TABLE_SPEED.md` in the style of `DUEL_SPEED.md`:

- the best command and settings, and total gain for 3, 4 and 5 players
- where the time went before and after
- each change with its own gain, and what was tried and dropped
- how many games fit in a 9-hour run, with memory, for a few numbers of rounds
- suggestions that would change play or the test schedule, for the user to decide
