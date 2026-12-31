# No-luck card search at width 30,000

Implementation handoff for Claude · 2026-12-26 · working tree based on `3aae5e7`

## Recommendation for tonight

Use **one GPU process running `search`**, starting with **one search worker**. Get one width-30,000 job through replay and measure its peak before considering a second worker. Implement delayed move-history allocation and activation reuse first. Then speed up legal move generation. Leave the network, beam ranking, pruning, reordering and game rules fixed for the comparison.

The scope is the ideal-luck search in `src/selfplay/az.cpp`. The player chooses the deck, including how to fill anonymous hand slots. Width 30,000 is a heuristic beam limit. It cannot prove a lower bound. The random-deal agent in `solo.cpp` and the cardless solver are separate.

**Evidence** — Temporary prototypes produced identical output on 15 small CPU jobs and one width-4,000 GPU job. At width 4,000 the combined prototype reduced tracked search storage from 350 to 203 MiB and peak process RSS from 1,369 to 1,261 MiB. The isolated move generator used 27% less CPU time. End-to-end speed remains uncertain at 30,000. No search above 4,000 was run. Only this report was added to the project.

## Fix the launcher before tuning

- `train/full.sh` invokes `build/az_full beam` with the legacy `data/w40.bin`, four workers, late prior 0.01, fixed openings and no time-head contribution. There is no `az_full` build target. `train/wide.sh` uses the old model too. An earlier 30,000 run ended with `Killed` in `runs/wide-order.log`. The handoff records concurrent memory pressure.
- `src/selfplay/az.cpp:1322–1367` constructs `GpuNet` only for **search**. Even `build/alpha_gpu beam --gpu 1` silently uses the CPU. The GPU loader requires the newer `-2` format. Add a clear error for unsupported mode/flag combinations.
- Use a fresh, frozen build of `build/alpha_gpu` and a compatible model. The converted round-30 model used here matches `runs/holes/net.bin`, SHA-256 `8d0b8526ce6c985a41e3430cf0671344c77d8d1bd9010e024b178b450a0a6d32`. The original `data/alpha/w30.bin` at inspection began `26305a248117382c`. To reproduce from that specific original, run `.venv/bin/python train/free_setup_cards.py data/alpha/w30.bin "$out/net.bin"` into a fresh directory. Use the verified snapshot directly if available. Keep live training files untouched. Check provenance before converting any other model.
- The round-30 tests in `data/alpha/eval.tsv` support an unforced baseline with target 6, lambda 3, mu 100. At width 1,000 the mean finish was 5.083 with mu 100 and 6.917 with mu 0. At 4,000 it was 4.917 with mu 100. Also try the corporation's best generation minus one as a separate job. That variant found generation 3 for Interplanetary in the logged test. These are historical results with an earlier engine. Do not change time classes or train a new model during this comparison.
- `search` reads **corp width target lambda mu noise seed plan like** from each job row. The plan and bonus columns use zero-based numeric card IDs or `-`. For example, `99:1,66:2,29:3` is Media Group, Earth Catapult, Optimal Aerobraking. Derive IDs with `train/alpha.py:names`. Preserve strict versus `--loose 1` as separate cases. CLI `--width`, `--target`, `--lambda` and `--mu` do not set the main job's values. Use `--per-game 0` to avoid labeling. Pass `--exact-hash 1 --late-prior 0` explicitly. The richer hash still uses 64-bit fingerprints.
- Bypass the training loop for wide runs. `train/alpha.py:126–141` selects ten GPU workers for **any** width over 1,000 and only checks for about 6 GB available. `--threads` in `run_jobs` parallelizes **independent beams**. One job will use one search worker regardless of the setting.

## Measurements

Host was an i7-12700H with 14 cores, 20 hardware threads, 15.3 GiB RAM, 2 GiB swap and a 6 GiB RTX 3060. Other work was active on CPU and GPU, swap was nearly full, and available memory varied by several GiB. Treat the wall times as observations under contention. The test used GCC 13, C++20, O3, native instructions, fast math, LTO, a temporary source snapshot including the working-tree card engine, and the project's GPU object. Timers were added in temporary copies. All GPU rows below used one worker and the same job `3 4000 2 3 100 0 1 - -`.

