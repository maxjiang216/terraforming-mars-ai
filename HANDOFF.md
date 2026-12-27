# Handoff (2026-12-26, night)

## Goal
Solo Terraforming Mars, "ideal luck": player picks all randomness, game must stay a legal
possible game. Minimise the generation Mars is terraformed; tiebreak VP, then M€ left after the last production. Any corporation
(no Beginner). Engine in C++. User checks card data against their phone app.

User decisions: rulebook over the reference implementation; loose reading for tiles that
cannot be placed (strict version if a best line exploits it); VP can be rough for now; keep plants
and heat separate in bounds. **Full-width (30000) searches only overnight or when the user takes a
break**; narrow ones (up to width 4000) while they work, and nothing heavy beside a wide run (15 GB RAM).

The user wants cards tried as complements to good things, not forced alone; steel and titanium used whenever possible
(play matching cards after the metal arrives). The user approved
retraining the net (2026-12-26): new files, keep `data/w40.bin`.

## Real solo game (user, 2026-12-26): strongest agent on random deals, later for advice
Rules agreed: 14 generations always played, 2 random corporations and 10 cards chosen together, random neutral tiles, no Prelude.
Goal: points if won, 0 if lost (changed by the user, see below). No branching over luck: the net scores positions before cards are turned up.
What the neutral tiles say about the deck is ignored.
**The user wants to see results before any long run.**

