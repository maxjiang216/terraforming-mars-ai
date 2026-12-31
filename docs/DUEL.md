# Two players

## START HERE (2026-12-28, 20:45)
State and next steps are as in the 18:45 handoff below. New this evening:
- **Phone game with 5 players, Corporate Era, advised by `data/table_3/w9.bin`** (`data/duel_live/5e665488ac.txt`; we are Interplanetary Cinematics). Last saved in generation 12, the last one, 90 points against 59 for the next. The final result was not entered.
  Page: `run-exp mars-table-advisor-14 python3 web/server.py --table --net data/table_3/w9.bin`, http://127.0.0.1:8768.
- **Fault found, NOT fixed** (fix offered, not answered): `settle()` in `web/duel.js`. If the numbers typed at our turn fit no way the others' moves can have gone, all deductions are dropped and only the numbers typed are set (`have.flatMap`), measured from the first way.
  Seen at events 541 to 553: UNMI's Local Heat Trapping gave 2 animals to Small Animals, but as Ecoline's plant production was typed as 5 (7 expected, no way gives 5), UNMI kept the 4 plants until set by hand. Predators and Ants were lost the same way: without that number the only way that fits has them eat from CrediCor's Herbivores and UNMI's Decomposers.
  Proposed: take the way that agrees with most of the numbers typed, then set what is left. Needs a case in `tests/test_duel_unseen.js`. Why Ecoline's production was off by 2 is not known. The card's own rule in the engine is right.
- **Win rate by corporation**, w7 to w9 each against the net before, from the match lines of `runs/table-3-2.log` and `runs/table-3-more.log` (deals partly repeated, corporations chosen by the net), 3 / 4 / 5 players, Corporate Era: Tharsis 69 / 65 / 66%, Mining Guild 45 / 27 / 15, Ecoline 38 / 29 / 15, Interplanetary Cinematics 31 / 25 / 16, CrediCor 29 / 16 / 14, Helion 26 / 13 / 15; the others below. Base: Tharsis 58 / 61 / 65%, CrediCor 36 / 24 / 15, Ecoline 38 / 21 / 12.

## Handoff at 18:45 (2026-12-28)
- **`table-3` DONE, 9 rounds, no failures**: 3 to 5 players from table_pilot/w4 (= w0 there), `data/table_3`, 36,000 games a round, `--pairs 300`, about 14 minutes a round (53 games/s). Best net so far for 3 to 5: `data/table_3/w9.bin`. To go on: the command in `data/table_3/more.sh` with new minutes. Logs `runs/table-3-2.log`, `runs/table-3-more.log`.
  One seat with the new net against w0 in all others, 600 games each, base / Corporate Era, +- 1.2 to 1.9:

  | players | even | w2 | w4 | w6 | w7 | w8 | w9 | w9 against w8 |
  |---|---|---|---|---|---|---|---|---|
  | 3 | 33.3% | 39 / 35 | 39 / 42 | 44 / 42 | 45 / 43 | 45 / 46 | **43 / 46** | 37 / 36 |
  | 4 | 25% | 30 / 31 | 32 / 33 | 35 / 40 | 39 / 41 | 36 / 39 | **37 / 43** | 27 / 27 |
  | 5 | 20% | 23 / 22 | 25 / 27 | 25 / 32 | 31 / 31 | 28 / 32 | **28 / 33** | 20 / 23 |

  Mean of the six against w0 (even 26.1): w4 33.0, w5 35.7, w6 36.3, w7 38.2, w8 37.8, w9 38.3. Slowing down, but w9 still beats w8 (mean 28.2). Two players not tested: keep `data/duel_2/w27.bin` there. Tharsis Republic still wins 57 to 82% of its games.
- Codex is done: `TABLE_SPEED.md`, 13% faster under a CPU quota, play unchanged (checked again here).
- **Everything is committed** on `duel` (not pushed), except the user's two PDFs and `IMG_5821.webp`, left out on purpose. Nothing is running, the adviser pages are off.
- Adviser tests after Codex's change: `test_duel_unseen.js` and `test_duel_page.js` (2 and 4 players) pass. `test_duel_advisor.py` on two new games each: with 2 and 3 players every position and view is the same, 1 to 4 choices of about 250 differ (cause not looked into); 5 players, 300 of 300 the same. With `LATER=1` one of the 5-player recordings (seed 910000005, `--limit 30000 --sets 16`) stops: the M€ and heat of a Helion opponent differ by 3 after Giant Ice Asteroid. The test never enters `heatpaid`, which the page asks for, so probably the test's gap; not proven. The engine from before Codex's change gives exactly the same on these recordings.

**Next**
1. Proposed, NOT approved: does dealing more corporations at random help (`--any-corp`, now 0.1, fixed in `train/duel.py`: needs an option)? Two runs of about 4 rounds from `data/table_3/w9.bin` and `model9.pt`, with and without, then matches between them; about 2 hours, laptop hot (CPU 100 C, GPU 87 C), so best while the user is away. If it does not help, go on with plain training from w9.
2. Untested idea: inputs that say what the unused actions could bring right now (see `table-decay` below).
3. Agreed and not done: the false drop of the win chance at the start of each generation (display only).