| Width 4,000 measurement | Original | Memory experiment | Combined prototype |
|---|---:|---:|---:|
| Beam wall seconds | 35.45 | 42.41 | 30.60 |
| Search thread CPU seconds | 26.39 | 27.89 | 26.21 |
| Inside blocking GPU calls, wall seconds | 2.16 | 2.86 | 2.01 |
| Estimated legal move generation, CPU seconds | 3.30 | 3.64 | 2.63 |
| Peak tracked capacity, MiB | 350.1 | 201.6 | 202.6 |
| Process peak RSS, MiB | 1,369 | 1,260 | 1,261 |
| Move-history records | 14,827,017 | 512,588 | 512,588 |
| Generation / VP | 4 / 86 | 4 / 86 | 4 / 86 |

All three games files were byte-identical, SHA-256 `64ef254466b3312bc05d5280f29b2874ac444cbd399446dd003e43bd1f8ae042`. All examined 487,744 parents and 16,238,562 legal children across 138 layers, with 1,384,401 neural evaluations in 451 batches. The original winning line passed `build/trace | python3 tools/check_line.py`. The wall-time difference greatly exceeds the change in search-thread CPU. Do not promise a 14% search speedup.

The memory experiment combined deferred histories, activation slot reuse, a shortcut for `g_growth == 1` and 70% hash occupancy. The combined prototype restored the original 50% occupancy, added the move changes below and skipped prefix reconstruction for trivial or pass-ending lines. It kept the same model and search parameters.

The tracked number samples vector **capacities** after each deeper trim for the layer, deeper, next, roots, two activation arrays, two hash arrays and trail. It excludes reallocations in progress, pruning scratch, missing-row scratch, runtime libraries, CUDA and allocator overhead. RSS came from `/usr/bin/time` and includes process overhead. Do not multiply process RSS by worker count inside one process.

### Where the time went

The original 4,000 search spent 16.91 CPU seconds expanding parents, including an estimated 3.30 generating moves, 1.50 scoring legal moves and 1.60 capping candidate buffers. Reordering took 5.76 seconds, dominance 1.98 and network preparation and handling 1.36. Legal and policy times sampled every 16th parent. The **2.16 seconds waiting on GPU requests** include queueing, transfer, inference and wakeup. Even eliminating those waits entirely would save only 6% of this run's wall time. The CPU is the first target for a single large beam.

At width 1,000 with target 6, CPU and GPU both finished in generation 5, with 81 and 79 VP respectively. Both passed the independent audit. GPU fp16 and batch composition can change rankings. Compare each backend to its own baseline. The CPU memory experiment reproduced the original CPU game byte for byte and reduced tracked capacity from 119.5 to 51.7 MiB.

## Implementation order

### 1. Allocate history only for survivors

In `src/selfplay/az.cpp:726–946`, `Entry` measured 464 bytes and `Game` 432. The inner loop appends an 8-byte trail link for every unique child, including those immediately discarded. UNMI adds one even before deduplication. The vector survives the whole game.

1. Put `int pending_move = -1` in the padding immediately after `int trail`, before the doubles. Update aggregate initializers and check the size on this compiler. While a child is pending, `trail` points to its parent.
2. Apply the move to the game as today. For UNMI apply both raise and pass, keeping the original move ID as the pending move. Hash, filter, rank and cap in the same order. A winning child only needs a link when it **improves** the incumbent by VP and then money.
3. After `trim(deeper, acts_next)`, materialize one link for each survivor **before** `reorder`. After `trim(next, acts)`, do the same for generation survivors before they become roots. For a pending raise, append raise then pass. Reset the pending marker. Preserve the existing rewritten path when reordering succeeds. Never transfer the dominated child's path when copying its rank and log probability.
4. Monitor trail size and capacity. At 4,000, capacity fell from 16,777,216 to 524,288 links, **128 to 4 MiB**. That is the largest reliable saving measured. No garbage collector is needed for the first version.

### 2. Limit activation storage and watch the hash tables

`complete` and `trim` at `src/selfplay/az.cpp:766–811` reuse hidden activations. Preserve that optimization. A row is 256 float32 values, or 1 KiB. Ranking evaluates up to 3W rows, then keeps W. Appending a few missing rows beyond the largest survivor index can double vector capacity.