**Start here (state at handoff, 2026-12-26, night).** The user is playing an example game on the advisor page and will report issues and interesting things,
in chat or with "Flag this advice" (`web/flags.jsonl`; replay one by sending its `game` line to `build/advise advise --weights NET --missing 0.003`).
Work through those first. The 8-hour training run was offered and **not** approved: do not start it without a yes. Codex has finished; its files may be edited again.
The page is running (`run-exp mars-advisor ...`, newest one in `runs`) with w5. Nothing of this section is committed.
**Found from the user's game (2026-12-26, later):**
- *Building Industries bought, sold a generation later.* Purchases were judged by the net alone, with no search. Now `--buy K` (`src/solo.cpp`) searches the turn after each of the K best sets
  (user's idea too; 16 = every set of four cards). 2000 fixed deals, w5, `--full 30000`: **70.75% with `--buy 0`, 79.0% with `--buy 8`**; **79.80% with `--buy 16`**. Those runs predate the rule
  that drops a set when the plan sells one of its cards before anything new is known (`sells_any`). About 15 times the CPU per game (CPU eval, 2.7 s against 0.17 s in the search). Off by default: **self-play and training do not use it yet**.
- *Greenery not placed (first line of `web/flags.jsonl`).* The net guessed 47% for power plant and 44 to 47% for the greenery plans; played out 1500 times each: Comet + greenery 76.5%, greenery 69.5%, power plant 65.9%.
  The page now plays every plan and set out on shuffled decks for 4 s (`test GAMES ` before the game, `kSeconds` in `src/advisor.hpp`; at least 20 decks) and ranks by that. Steps within a plan reuse its result (`followed()` in `web/app.js`), undo is cached, and a question overtaken by a newer one is dropped. Play-outs use the net with quick search and `--buy 0`.
- **New goal (user, 2026-12-26): points if won, 0 if lost**, instead of win first and points only once Mars is terraformed (that gave points no worth until then, and a jump for finishing early).
  `--vp 1 --missing 0.2` in `src/solo.cpp`. 2000 fixed deals, w5, `--buy 0`: 70.8% wins either way, VP when won 69.0 to 71.6, mean score 48.9 to 50.7 (+1.8 +- 0.5); small weights (0.0005 to 0.004) gain 0.5 to 1.2.
  Together with `--buy 8`: `runs/vp-buy.log`. The page uses it. `train/solo.py` does not yet: it needs `--vp`, `--buy`, and noise and missing-step price on the new scale (about 70 times larger).
- Open, second line of `web/flags.jsonl`: the page should say when a card is paid with steel or titanium.
- Offered to the user, not yet approved: a rule never to pass with a greenery (or 8 heat for a temperature step) available unless a hand card needs the plants or low oxygen; measure on the 2000 fixed deals.
- `tools/card_fate.py GAMES [show options]`: share of bought cards played or sold. `--buy 0`: 19% sold at once.
- Ideas, not tested: play-out results as training targets; games without cards mixed into training (user asked; the warm net came from the ideal-luck card games, there is no net for play without cards).

Found by the user so far, both fixed: no choice of bonus for Imported Hydrogen; the card box lost focus after each letter during a reveal (two boxes with one id; needs a page reload).
- `src/deal.*` the game on a real deck (wraps the card engine; also all points and extra microbes/animals), `src/solo.cpp` self-play, eval, show, count,
  `train/solo.py` the loop, `train/solo_net.py` the net (win, missing steps, VP, M€), `tests/test_deal.cpp`. Commands: `NOTES.md`.
- Trial, 10 rounds of 15,000 games without search, one run each, 5 to 6 minutes: from scratch 15.1%, warm start from `data/alpha_net.bin` 24.7% (4000 fixed deals).
- Same nets with search within the generation (`--width 30`), 2000 other deals: 52.1% and 57.2% (+- 1.1). Width 1000 gives 57.2% against 54.8% at 30 (scratch net, 600 deals, within noise).
- Simplification left: tiles go to the top-ranked space.
- **Full search** (user's idea; `--full L` in `src/solo.cpp`): every position up to the next draw or the end of the generation, transpositions merged,
  dominated ones dropped (same cards and board, at least as much of everything; for Helion heat, and M€ + heat). Over L positions it falls back on `--width`.
  About 15 searches, 23,500 positions and 11,800 scored end points per game; 0.4 searches per game over 30,000. Sizes per generation: `build/solo count`.
  `build/solo check` compares with brute force: of 5.7 million end points 248 not covered; those looked at differ by 1 metal against 2 or 3 M€, or 1 M€ (how a payment is split).
  With the present net it wins as often as width 30 (57.2% and 57.2%): the net is the limit, not the search.
- **Advisor page** (user, 2026-12-26: to look for holes in the play): `run-exp mars-advisor python3 web/server.py`, then http://127.0.0.1:8765. `web/` is the page,
  `src/advisor.hpp` the engine side (whole game as a list of events, so undo is dropping the last). Takes the newest net of `data/solo_full`. Positions flagged by the user, with notes:
  `web/flags.jsonl`: **read it**. Tested in Node with a stub page, never seen in a browser. Clicking a plan plays tiles on the engine's top-ranked space; the user can move them.
  `make build/advise` after engine changes, then restart the page.
- **Choice of target** (user, 2026-12-26): Imported Hydrogen, Large Convoy, Local Heat Trapping, Imported Nitrogen, Ammonia Asteroid, Eos Chasma, CEO's Favorite Project and the
  two fungi now offer every choice as its own (negative) move, `choosers()` in `deal.cpp`; before, a fixed rule chose. Nets w1 to w5 were trained before this; w5 scores the same with it
  (70.65%). Tile placement is still fixed.
- `solo check` exits 1 on larger samples (710 of 11.3 million end points, seeds 900050000+): those looked at are splits between metal and a few M€; none involve the new choices, and the old rules give the same misses.
- **Codex's optimisation** (`SOLO_SEARCH_PERFORMANCE.md`, with the overnight command): self-play about 141 games/s against 95, half the memory, same wins on the 2000 fixed deals.
- **GPU** (`build/solo_gpu --gpu 1 --threads 96`, `src/gpu_value.cpp`), before that optimisation: about 120 games/s with full search, start-up included; hidden 512 about 94, 1024 about 73 (GPU about half used).
- **20 minutes of training with full search** (`data/solo_full`, w1 to w5): 58.6% before, then 63.5, 68.1, 68.6, 69.5, **70.7%** (+- 1.0, 2000 fixed deals, full search).
  Win loss on held-out games 0.31 against 0.26 on training games: still some memorising. Best net: `data/solo_full/w5.bin`.
- Next, **ask the user first**: a longer run (command in `SOLO_SEARCH_PERFORMANCE.md`; uses `build/solo_gpu`, which has the free choices), wider net (512), tile placement choices, flagged positions.

## Current direction (user, 2026-12-26): win solo whatever the luck, with a simple plan, using Prelude corporations and no cards
**Goal**: a relatively simple strategy that wins by gen 14 no matter the luck. Without cards the only luck in play is the neutral setup (and which
corporation is dealt). Robinson Industries interests the user most. Only the corporations are used, no Prelude cards: the rulebook allows that,
and the limit is 12 generations only with Prelude cards. Valley Trust is left out (its first action needs Prelude cards).
Start values and abilities were checked against the open-source code, not yet in the user's app.

| Corp (number) | Bound | Found |
|---|---|---|
| Cheung Shing MARS (12) | 15 | 16 |
| Point Luna (13) | 17 | 18 |
| Robinson Industries (14) | **14 not ruled out** (slack 2) | **15** |
| Vitor (15) | 16 | 17 |

- Games: `lines/cardless/prelude/`, from `build/solve 2000 2 <corp>`, all audited. They use the one favourable neutral setup (costs 0, 2, 1, 3).
  The bounds ignore neutral tiles, so they hold for every setup. Tested, not proved, like the others.
- `Corp::All` and `Action::All` include the new corporations and Robinson's six `raise-*` moves; they come after `Count` on purpose, since saved nets
  and card move numbers depend on `Count`. The card engine does not know their abilities: without cards only.
- `State::unmi_used` also marks Robinson's action as used.
- `build/raises 14 0 9 6 1`: Robinson's table over all schedules of raises, 82 s, about 2 GB. The rule in it is slightly generous. Equal to the best of all
  97 and 377 schedules for targets 4 and 5. Given schedules: `build/raises 14 0 4 6 1 hhpmddhhpmddh` (slack -10). Slack 2 means open, not possible.
- **Trap**: `Need` built the usual way does not know Robinson's action, so `build/exact`, `test_need` and `test_need_lines` are wrong for corporation 14.

Next:
1. Make `best_schedule_slack` report the schedules with slack 0 or more (only -10 found by hand so far), and tighten it, e.g. energy one generation later, the real
   lowest-production rule. If it drops below 0, gen 14 is ruled out for Robinson.
2. If not: forward search for a gen 14 win with those schedules fixed (table per schedule, as `Need::raises`).
3. With a win: check it on every neutral setup (`layouts()` in `src/exact_search.hpp`), then simplify it to rules for playing by hand.
4. Without one: a gen 15 plan plus a few cards; that needs testing on many random deals.

## State
**`alpha-gpu` has finished** (round 30 of 30, log `runs/alpha-gpu-3.log`): mean gen 4.92 at width 4000, the same as round 25, so it was flattening.
The user runs the real solo mode on the night of 2026-12-26; the full-width run waits for another night (not both: memory).
Next training run: do the steps under "Before the next run" and the time classes ("Next", 3), add the five new records to the pool and the opening
Earth Catapult gen 1, Quantum Extractor gen 2, Anti-Gravity gen 3 to `make_jobs` (needs `--loose 1`: the strict mode only allows a card as the next move).

Another chat works on the cardless solver at the same time (`need.hpp`, `exact*`, `layout_search.cpp`, `run_ecoline14.sh`, `lean/`, their tests) and shares
this folder and branch (`main`); do not edit or commit its files, or stop its jobs (`curve*`, `exact`). Its jobs can take most of the CPU and memory: each
step of our loop waits for 4.5 to 6 GB free. No remote: commits exist only on this machine.
In git since this handoff: the pool and seed after round 30 (`data/alpha_pool.txt`, `alpha_seed.txt`), the net of round 30 converted for the freed setup cards (`data/alpha_net30.bin`) and of round 15 (`data/alpha_net.bin`), `data/w40.bin`, `cards.html`,
our saved games, `viewer/`. The live files are in `data/alpha` (ignored). Left out: the PDFs, `IMG_5821.webp`.

## The training run
Beam search and training in turn (Gumbeldore recipe; no MCTS, in spite of the names). `train/alpha.py` is the loop, `train/alpha_net.py` the net,
`src/az.cpp` the search (modes `import`, `search`, `export`, `lines`), `src/gpu_net.cpp` the net on the GPU. Numbers and dates: end of `NOTES.md`.
- Each round: 960 beams of width 300 with varied openings, aims, weights and bonus cards; the best 150 games per corporation train the policy (each also in
  another legal order). Finishing time (48 classes) and VP learn from positions sampled in the beams, labelled by a width 20 beam from there.
- Ranking: old heuristic + 3 x log-probability - `mu` x predicted finishing time (mean of the best quarter). `mu` 100 is best so far.
- Aim (user's idea): one generation below the corporation's best, since round 13.
- Speed: about 180 s search per round. The GPU takes the net (fused fp16 batches); what is left on the CPU is game rules and beam bookkeeping.

Mean gen at width 4000, nothing forced, `mu` 100 (old net 7.92, with its best opening 7.50): round 5 **6.00**, round 10 **5.33**, round 15 **5.17**,
round 20 **5.08**, round 25 **4.92**: still falling.
Differences of about 0.2 may be noise.

In `src/az.cpp` since the run started, **not in its binary** (`build/alpha_gpu_run`): UNMI's TR raise is always made last and passes at once, saved
games are reordered the same way for training (`raise_last`), and ties on VP go to M€ left. The raise rule can lose a rounding case: `pay()` overpays with metal
only when money is short, so 2 of 150 UNMI pool games cannot be reordered; the export leaves them out ("did not replay 2").
Also new (user's choice): **no card is banned for the neutral setup**. Any four unused cards that give the same tiles will do (`spare_for_setup`, `setup_cards`), so
Indentured Workers and Dust Seals can be played; in practice two cards of cost 0 or 1 must stay unused. Trace, audit and viewer name the four cards.
**Before the next run, once the current one has ended**: 1. `cp build/alpha_gpu build/alpha_gpu_run` (rebuild if `src/` changed). 2. Copy `data/alpha` as a backup, then
`.venv/bin/python train/free_setup_cards.py data/alpha`, once: the net always saw both cards as used, and this keeps its answers the same without that.
Without it, width 1000 gives mean gen 5.58 instead of 5.33. Do not mix old search and new export.
Later (user agreed it can wait): vary the setup layout between training searches, 6 layouts tie for best; and search the spaces of our own tiles.

## Next
1. When the run ends: is the mean still falling or flat, and do the pool's games still differ (openings, cards)? Audit the best games
   (`build/alpha lines --games-in FILE --out DIR`, then `build/trace X | python3 tools/check_line.py`), copy them to `lines/alpha_*.txt`, `make viewer`, update the
   artifact (slug `6c7bed62-187c-4c07-9ae1-8d7edc256da7`, only `data.js` changes). The artifact has the games of the table below.
2. If still improving: more rounds (`--iterations 60`). If flat: wider net (GPU time is mostly transfer, so it should cost little; `kHidden` in `src/az.cpp`,
   `HIDDEN` in `train/alpha_net.py`), more variety in the beam, or a full-width run when the user is away.
3. **Do before the next run:** the time classes start at gen 4, and gen 3 games now exist, so they count the same as the best gen 4. Extend `kFirstTime` in `src/az.cpp`
   and `TIMES` in `train/alpha_net.py`; the time head and the old value tables (`vN.bin`) must be shifted or dropped with it.
4. Long-term cards are still undervalued at times: Anti-Gravity Technology forced as first play of gen 2 gave Interplanetary gen 4 in 2 of 6 tries, 0 of 6
   without (small sample). Worth trying as an extra opening in `make_jobs`.
5. `build/polish` on the best games may gain VP.

Also read: AlphaDev has separate value heads for its two goals and reports a large gain (`alphadev.py` in google-deepmind/alphadev is readable pseudocode).

**Undervalued cards (2026-12-26, `runs/holes`)**: every card forced by gen 1, 2 or 3 (`--loose 1`, 20 M€ bonus), then 37 leads at width 1000, 12 corporations, 3 settings, against
the round 30 net unforced (`rank.py`, `rank2.py`). Best: **Earth Catapult gen 1, Quantum Extractor gen 2, Anti-Gravity gen 3**: 0.29 gen faster, 31 of 36 finish, 21 better, 3 worse.
Then Olympus Conference gen 1 or 2 (0.17, 0.14; always finishes). Never-played cards (Inventors' Guild, Sponsors, Greenhouses...) do not help. Averages leave out searches that found no win.
New records from it, audited: Ecoline, Mining Guild, PhoboLog gen 5; Tharsis, ThorGate gen 4 (`lines/alpha_c{1,5,6,7,8}_*`; not yet in the pool, viewer or artifact).

## Later
0. **Gen 3 is possible**: Interplanetary, 85 VP, audited (`lines/alpha_c3_g3_vp85.txt`; 16 such games in the pool after round 26 or so).
   The same question for other corporations, or for gen 2, is on hold until the training searches are done (user, 2026-12-26). Plan: an optimistic model for an exact solver
   (OR-Tools, not installed; ask first): each card yes/no per generation, order within a generation ignored, tiles always fit, exact limits on
   buying, drawing, prices, tags and actions. Infeasible rules gen 3 out; feasible gives a card set to aim the beam at. Check: every saved
   game must be feasible in it. Start with Interplanetary and Teractor. Main weakness: upfront costs before rebates are ignored.
1. **Full-width run, only when the user is leaving or taking a break, no other job running**: `run-exp full train/full.sh`, then `runs wait full`.
   38 jobs on the GPU, one at a time (`train/full.py`): each waits for 6 GB free, a restart skips finished ones, a job counts only once its game passed
   the audit. Program, net and job list are copied to `runs/full_w30000` at the first start. Results: `.venv/bin/python train/full.py --summary`.
   Nothing above width 4000 has been run with it: the first job is the pilot, look at its peak memory. Projection only: 4 to 5 minutes and 1.5 GB plus overhead per job.
   Done from `NO_LUCK_SEARCH_PERFORMANCE.md` (2026-12-26): move history only for survivors, reused activation rows, shared prefixes in `reorder`, candidate
   filter in `legal_moves`, GPU request limits, `--gpu` refused outside `search`. Games are byte-identical to before (111 CPU jobs, 2 GPU jobs up to width 4000).
   Not done: sharded hash tables, parallel work within a beam, `Terms` once per parent, async GPU requests.
2. After any run: audit, `make viewer`, update the artifact (both files). Say "updated", not "published": it is private.
3. Tile placement search that records the chosen space: `spot_value` (`src/game.cpp`) gives 0 for steel and titanium
   bonuses. Changing the ranking alone breaks replay of saved lines.
4. VP (Jovian tags, resources on cards), reshuffles, more orderings that use leftover metal.

## Cards added 2026-12-26
All 208 cards are now in the engine. The 18 new ones have positions 190-207 (`LATE` in `tools/gen_cards.py`): networks index
cards by position, so never reorder. `data/w40.bin` never saw them; `az` detects that and gives their moves a fixed
probability (`--late-prior`, default 0.05), 0 once a net is trained on them. Robotic Workforce is the move
`kPlayAlt + copied card`. Mars University has no effect beyond tags and VP (hand cards are anonymous, so a swap gains
nothing). One card each of cost 1 and 3 must stay unused, for the neutral setup. Nitrite Reducing Bacteria now
starts with its 3 microbes (it had 0). Older saved games with Nitrite, Mohole Area, Artificial Lake,
Industrial Center, Research Outpost or Tharsis cities off Mars may not replay: those were engine bugs, now fixed.
Not done: Robotic Workforce copying Mining Guild's own steel production; animals for greeneries placed after the end.

## Best results with cards (generation), all audited, taken from the pool during rounds 26 to 28
| Gen | Corporations (VP) |
|---|---|
| 3 | Interplanetary (85) |
| 4 | CrediCor (89), Teractor (86), Inventrix (83) |
| 5 | Tharsis (91), ThorGate (91), Helion (90), Saturn (85), UNMI (78) |
| 6 | Mining Guild (94), PhoboLog (94), Ecoline (92) |

The viewer shows only the best game per corporation, with and without cards (user's choice).

Files: `lines/alpha_c<corporation>_g<gen>_vp<vp>.txt`. No bound is known with cards. What follows is from the old net.

Openings at width 4000 against the base search (`python3 train/sci.py runs/pairs`):
- **Media Group gen 1, Earth Catapult gen 2, Optimal Aerobraking gen 3**: 12 of 12 faster, mean -1.33 gen. Best general opening.
- Media Group + Aerobraking both gen 1: 11 faster, 0 slower, -1.00. Media Group alone: -0.50.
- Aerobraking in gen 1 before Technology Demonstration (user's idea, `runs/aero1`): possible for Teractor when Business Contacts
  comes early. Lambda 3: gen 6, 90 VP, the same as with it in gen 2. Lambda 10: gen 7 for both, 94 against 87 VP.
Science route (user's idea): gen 1 Research, Search For Life, Olympus Conference, Quantum Extractor, Mass Converter; gen 2 Lagrange;
gen 3 AI Central; gen 4 Anti-Gravity Technology. One generation slower (`sci_slow`, `train/combos.sh`) suits poorer corporations: Helion, Interplanetary, Inventrix gen 7.

Method: beam search guided by the policy net of the AlphaZero run (`data/w40.bin`, lambda 3 or 10). AlphaZero
alone: gen 9. Ranking by the value net was much worse.

## What we learned about the search
- It undervalues long-term cards. In the 29 saved games of gen 8 or faster, no permanent discount but Earth
  Office, no Advanced Alloys, only 2 of 30 action cards.
- Arctic Algae forced as first play of gen 2: width 4000, 6 corporations faster, none slower
  (`runs/algae2.log`); width 2000, 2 faster, none slower. In gen 1 it is too slow. Score credit for oceans left
  (`--potential 1`) did not help.
- `az beam` options: `--reorder 1` (default; moves a new play earlier when at least as good in everything),
  `--dominance 1` (default; drops positions another beats, `dominates()`), `--force "Card" --force-gen N`.
  Dominance at width 2000: 4 corporations faster, none slower. Oxygen and oceans must be equal; hotter counts only
  with its TR and heat production, no `<=` card lost, not across 0 C, not for UNMI.
- `wide-order` (width 30000) was killed, out of memory, because tests ran beside it; its 4 results matched the
  earlier ones. `build/az` was then given bounded memory (keeps 4x width while expanding); on Teractor,
  width 3000: 143 MB against 243 MB, same gen 8, VP 78 against 82 (one run, so results are not identical).
- `build/polish in out`: best order of the same plays per generation. Reordering changes which card a draw brings
  (we choose the deck), so it cannot be used for a given, fixed deck.

## Without cards
| Corp | Bound | Found |
|---|---|---|
| CrediCor | 15 | 15 (matches bound) |
| ThorGate | 15 | 15 (matches bound) |
| Ecoline | 14 | 15 (**14 open**, start slack 10) |
| Tharsis | 15 | 16 |
| Teractor | 16 | 16 (matches bound) |
| Helion | 15 with raised limits (13 in the repo) | 15 (14 ruled out, short by 4 M€; tested, limits not in the repo yet) |
| UNMI | 15 | 16 (14 ruled out by the table, short by 24 M€) |

Others, bound / found: Inventrix, Saturn 16 / 17; Interplanetary, Mining Guild 17 / 18; PhoboLog 18 / 19.
Solo deadline is gen 14: only Ecoline is still open.

**Next here (paused, the user moved on to the Prelude corporations):**
1. `run-exp ecoline14 ./run_ecoline14.sh`, **only when the user leaves**: one gen 14 search for each of the 220 final ocean layouts. Not started.
   At most 9-10 hours expected, up to 6.5 GB, 16 threads: not beside a training run. Memory at width 100,000 is untested. See `NOTES.md` for what to check.
2. If every layout runs dry: cities (`-DCITIES=3`, a larger table), more than 1 power plant (`E`), other neutral setups. Only then is gen 14 ruled out.
3. Helion: in the `Need` constructor of `src/need.hpp` raise `kPower` 9 to 14 and `kHeats` 32 to 64 (2.5 GB instead of 0.9 for gen 14).

- **Helion**: past 31 heat the table paid for a temperature step and 8 M€ as well, and power plants past the cap paid all their heat at once.
  Slack at gen 14 with (plants, heat tracked): (9, 31) 20, (14, 31) 15, (9, 47) 9, (14, 63) **-4**. Checks at (14, 63): known gen 15 game never negative,
  84,864 positions of random games 0 bad, 110,478 endgames 0 wrong. Measured before the joint tile money below, which can only lower the slack.
- **Joint tile money** (user's idea, in `need.hpp`): `Tiles::money[w][k]`, the most w oceans and k land tiles can pay together; a tile pays the increase.
  Ecoline's slack 14 to 10; no other bound that was run again changed. All saved games, 440,231 random positions and 70,716 endgames clean. Not covered by the Lean proofs (`limits_valid` is about separate limits).
- **Plant/money curve** (user's idea): the same per number of plants collected, with that number in the state. 10 to 7 (exact value between 7 and 13). The curve agrees with a second method on all 11,520 entries.
  Not letting oceans pay for older greeneries: only about 1 more, not worth it.
- **`src/layout_search.cpp`**: fixes the final nine oceans, uses the curve for that layout, and credits a position only with what the free spaces can still pay (`owed`).
  Every cut is safe within its limits: no cities, at most 1 power plant, usual neutral setup. "RAN DRY (nothing cut)" is an answer; `FEW` above 0 is for finding wins only.
  Modes `find` (depth first), `beam` (by generation; `RANKS`: 0 slack, 1 time-aware as in `az.cpp`, 2 both, 3 as in `main.cpp`), `replay`, `check`.
- Results: gen 15 control found at width 400 by all four rankings in seconds (`lines/cardless/deadline/1_gen15_nocity_*.txt`). Gen 14: nothing on the 28 layouts with
  slack 4 to 7 (best one at width 4000, the others 1000, choices cut). Three low-slack layouts tried ran dry in seconds. 139 of 220 layouts have negative slack in a cut-down table; the script checks all again.
- Memory: a Helion or UNMI table for gen 14 takes about 0.9 GB. Put `ulimit -v` around searches and tests: one test used 8 GB and was killed.

- `src/need.hpp`: backward DP, least money needed per position (flat arrays). Slack = money - need; negative
  slack is a proof of failure. Caps on power plants and cities matter a lot: too low is valid but weak.
- `src/exact_search.hpp`, `build/exact corp T width threads alpha seconds layouts out spaces early`: forward search with
  slack and dominance pruning. `layouts 2` covers every neutral setup. `spaces` above 0 is quick mode, for finding wins only
  (few spaces per tile, 20,000 positions per expansion). The first line printed is the start slack, so width 1 gives a bound.
- Helion: the DP tracks up to 31 heat, since heat is money. UNMI: it counts skipped TR actions (up to 3) and ignores that TR must rise
  first; its table is for one target generation only, so `test_need` is a weak check for it. Both: 3 cities at most in the table; positions
  with more have no valid slack (`covers`), but the bound from the start holds, as further cities are paid generously.
- **Proofs**: `lean/Mars.lean` (`make lean`, about 30 s, no mathlib). Map and corporation are parameters. Proved: dominance,
  selling cards at once, power plants last, a more generous board never loses a win (so the DP's board without geometry
  is a valid relaxation, given its limits), heat and plants at once on that board (not Helion, UNMI), and that a
  table checked move by move is a valid bound (`local_check`).
  `lean/Tharsis.lean`: the tile limits hold on the real map, in any order and under any further placing rules
  (`limits_valid`). `lean/Board.lean` is generated from the engine's board by `tools/lean_board.cpp`.
- **Not proved yet**, so the bounds above are tested, not proved: that the C++ table
  passes the local check; the shortcut in `need.hpp` past the caps (12 power plants, 7 cities, Tharsis 14; Helion and UNMI 9 and 3): further ones pay all future value at once.
  For CrediCor, Ecoline, Tharsis, Teractor and ThorGate, forbidding them instead changes no bound, only ThorGate wants more than 9 plants; not tried for Helion and UNMI;
  the DP rules for Helion and UNMI;
  in `exact_search.hpp` converting heat at once on the real map, `layouts 2`, and merging by 64-bit hash.
- Tests: `build/test_need`, `build/test_need_lines <lines>`, `build/test_exact corp seed seconds` (against brute force).
  Last run: about 120,000 endgames for Helion, UNMI and Ecoline, 0 wrong. The proof work left (caps, table checker) is on hold, the user chose Helion and UNMI first.
- New games: `lines/cardless/deadline/`, certificates `certificates/cardless_{0,1,8}_gen15.txt`.
- Ecoline 14: quick mode at width 12000 (spaces 4, alpha 0.2, 0.5, 0.8) found nothing; best slack 12 at gen 13.

## Tools
- `make test` (unit, property, cards in 8 parallel parts, tags and dominance, card tiles); about 1 min, all ok on the final engine.
- Audit: `build/trace <line> | python3 tools/check_line.py` (own rules, map, card effects, tags, counters, fixed deck). Covers all
  208 cards; 200 of 200 random games agree with the engine. Unexplained: `beam_11_w4000_policy3_late_EarthCatapult_g2.txt`, VP 82 against 81.
- Viewer: `make viewer`, `viewer/index.html` and `viewer/data.js`; private artifact https://claude.ai/artifact/EPyQaZZei8K4PEihdT8AMc.
  Three columns on one screen (map, state, move list), icons, only played cards listed. The user dislikes scrolling and things
  that jump or disappear. Tested only in a Node stub, never seen in a browser (none may be installed for this).
- `src/`: `board`, `game` (cardless rules), `cardgame` (cards), `cards_data.cpp` (generated from `cards.html`),
  `az.cpp` (selfplay, imitate, beam), `bound.cpp`, `main.cpp`. `NOTES.md`: run log. 

## Known gaps
- "1 VP per Jovian tag" not scored; reshuffles not modelled; card tiles go to the top-ranked
  spot only; some special-tile restrictions loose.
- Kelp Farming confirmed in the app. Other cards were compared with `cards.html` only.