**Care with the machine:** `free -m` and temperature first, one heavy job at a time, memory limit.

## Handoff before that (2026-12-28, about 16:05)
**Where things stand**
- The user wants a better 3 to 5 player net. Before the long training they asked whether the net has holes or is just undertrained. Answer so far: mostly undertrained, no big hole found ("Search for holes" below; 5 players, Corporate Era only).
- **Codex is, or was, making the 3 to 5 player training faster**: task in `CODEX_TABLE_SPEED.md`, its report will be `TABLE_SPEED.md`. At 16:04 there was no report yet, but `src/duel_play.cpp`, `src/duel.cpp` and `src/duel.hpp` had changed since 15:54, presumably by Codex. Nobody here has read or checked those changes. They sit in the same uncommitted tree as our own work.
- The laptop went down about 15:50 while six recordings of mine ran at once. Cause not proven: memory (1 GB was free) or heat (one recording with 16 threads reached 100 C in 5 seconds).
- **Nothing of ours is running.** All pages went down with the laptop; the user said the adviser pages are not needed now.

**Next**
1. Ask whether Codex is finished, then read `TABLE_SPEED.md` and `git diff src Makefile`. Check its claim that play is unchanged: `build/test_duel`, `build/test_table` with 3 and 5 players, `test --weights` in both builds, the byte comparison on the CPU, and that the adviser still builds and passes `tests/test_duel_unseen.js`, `tests/test_duel_page.js` and `tests/test_duel_advisor.py`.
2. Offered, not answered: a short training test with more corporations dealt at random (`--any-corp`, now 0.1, set in `train/duel.py`), against the same training without it, since Tharsis wins 71% of its games.
3. Other idea for before the long run, untested: inputs that say what the unused actions could bring right now (see `table-decay` below).
4. The long training on 3 to 5 players, up to 9 hours: approved by the user in principle, only after these checks. Get a clear yes before starting it.
5. Agreed and not done: the false drop of the win chance at the start of each generation (display only). The other agreed fix, working out the opponents' last turns, looks unnecessary: the net is fair there on average. The user has been told this and has not answered.

**Care with the machine:** look at `free -m` and the temperature first, one heavy job at a time, with a memory limit. `tools/table_holes/go.sh CMD` runs a command on four slow cores with 3 GB.

**Earlier state (13:45 and the afternoon)**

**Goal now:** one net for 2 to 5 players, made from the two-player net. The user finds two-player play good enough for now (details under "Three to five players" below).

**`table-pilot` FINISHED** (4 rounds, no failures). One seat with the new net against w0 (the copied two-player net) in all others, 600 games each, base / Corporate Era, +- 1.6 to 1.9:

| players | even | w1 | w2 | w3 | w4 | w4 against w3 |
|---|---|---|---|---|---|---|
| 2 | 50% | 29 / 21 | 38 / 40 | 43 / 40 | **40 / 39** | 50 / 50 |
| 3 | 33.3% | 51 / 48 | 56 / 53 | 55 / 56 | **59 / 58** | 36 / 40 |
| 4 | 25% | 44 / 36 | 46 / 41 | 50 / 47 | **51 / 49** | 27 / 27 |
| 5 | 20% | 36 / 34 | 43 / 40 | 46 / 41 | **47 / 44** | 22 / 21 |

- 3 to 5 players: much stronger, still gaining at 3 players in round 4, hardly at 4 and 5.
- 2 players: won back part of round 1's loss, then stood still from round 3. Cause not tested.
- Too hopeful halfway: fixed. w4 in every seat, 60 games a mode, halfway it says 35 / 34% (truth 33), 26 / 25% (25), 19 / 19% (20). At the start it is now 2 to 5 points too low with 3 to 5 players.