- Reserve 3W rows in each buffer for timed runs. Mark the surviving `act >= 0` indices in the current layer. Give missing entries free slots in ascending index order, extending only if necessary. Evaluate missing entries in their original order into reusable scratch, then scatter back. Keep the current `acts` and next buffer separate. Handle layers below W, the initial root, and `act = -1` after reorder. The prototype halved combined capacity from 46.9 to 23.4 MiB at W=4,000. At 30,000 the two reserved arrays total 175.8 MiB plus scratch.
- `HashSet` at `src/selfplay/az.cpp:672–694` doubled at 50% occupancy. The two tables reached **130 MiB** together at W=4,000. Growth transiently keeps old and new tables. A single table growing from 2²⁶ to 2²⁷ slots temporarily needs 1.5 GiB. Log counts, capacities, growth time and probe lengths. Keep 50% initially. The 70% experiment halved hash capacity on one small CPU job but saved nothing at 4,000 and can lengthen probes.
- If rehash spikes are limiting, test independent shards selected by high hash bits, with low bits used inside each shard. Grow one shard at a time. Preserve the existing first-seen decision, zero handling and per-generation lifetimes of both `seen` and `seen_next`. Clearing per move, eviction or approximate filters change which children survive.
- `layer`, `deeper` and `next` each retain capacity after shrinking. At 30,000 three 262,144-entry buffers would consume **348 MiB** before reallocation peaks. Reuse scratch vectors and benchmark pre-reserving 8W only where expansion actually reaches it. Next try partitioning lightweight indices or rank records with a stable backing array. Preserve tie behavior and iteration order. The current 8W → 4W cap runs **before** dominance and time ranking. Changing it is a search-quality experiment.

### 3. Reduce legal move work without changing order

`src/game/cardgame.cpp:620–671` visits almost every unused card when a hand slot is available. The prototype prefiltered candidates using `std::bitset<208>` and kept the current exact checks.

- Reserve 2 moves during research and 48 otherwise, or supply a reusable vector. Build read-only masks once from `cards()`. For each of temperature, oxygen and oceans, intersect cards whose minimum is at most current plus slack and maximum at least current minus slack. Use inclusive boundaries and unrestricted sentinel buckets.
- For price, group cards by the presence of Building, Space and Earth tags, eight combinations. Precompute masks per group for printed cost up to each budget. The top bucket must include all higher prices when the budget exceeds the table. Start with money, Helion heat if applicable and the general discount. Add steel value for Building and titanium value for Space, plus each applicable tag discount once. The prototype generously included remaining nonnegative tag discounts in every budget. Preserve `affordable`, `can_play` and `spare_for_setup` as the final authority on payment order, stock costs, alternatives and setup discards. Fall back to the original scan if a new rule invalidates this upper bound.
- Iterate `played | (eligible & ~used)` in ascending order with a hand, otherwise just `played`. Played cards still need copy and blue-action checks, even when their own printed cost is unaffordable. Keep standard moves, options, pass and buy in their existing order.
- For the four tile-related standard actions, the existing legality test calls `apply` on a copy. `src/game/game.cpp:228–275` ranks spaces before checking resources. Share a choice-zero legality helper between `legal_moves` and `is_legal`. Check money including Helion, the ocean cap, or the Ecoline plant threshold first, then test `legal_spaces != 0`. Keep actual placement and rewards in `play`. Leave other actions on their reference path initially. Test against `apply` directly so the two callers cannot agree on the same bug.

**Microbenchmark.** A snapshot of 5,998 lines from the ongoing `runs/holes/screen.txt` contained 4,156 successful games across all corporations. Taking every third pre-move position across those games gave 136,561 positions and 8,702,062 legal moves. Exact ordered vectors matched in all cases. Median thread CPU seconds over four interleaved passes were 1.477 original, 1.169 with masks and reserve, 1.085 with the standard-action check as well. That is 26.6% less time for move generation. These are winning paths, so also compare rejected branches from real beams. At the measured 12.5% share of search CPU, a similar improvement alone would save about **3% overall**.

**End-to-end check.** CPU width 100, target 6, all 12 corporations, plus target 4 and `96:1 96:20` for 3, 9 and 11, lambda 3, mu 100, noise 0, seed 1. All 15 games matched byte for byte. The first pair took 14.47 and 12.30 seconds. An additional single-core run in combined/original/original/combined order took 11.71, 7.32, 4.59 and 8.76 seconds. The order reverses the apparent advantage. Repeat under idle conditions before claiming an overall speedup.

### 4. Next CPU experiments, in order

1. **Reorder** consumed 22% of worker CPU for 1,516 accepted changes in 475,743 surviving deeper entries. In `az.cpp:818–855`, move trivial-line and last-pass exits before prefix reconstruction. Then reuse the common prefix of consecutive paths with the same generation root, invalidating on root change or rewritten path. Preserve the earliest improving insertion test and both `at_least` comparisons. For parallelism, evaluate each survivor independently, collect edits by original index and commit trail updates serially. Never append to the shared trail from parallel workers. Test `--reorder 0` only as an explicitly different search.
2. **Expansion** still dominates. Test computing `Terms` once per parent for siblings, retaining the existing path as an oracle. For strict forced plans resolve the due card before enumerating every legal move. Respect combinations of force, loose plans and research. Avoid unused policy work for a single ordinary legal move only when its normalized prior is guaranteed to be one. Keep the `log(1 + g_floor)` contribution.
3. **Dominance** entered about 49.9 million inner-loop iterations at W=4,000. Replace per-group vector allocations with reusable flat storage if profiling confirms allocation cost. Preserve within-group order, the rank sort, the 200-entry limit and transfer of the prior. Do not disable dominance as a speed default.
4. If RAM prevents concurrent beams, parallelize independent CPU work **within** a beam first. Start with reorder and ordered chunks of legal generation. Avoid a full parent-by-child game matrix. Keep deduplication and the periodic cap in original parent/move order. First arrival from racing threads would change the beam.

## GPU plan and lessons from sibling projects

The current split is sensible. `evaluate_all` in `az.cpp:284–309` sends up to 4,096 positions per synchronous call. `gpu_net.cpp` already has two inference threads, pinned staging, sparse input transfer, fp16 matrix products and fusion up to 8,192 rows. Legal logits are calculated on the CPU. A single worker cannot have a second request outstanding while it waits. The 4,000 run averaged 3,070 rows per batch.

- **Guard the first request.** `GpuNet::run` checks rows only. The queue check at `gpu_net.cpp:81` is conditional on an existing batch. An oversized first request could overrun either 1,048,576-element pinned input array. The maximum observed was 478,491 entries. Validate equal index/value lengths and enforce both limits before enqueueing. Split at row boundaries during packing, rebase indices and preserve output offsets. Include a synthetic dense case. Do this before increasing request size.
- If wait time becomes significant, try two owned request buffers per beam. Pack chunk B while A runs, scatter to the original row offsets, and wait before dependent ranking. The current thread-local request, scratch and stack `Pending` require a lifetime redesign for async use. Compare one versus two streams and log queue depth, wait percentiles, batch sizes, throughput and peak VRAM. Avoid waiting forever for a second worker.
- For this fixture, 102,995,025 sparse pairs cost about 786 MiB host-to-device across the job. Hidden rows and two floats per row cost about 687 MiB back. These are cumulative traffic, not resident memory. Consider transferring fp16 values or retaining hidden rows on device and gathering survivors only if transfer shows up in profiling. Avoid GPU rule generation or a new inference backend before these tests.
- `../big2-ai/src/datagen/az_selfplay.cpp:185–203,531–560` flushes when the target batch is ready or all active slots are waiting. Its `worklog/2026-12-20-generation-performance.md` separates queue, encoding and inference costs. Borrow those measurements. Mars already batches a layer, so Big2's slot count does not transfer.
- `../corintho-ai/pipeline/cpp/corintho_play.cpp:446–464` overlaps independent groups. `backend.cpp:115–161` stages through pinned buffers. Its `worklog/2026-09-20-performance-and-plateau-investigation/2026-09-25-29-gpu-pipeline.md` documents digest checks and memory growth across chunks. Apply those checks to repeated beams in a long-lived process. A network cache is lower priority here because the search already deduplicates children and reuses ranked activations.

## Overnight runbook

### Reproduce the narrow GPU baseline first

Run from the repository root with the verified model snapshot above. This Bash block is for the **current** interface and creates a fresh output directory. It deliberately defaults to 4,000. Rebuild from current sources before copying the binary. If a separate training job is using the build target, build an isolated copy.

```bash
set -euo pipefail
make build/alpha_gpu build/trace
out=$(mktemp -d runs/full-check.XXXXXXXX)
mkdir "$out/lines"
cp build/alpha_gpu "$out/search"
cp runs/holes/net.bin "$out/net.bin"
printf '%s  %s\n' 8d0b8526ce6c985a41e3430cf0671344c77d8d1bd9010e024b178b450a0a6d32 "$out/net.bin" | sha256sum -c -
printf '3 4000 2 3 100 0 1 - -\n' > "$out/jobs"
sha256sum "$out/search" "$out/net.bin" "$out/jobs" > "$out/manifest"
git rev-parse HEAD >> "$out/revision"
/usr/bin/time -v -o "$out/time" "$out/search" search \
  --jobs "$out/jobs" --weights "$out/net.bin" --gpu 1 --threads 1 \
  --exact-hash 1 --late-prior 0 --per-game 0 --games-out "$out/games.part" \
  > "$out/log" 2>&1
grep -E 'GPU: [1-9][0-9]* positions' "$out/log"
awk 'NF < 7 || $1 != 3 || $2 >= 99 || $5 != 0 {bad=1} END {exit (bad || NR != 1)}' "$out/games.part"
"$out/search" lines --games-in "$out/games.part" --out "$out/lines"
files=("$out"/lines/*.txt)
test "${#files[@]}" -eq 1
test -s "${files[0]}"
build/trace "${files[0]}" | python3 tools/check_line.py > "$out/audit"
grep 'RESULT: OK' "$out/audit"
mv "$out/games.part" "$out/games.txt"
touch "$out/done"
cat "$out/time"
```