**Since then (2026-12-28 afternoon)**
- **Adviser for 3 to 5 players**: `run-exp mars-table-advisor-13 python3 web/server.py --table --net data/table_pilot/w4.bin`, http://127.0.0.1:8768. Same source as for two (`src/duel_advisor.hpp`, `web/duel.*`), engine `build/table`. No draft. Opponents are entered in turn order from P1 on (`foe CORP N PLAYER`). Flags go to the same file, `tools/duel_flag.py` picks the engine by the game.
  Tests: `tests/test_duel_advisor.py` (recorded games of any number of players; now also compares the net's view at every step) and `node tests/test_duel_page.js NET SEED GAMES PLAYERS`.
- The adviser counts the draw pile, so it knows of a reshuffle at once (nearly every 5-player game has one). The old "5 of 991 choices differ" was the test's fault: it made up the second corporation.
- **How much metal to pay** is a choice now (`Move::save`, `add_savings()`): one or two units less than possible, or none. About 8% slower; no change in strength with nets that never trained with it (two players 48.3 / 50.6%, five 20.7 / 18.8%, even is 20). `match --metal 0`, `--metal-b 0` turns it off.
- `tools/duel_probe.py POSITIONS NET..` measures the combinations the user flagged. table_pilot/w4: 2 steel are worth +1.05 with Catapult and Elevator unused, +1.00 with both used, though 12 M€ are worth +6.2. Same fault with Ants and with Regolith Eaters at full oxygen.
- `table-decay` FINISHED (data/table_decay/run.sh, log runs/table-decay.log): targets that lean on the next few positions (`--lambda 0.7` against 0.95, 2 rounds of 12,000 games each from table_pilot/w4) do NOT teach the combinations: 2 steel +1.14 with both actions unused, +1.10 with both used (12 M€: +5.9); Ants and Regolith Eaters unchanged too. Strength of 0.7 against 0.95: 33.9 / 35.5% with 3 players (even 33.3), 20.4 / 18.0% with 5 (even 20), so no difference.
  Both beat w4 with 4 players: 29.5 / 31.0% (0.95) and 31.0 / 32.1% (0.7), even 25, +- 1.3. So plain training still gains.
  The cards are rare: in 8 Corporate Era games of 5 players, 40 hands, Space Elevator and Nitrite Reducing Bacteria were played once each, Electro Catapult, Ants and Regolith Eaters never. Guess, untested: too few examples for an effect that needs two rare things at once. Idea: inputs that say what the unused actions could bring right now with what is in stock (worked out by the engine, no rule of thumb); needs a wider net, `train/widen.py` could carry the weights over.
- Only what cannot be seen of the others is asked, and only at our turn or just before our research, for all of them at once, one block for each player (user; never between their turns): numbers that tell how they paid and what they did (`unsure` in the answer), and once a generation, at our first turn, the hands, from which follow the cards bought and the M€. The numbers expected include all that was played and produced since. Helion's heat is also asked with its hand, as research can be paid with it (`warm`). Events: `foelater`, `foe CORP 99`, `foekeep 99` for Business Network, `hands`, `heatpaid`, `synced`; `holds`, and `synced` between turns, are only for games saved by earlier versions. Tests: `node tests/test_duel_unseen.js NET`, `LATER=1 tests/test_duel_advisor.py` (`PEEK=0` for games recorded before `draws_first`).
- Cards we draw with our last action are asked at our next turn or research, when the phone shows them (events `later`, `drew`); until then our hand holds stand-ins.
- All these questions ask what the phone shows now, never what was done (user), also for cards played in several ways, such as Robotic Workforce (production) or Sabotage: the engine replays the ways the turn may have gone (`ways`) and asks the fewest numbers that tell them apart (`ask`); the page puts in the way that gives the numbers typed. If several others placed oceans since our last move, their M€ tell who placed which (phase `oceans`, event `placed`).
- Search: drawing a card first and then acting is worth at least the same pair the other way round (`Chooser::draws_first`, user: Restricted Area first; `--peek 0` turns it off). Before, the search stopped at the draw and the net alone judged it. All changed choices in the recorded games are such swaps. Strength with 5 players and w4 against itself without it: 19.5 +- 0.5% base, 20.1 +- 0.7% corporate (even 20), 400 games each; two players not measured.
- The page has the solo replay's icons, player colours (click the square), opponents at the foot of the columns, P numbers, reseating, and how opponents paid.
- Training on 3 to 5 players only (`train/duel.py --table --fewest 3`) is approved by the user, up to 9 hours, but AFTER these checks (user). A first start (`table-2`) was stopped in round 1; delete `data/table_2` or give another folder, since it keeps the old engine.

**Search for holes in table_pilot/w4** (2026-12-28, 160 Corporate Era games of 5 players, w4 in every seat, limit 1000; asked by the user before the long training)
- Win forecast right after the player's own move is fair: -0.0 +- 0.3 points; 80-90% said, 87% happened. The margin is 0.9 too low there. When the others have moved since, the forecast sinks to -2.0 before the next own move: self-play records positions after the mover's own choice only (`record()`), so the net never learned the others. Moves are chosen on fair positions; the number the page shows between turns, and before our move, is not.
- Typical error of the margin 4.1 in the last generation, 5.8 with 3 left, 7.3 with 8 left; 41% of games are won by 0 to 2 points. 40 simple numbers of the position (stocks, production, awards, tiles..) explain at most 5% of the errors on held-out games: no single big blind spot. Own M€ production and own plants are rated a little too high.
- Passing in the last generation while a rich opponent (46 M€ or more) plays on: said 21%, happened 19%. Fair.
- Tharsis Republic wins 71 +- 4% (130 of 160 games had it; even 20), about 13 cities a game. The rule is right, and the others are not blind to it: 1.97 +- 0.04 cities each with Tharsis in the game, 2.63 +- 0.06 without (30 games); one standard city gives its builder +2.8% and Tharsis -0.5%. So most training games are about one corporation. Idea, untested: more corporations dealt at random in self-play (`--any-corp`, now 0.1).
- Not done: the forecast between the end of research and our first turn counts four unpaid new cards for each opponent (display only, 10 to 17 points too low in the user's game).
- Scripts in `tools/table_holes/`, games in `data/table_holes.pkl`: `extract.py` records (it pauses when hot), `drift.py`, `resid.py`, `last.py`, `corp.py`, `feed.py` read them (the last three also take the path of `resid.py`). Not measured: 3 and 4 players, base games.
- The user's lost 5-player game (`data/duel_live/53d50ad2ef.txt`): 62:60 for the user when the entries stop; Interplanetary Cinematics' last turn is missing, two greeneries with its 51 M€ would give it 63. The user followed the top suggestion nearly always. Farming, CrediCor's Zeppelins and a city moved the Banker award by 3 points each time.
- Heat: 16 threads took the CPU to 100 C in 5 seconds; four slow cores (12-15), 8 threads and pauses stay at 83 to 90 C. The laptop went down earlier that day.

**Next, as written at 13:45** (2, 4 and the first of 5 are done, 3 is approved, see above)
1. Suggested first: why the net misses how two things go together. Five cases from the user's game, all under "Phone game of 2026-12-28 with w27, Corporate Era" below: microbes with their Ants, steel with Elevator and Catapult unused, Mineral Deposit with buildings to pay for, Regolith Eaters' action with oxygen full, plants with the land running out. It rates each thing at a fixed price; the inputs it would need are there, and w20 and w25 do the same where checked. First question: are such small effects (under a point) lost in the noise of the training targets, or can the net not represent them? More rounds alone did not help.
2. How much metal to pay as a choice of the search (`pay_card()` always pays metal first), in self-play too; measure what it costs in speed.
3. Training on 3 to 5 players only, from `data/table_pilot/w4.bin`, up to 9 hours, proposed and NOT approved. Needs `selfplay --players` for 3 to 5 (0 deals 2 to 5) and first `make build/table`: it has neither today's pass scoring nor the strict tile rule. Keep `data/duel_2/w27.bin` for two players unless a new net beats it. Other ideas for 2 players, untested: a smaller learning rate than 1e-3, more games before the first training.
4. The adviser page for more opponents (`src/duel_advisor.hpp` and `web/duel.*` are for two players; events need whom a move hits).
5. Small, offered: count the draw pile in the adviser so that it sees the reshuffle at once; the strict tile rule in the solo engine too; whether the net judges the length of the game well (play a position on with heat held and with heat spent); whether the 230 M€ and 41 plants left over could have been points (play on from about generation 15).

**NOT COMMITTED** (tested; this list is from 13:45, everything since is not committed either): the note on Olympus Conference (`note()`), the scoring of turns after the other player has passed (`Chooser::floors`), no card whose tile fits nowhere (`must_place()`), tests for the first and the last, the user's new flags, this file.
Committed on branch `duel`, nothing pushed. Nets and games in `data/` are not in git. Left out on purpose: the user's two PDFs and `IMG_5821.webp`.
Left from two players, offered and not taken up: planning the whole ending instead of two actions at a time (a point can be missed), and checking how often the margin disagrees with the predicted parts (the net spent heat it needed for Thermalist though its own award forecast fell).

**Was running before the laptop went down, now all off** (`mars-advisor-14` on port 8765 is the user's own page; the names in `runs` may still be listed)
- `mars-duel-advisor-18`: adviser, http://127.0.0.1:8767, net `data/duel_2/w27.bin`. It keeps the engine it started with: after `make build/duel` restart it. The game is
  kept in the browser, so a restart loses nothing. `web/duel.html` and `web/duel.js` are read on every load: the user only reloads.
- `mars-duel`: recorded games, http://127.0.0.1:8766/duel.html (both sides, all scores) and /duel_player.html (one player's view).
- **`duel-1` finished** (22:31). Each round against the one before, base / Corporate Era: w1 61.2% / 62.8%, w2 60.1% / 63.7%, w3 54.4% / 55.1% (+- 1.4). Win loss train / held out in round 3: 0.443 / 0.458 and 0.422 / 0.423, so hardly any memorising. Play 485-589 s a round (my tests ran beside it).
  On the user's lost game (`data/duel_live/287840eaa9.txt`, final 104:116) duel_1/w3 says 87% in generation 6 and 5% at event 297 (generation 17), where duel_pilot/w3 said 99.98%. Ganymede Colony at event 187: 114.9 with, 115.0 without, still not bought. One game only. **Not done yet:** match against duel_pilot/w3, calibration on fresh games, Virus and AI Central positions, turn-1 resales.
- **Extra targets** (`train/duel_net.py --aux W`, `train/duel.py --aux W`, off by default; self-play writes `games*.bin.aux`; the head is dropped at export): point sources, awards paid and milestones, chance to be ahead on each award funded or not (user's idea), final map, city points, production and TR 3 generations on. Lead on each award and cards in hand played are saved but not used (user's choice).
  Test on the same 7,000 games, 250 steps, 300 games a mode: 0.3 beats none 57% / 59%, 1.0 beats 0.3 57% / 58%, 3.0 against 1.0 57% / 52%, six targets at 2.0 against all eight at 1.0 46% / 52%. Data in `data/duel_aux_test`.
- **Search limit** (`match --limit-b`, `--sets-b`): against 3,000, limit 1,000 wins 47.4% / 49.2% with 41% fewer positions; 400 wins 47.2% / 48.0% with 65% fewer. `train/duel.py --limit` sets it for self-play and test matches alike.
- Codex made self-play faster (`DUEL_SPEED.md`): 18% on 8 CPUs, 8% on 20, play byte-identical on the CPU (checked again here). Best: `taskset -c 0,2,4,6,8,10,12,16`, `--threads 64`.
- **Solo net as a two-player player: tested, no use as it is** (`src/duel_solo.hpp`, `match --a solo:data/solo_improved/w36.bin`, `--limit 600`; the inputs were not compared with the solo engine's).
  Against the hand-made score 48.8% +- 2.2 base, 49.8% +- 2.4 Corporate Era (400 games each); against w3 10.3% +- 1.7 and 14.7% +- 1.9 (300 each). It plays 14 to 16 cards, no more than w3.
- CFR (user's question): not now. The fault is wrong values, not being exploited through hidden cards. Worth trying from it: targets with less luck in them (lower `--decay`), a softer choice in self-play.

**Three to five players (started 2026-12-28; the user finds two-player play good enough for now)**
- Decided by the user: aim for first place only, 100 x P(first) + margin over (or under) the best opponent. Placing does not count. The margin also keeps play sensible when there is no chance left.
- Same source, seats fixed when built: `build/duel` (2, unchanged, the adviser uses it) and `build/table` (`-DSEATS=5`, `--players 2..5`). Two-player games come out alike in both builds of the engine, and net play of `build/duel` is byte-identical to before.
- Rules added: second place in awards (2 points, none after a tie for first), turn order past those who passed, first player moves on a seat, a move for each player an attack can hit (`Move::target`; also Flooding), effects that count all others. Tests: `build/test_table GAMES SEED PLAYERS`.
- Net: 3469 inputs, a block for each opponent in turn order, their strength divided by the number of opponents, tiles not divided. `train/widen.py` makes it from a two-player net: `data/table/start.bin` from w27.
- `start.bin` without any training, one seat against the hand-made score in all others, 240 games a mode, base / Corporate Era: 3 players 99.6% / 99.6% (even is 33%), 4 players 96.7% / 96.3% (25%), 5 players 94.6% / 90.0% (20%).
- With this net in every seat it is too hopeful: halfway it says 42-44%, 40-43%, 36-40% for 3, 4, 5 players, where the truth is 33%, 25%, 20%; late in the game it is right. Games last 9.0 / 11.8, 7.6 / 10.3, 6.7 / 9.2 generations.
- Self-play and training for 2 to 5 players work: `train/duel.py --table --start w0.bin model.pt` (`selfplay --players 0`: 2, 3, 4, 5 in turn, as many positions from each). The extra targets take the best of the others as "theirs"; on the map any of them. Held-out games are now 16 in every 320.
- Pilot `table-pilot`: `train/duel.py --dir data/table_pilot --table --start data/table/start.bin data/table/start.pt --rounds 5 --games 36000 --aux 2 --limit 1000 --threads 64 --pairs 300 --keep 0.25`. Log `runs/table-pilot.log`, nets `data/table_pilot/w1..w4.bin`. Results at the top.
- Then: the adviser page for more opponents. No long run without the user's yes.

**Phone game of 2026-12-28 with w27** (base, Inventrix against ThorGate, won 118:77, `data/duel_live/b92e7b5204.txt`)
- Fixed: Search For Life can be entered without the card, which the phone does not show (event `searched HIT`).
- Fixed (flag 3, a free point not taken): in the last generation with the other player passed, passing had its exact score but a turn of two actions only the net's guess, too low. Now such a turn is worth at least what passing after it gives (`Chooser::floor`). Of equal endings the one with more M€ is preferred, so left-over cards are sold.
- Still open: plans of three or more actions at the end are found two at a time, so a point can still be missed (here 142 chosen, 143 possible by Birds, sale and greenery).
- Thermalist funded in generation 8 at 20 heat to 6 but heat production 6 to 9, by 0.2 points over the next choice; then 24 heat spent on temperature, and lost 6 to 40. A judgement of the net, kept as a test position (event 151).
- The net's strength by corporation, rounds 24 to 27: Tharsis 68% / 65% and Ecoline 63% / 60% lead, UNMI, ThorGate and PhoboLog trail; hardly any matchup effects beyond one ranking.

**Phone game of 2026-12-28 with w27, Corporate Era** (Saturn Systems against Tharsis, `data/duel_live/5b02ded581.txt`)
- Flag 4: advises adding a microbe to an empty Nitrite Reducing Bacteria while the opponent has Ants and nothing else to feed it. Wrong judgement of the net: it gives about +0.43 margin for each microbe there, the same with and without Ants in play (w20 and w25 too). If Ants takes one every generation, we never get to 3, and each one is half a point for them. Test position for the next net: the first microbe should be worth less than nothing here. No rule patched in. The game was won anyway (margin forecast +43).
- Flag 5: Tectonic Stress Power (16 M€) paid with all 4 steel and 8 M€, 76 M€ in hand, Space Elevator and Electro Catapult both unused. Two causes. The rules part: `pay_card()` always pays metal first, so keeping 2 steel (12 M€ from the two actions, for 4 M€ more paid) is never in the list. The net part: after the card, w27 rates 0 steel and 68 M€ at 143.66 and 2 steel and 64 M€ at 143.58, though the second can take 12 M€ for the steel this generation; w20 and w25 lean the same way. Fix, not started: how much metal to pay as a choice of the search, in self-play too.
  Next turn it placed a greenery on a steel space and had 1 steel again, so the loss was smaller than first told. But that is not why the net chose it: it says 2 steel are worth +0.4 margin whether the two actions are unused or used, with 0 or 10 plants, in w20, w25 and w27, and in a close game too (12 M€: +1.4 to +1.9). Same fault as with Ants: it adds up single values and misses how two things go together.
- Flag 6, FIXED: with the other player passed it passed with heat, plants and free actions left (events 191 and 217 to 219). Turns that end in a pass were scored behind the production, turns that go on before it, which the net rates about 1 lower. Now a turn is worth at least what passing after it gives, in every generation (`Chooser::floors`, before only in the last). Generation 13 then goes on with Titanium Mine, Livestock, Catapult, heat, two greeneries, and passes. 800 games a mode against the old scoring: 50.6% / 51.9% (+- 1.1 / 1.2), so no clear gain in strength. `match --finish-a 1` is the old way. `build/table` is not rebuilt yet.
- Flag 7: Mineral Deposit not bought in generation 14 (`--at 220`): 3 to buy and 3 to play with Earth Catapult, for 5 steel, about 4 M€ gained with Titanium Mine, Food Factory and Noctis City to spend it on. The net rates the buy at -0.08, though it prices 5 steel at +1.0 and 6 M€ at -0.7. Wrong judgement, small.
- Flag 8: Regolith Eaters played for 11 M€ in generation 19 with oxygen full. Real gains are small: Decomposers 3 to 4, Olympus Conference 0 to 1, Scientist (funded) 7 tags to 4 instead of 6. w27 rates it +0.51 over playing nothing, w25 -0.12, w20 +0.12, so mostly noise. In w27 +0.43 of it goes away when the card's action counts as used, though that action can bring nothing any more: another thing that only matters together with another (action, oxygen full).
- Flag 9, FIXED: Lava Flows advised with no volcanic space left (rule above). `build/table` not rebuilt.
- Deck shuffled again in generation 20 (event 485, their AI Central drew cards 207 and 208 of 208): self-play handles it exactly, the adviser only notices when a card we discarded turns up again. Offered, not done: count the draw pile in the adviser. Counting draws from the saved events hit the exact moment.
- Won 182:126 after 20 generations. In generation 19 it bought the last four land spaces as standard greeneries (23 M€ each) with 15 plants in stock, scoring that 0.7 to 0.8 over plants for one of them; the plants then had nowhere to go (41 plants and 230 M€ left at the end). No points lost, as nothing was left to buy, but the net prices plants without regard to the land running out: same kind of fault as flags 4, 5, 7 and 8.
- Standard project power plant five times in generations 19 and 20, 11 M€ each, looked useless; not looked into.
- Same position: Ants not yet used this generation should be no better for us than used, but the net says 1.4 better. Not looked into.

**Taking feedback**
- The user flags positions on the page (`web/duel_flags.jsonl`) or just says what looks wrong. `python3 tools/duel_flag.py [N] [--net W]` prints a flag with today's advice.
- The page's game is saved at every step (`data/duel_live`, one file per deal): `python3 tools/duel_flag.py --live [--at K]` shows it now, or after K events.
- Page habits carried over from solo (user, 2026-12-27): what to pay with and which option of a card (`note()`, `payment()` in `src/duel.cpp`), sales last and heat / plants first
  where the turn ends the same (`Story::tidy`, display only), typed corporations, a tile moved to its real space (the page rewrites the placement in the game; if that fails, moved without
  bonuses), a card back to the hand. Not carried over: no 23 M€ greenery while plants can be converted (it would change the choice, see Decisions).
- First tell apart: wrong rule or number (engine, `src/duel.cpp`), wrong search (a turn missing from the list), or wrong judgement (the net). Change rules only against the rulebook, with a test in `tests/test_duel.cpp`.
- Wrong judgement: collect such flags as test positions for the next net; no rules of thumb patched in.
- Changes to the event format or to a move's numbers break the game the user has open: keep old events readable.

**Decided by the user:** brute force of whole turns with the dominance filter, no opponent model, sampling, policy or tree; score 100 x P(win) + margin; one net for base and Corporate Era;
no history or guessing of the other hand; no ad hoc rules; first training without draft, draft later as an input. Results of a short run before any long run.

**Open, the user has not answered**
1. **`duel-2` FINISHED** (2026-12-28 08:09, 28 rounds, no failures; started 2026-12-27 about 23:25, at most 9 hours): `run-exp duel-2 nice -n 5 systemd-inhibit --what=sleep:idle --why=training taskset -c 0,2,4,6,8,10,12,16 train/overnight.sh 540 --dir data/duel_2 --rounds 30 --games 60000 --aux 2 --limit 1000 --threads 64 --plateau 56`. From nothing, 60,000 games a round, six extra targets, no draft, about 16 minutes a round by estimate. Each round saves `w<r>.bin` and `model<r>.pt`. `train/overnight.sh` starts it again where it stopped if it fails.
   Levelling off (user's wish): if a net wins under 56% on average against the one 5 rounds back, games go to 90,000 with fewer positions saved a game (GPU memory), the next time the limit goes to 3,000 (`grown.txt`; the log says "levelling off").
   Results, base / Corporate Era. Against 5 rounds back: w10 70.4% / 69.5%, w15 55.6% / 58.1%, w20 52.7% / 52.9%, w25 51.3% / 53.6%. It levelled off from about round 12; 90,000 games (from round 21) and limit 3,000 (rounds 26, 27) changed little. w27 against w25 50.9% / 53.1% (+- 1.2).
   Win loss train / held out in round 27: 0.381 / 0.374 and 0.380 / 0.375: nothing memorised, so more games are not what it lacks. Ideas, untested: bigger net, falling learning rate or averaged weights, search in self-play.
   w27 against duel_1/w3: 99.2% / 99.0%, margin +31 / +36, plays 22 / 31 cards against 12 / 14. 150 Corporate Era games: margin bias at most +1.4 (w3 of the pilot +7), says >= 99% and wins 99.7% (was 91.2%), 28 cards a side (was 13.6), bought-then-sold on turn 1 in 1 and 2 of 150 (was 19 and 45).
   Lost game: 29% in generation 2, 22% in generation 10. Ganymede Colony at event 187: 27.0 with, 26.8 without, in its best buy. Virus flag: keeping it beats playing it by 10 to 11 points at 4 plants.
   Points a player in self-play, base / Corporate Era: round 0 93.1 / 96.5, round 3 106.7 / 107.3 (the most), round 10 99.0 / 103.1, round 27 96.4 / 100.3. Generations: 14.5 / 19.6, 12.5 / 15.9, 11.1 / 14.5, 10.7 / 13.8.
   So total points fell while strength rose, because games got shorter; points a generation rose, 8.5 / 6.7 in round 3 to 9.0 / 7.3 in round 27.
   Note: `duel replay` needs `--a` and `--b`; `--weights` is ignored there.
   `--passes 0.6` with the extra targets: no memorising left (see the win loss above).
2. Draft games in that training (half of them; one more input, so old nets no longer load), or a first run without. The adviser already has a draft choice, but the net never played one.

**Known gaps**
- The pages were never seen in a real browser by the assistant, only run through stand-ins (`tests/test_duel_page.js`, `tests/test_page_names.js`); a reserved name (`top`) once broke the page that way.
- 5 of 991 choices of the adviser differ from the recorded games; not looked into. Guess: the deck was shuffled again, which the adviser notices late.
- The draft is taken to begin in generation 2; not checked against the phone app.
- Martian Rails has no action in the solo engine (1 energy: 1 M€ per city on Mars); right in the two-player engine. Solo left alone, the user was told.

Goal: the best chance to win a 2-player game without draft. One net for the base set (137 cards, 10 corporations, all
productions start at 1) and Corporate Era (208, 12, 0), told apart by an input.

## Decisions (with the user, 2026-12-27)
- **Move choice**: list every turn of 1 or 2 actions with all tile spaces, drop dominated ones, the net scores the rest. No opponent model, no
  sampling, no tree: who gets there first is learned on average, and it extends to more players.
- **Dominance**: same board, parameters, cards and action uses; at least as much of everything of ours, at most as much of theirs. More temperature or
  oxygen is *not* better (an event played without effect counts as worse than the same card sold, user's flag on CEO's Favorite Project): a long or a short game can be what we want. Solo rules (never keep 8 heat, locks, price of a missing step) are not used.
- **Other player has passed** (user, 2026-12-27): stopping after one action also means passing, since we would only move again (`Chooser::stop`; `match --finish-a 0` turns it off for A).
- **Buying**: all 16 sets (at the start all sets of ten with both corporations). First player: the best 5 sets by the net are played on with their first turn.
  Second player: the net alone, since the other player moves in between.
- **Score of a turn** = 100 x P(win) + expected margin (own points minus the other's). The 100 is used for choosing only, so it can be changed without training.
- **Hidden cards**: the net sees the number of cards in the other hand, no history, no guesses. Own discards only as totals of what is still unseen
  (per tag, plant removal); card by card they helped memorising in solo.
- Rulebook over other sources, but a card whose tile fits nowhere cannot be played (`must_place()`, 2026-12-28): the phone app refused Lava Flows with all volcanic spaces full. Taken to hold for city, greenery and other special tiles too, not seen in the app. With all nine oceans placed, ocean cards and Artificial Lake can still be played. Solo still has the loose reading.

## Files
- `src/duel.*` rules. Own code, not the solo engine: only card data and map are shared. `src/card_sets.hpp` from `tools/gen_sets.py`.
- `src/duel_play.cpp` inputs (1613), turns, self-play, matches. `src/duel_net.*` the net on the GPU: a search sends one position in full, the rest as differences.
- `train/duel_net.py` the net (512, 512, outputs win, margin / 20, generations left / 10), `train/duel.py` the loop.
- Tests: `build/test_duel GAMES SEED` (rules, 163 cards against the solo engine, random games with all cards counted),
  `build/duel test --games N [--weights W]` (inputs do not depend on the other hand, dropped turns have a better one, turns are legal, GPU equals CPU).

## Simplifications
- Payment is fixed: metal first without waste, then M€, then Helion's heat. Power Infrastructure turns all energy into M€.
- Several cards are sold together only in the net's order of least regret. Viral Enhancers and Olympus Conference choose by a rule. The last greeneries too.
- Turns past `--limit` positions (3000): second actions only after the best first ones; about 8% of turns.
- Robotic Workforce does not copy a corporation's production.

## Commands
- `make build/duel build/test_duel`
- `run-exp NAME nice -n 10 .venv/bin/python -u train/duel.py --dir data/NAME [--rounds N] [--games N] [--minutes M]`; the same command goes on where it stopped.
- `build/duel match --a W --b W [--pairs N] [--bonus-a 300]`, `build/duel show --a W --b W --seed S`; W `none` is the hand-made score.

- Replay page: `python3 tools/duel_games.py NET [NET_B] [--games 8]`, then `run-exp mars-duel python3 -m http.server 8766 --bind 127.0.0.1 -d viewer`, http://127.0.0.1:8766/duel.html
  (or open `viewer/duel.html` as a file). Every step with the ranked turns, their scores, and what both nets think.
- One player's view of the same games, in the layout of the solo replays: http://127.0.0.1:8766/duel_player.html (`viewer/duel_player.*`).
- **Adviser for a real game** (the user plays the phone AI, 2026-12-27): `run-exp mars-duel-advisor python3 web/server.py --duel [--net FILE]`, http://127.0.0.1:8767.
  `web/duel.html`, `web/duel.js`, engine side `src/duel_advisor.hpp` (events). Default net: the newest file `data/duel*/w*.bin`, so restart it to change nets.
  The other hand is unseen cards as stand-ins; only their number reaches the net. Same choice as in self-play, but 30,000 positions a turn and 16 sets played on.
  Draft yes or no at the start (from generation 2). The net never played with a draft: a pick is scored by the best purchase that has the card.
  Flagged advice: `web/duel_flags.jsonl`. Tests: `tests/test_duel_advisor.py NET PART OF` (recorded games give the same positions and choices; 5 of 991 choices
  differed on 2026-12-27, cause not looked into) and `node tests/test_duel_page.js NET SEED GAMES` (whole games through the page).

## Results
**Pilot (2026-12-27, `data/duel_pilot`, 4000 games, then 3 x 2000; 1.7 passes a round, 40% of positions kept).**
Each net against the one before, 1000 games a mode, base / Corporate Era: w0 against the hand-made score 68.7% / 60.9%, then 66.9% / 66.7%,
54.7% / 54.0%, 51.8% / 53.4% (all +- 1.4). w3 against the hand-made score: 87.6% +- 1.0 / 83.2% +- 1.2, margin +20.6 / +17.8.
Speed about 46 games/s with trained nets (RTX 3060 Laptop, 128 threads).

**The loop memorised results.** On 1500 fresh games w3 has a win loss of 0.684 (0.693 is guessing) and wins 79% where it says 98% on average.
A net trained from nothing on the same games: 0.437 with 1.7 passes, 0.438 with 0.6, 0.542 with 0.2. The loop goes on from the last net and sees each game in
4 rounds, so 1.7 passes a round are about 7. Default now 0.6 a round; not yet tested in the loop. Better predictions did not clearly mean better play:
the 0.6 net against w3 won 57.2% +- 1.5 in base, 45.4% +- 1.6 in Corporate Era.

**Open.** Both sides still buy about 20 (base) and 24 (Corporate Era) cards a game and sell half of them.