For this single known-winning fixture the block treats a missing win as a failure. For arbitrary forced openings distinguish a legitimate no-win from an illegal replay. The current `run_jobs` serializes both as generation 99. Add a separate status and check file open, flush and close. `lines` can return success after printing a replay error, and `write_line` does not check the output stream.

### Size and schedule

1. After the narrow check, run **one** width-30,000 pilot when the machine is free. Use the same job with only the width changed. Log per-generation peaks and sample host `MemAvailable`, swap-in/out, process RSS and `nvidia-smi` VRAM. Run a second representative corporation serially, ideally a longer game such as Ecoline or Mining Guild. Avoid other training, wide tests and solvers during the pilots.
2. Multiplying the tracked W=4,000 peaks by 7.5 gives roughly **2.56 GiB original or 1.48 GiB combined per beam**, excluding runtime, transient rehashes and allocator overhead. These are planning estimates, not limits. Growth depends on the number of distinct children in a generation and power-of-two capacity boundaries. At the same branching rate a single unoptimized history could reach about 111 million links, rounded to 1 GiB. An initial budget of **at least 6 GiB available for one pilot** leaves some margin on this machine. Defer if memory is tight or swapping is active. Do not apply the cardless solver's virtual-address limit to CUDA.
3. Measure peak RSS for one and then two concurrent beams only if there is room. As a conservative admission rule, require available RAM before launch to exceed twice the worst single-job process peak plus 2 GiB before the two-worker test. Maintain headroom throughout. Back off if swap activity increases or total audited games/hour fails to improve. Remember that thread-local buffers can persist between jobs. Avoid jumping to four or ten workers.
4. A purely linear projection from 35.45 seconds at 4,000 is **4.4 minutes per job**, about 53 minutes for 12 jobs serially and 2.9 hours for 39. This is one corporation under contention, not a forecast. Recalculate with measured full-width medians, long-tail times and actual concurrency. Prioritize an unforced pass over all 12 corporations, then per-corporation targets, then opening and bonus variants supported by the narrow screen. Keep width fixed when comparing quality. Save every result.
5. Use a manifest keyed by binary/model hashes, full job row and flags. Store one atomic result per job, or persist per-job completion from a long-lived GPU process. In multi-job mode column five is the zero-based job index, and lines arrive in completion order. Retain the mapping when resuming subsets. An interrupted write, failed replay or OOM must never create a done marker. `train/full.sh` currently echoes “done” even after failure, skips by opening name alone and stores lines outside its log directory.
6. **Rank winners by earliest generation, then highest VP, then most money after production.** Save final money from replay in a sidecar. The existing games format omits it and `train/alpha.py:key` uses remaining steps for training selection. Keep that training metric separate from the overnight leaderboard.

### Acceptance checks for Claude

- Keep the original move generator available as a test oracle. Extend `tests/test_cards.cpp` with ordered-vector comparisons, strict/loose plans, alternate actions, zero hand, Helion, Ecoline, UNMI raise followed by pass, setup constraints, special tiles, and states saved from rejected branches. Run the card, tag, tile and real-deal tests separately from the wide run. All 15 small prototype lines passed the independent rules audit.
- Compare complete games and per-layer counts on the same backend with one worker. Check winners that require successful reorder and histories crossing generation boundaries. Audit every proposed record. For changes to GPU math or batching, also compare fixed-batch predictions and aggregate outcomes across all corporations.
- Log jobs per hour, unique children, inference rows, trim counts, hash probes, capacities, process peak, GPU waits and replay failures. Use repeated interleaved trials on an idle host. Keep memory improvements that preserve results. Require repeatable end-to-end throughput gains before adding more complicated speed optimizations.
