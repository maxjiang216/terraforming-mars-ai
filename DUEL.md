# Two players

## START HERE (handoff, 2026-12-28, about 11:55)
**Goal now:** one net for 2 to 5 players, made from the two-player net. The user finds two-player play good enough for now (details under "Three to five players" below).

**Running: `table-pilot`** (4 rounds, about 16 minutes each, started 11:29, should end about 12:35). Round 1 is done, one seat with w1 against w0 (the copied two-player net) in all others, 600 games each, base / Corporate Era, +- 1.6 to 1.9:

| players | w1 wins | even |
|---|---|---|
| 2 | **29.2% / 21.2%** | 50% |
| 3 | 50.9% / 48.4% | 33.3% |
| 4 | 43.7% / 35.8% | 25% |
| 5 | 36.3% / 33.7% | 20% |

So one round helped a lot with 3 to 5 players and cost a lot with 2. Not known yet whether later rounds win that back.

**Next**
1. Read `runs/table-pilot.log` when it is done (`runs`; to be woken once: `runs wait table-pilot` in the background). Look at 2 players first, then the gain over the round before with 3 to 5.
2. Check whether the chance to win is still too hopeful halfway through the game (numbers for the start net are below).
3. If 2 players stays worse: ideas, untested: a smaller learning rate than 1e-3 for a net that is already good, more games before the first training, or simply keeping `data/duel_2/w27.bin` for two players.
4. Tell the user the results and ask before any longer run. Then the adviser page for more opponents (`src/duel_advisor.hpp` and `web/duel.*` are for two players; events need whom a move hits).

Committed on branch `duel`, nothing pushed. Nets and games in `data/` are not in git. Left out on purpose: the user's two PDFs and `IMG_5821.webp`.
Left from two players, offered and not taken up: planning the whole ending instead of two actions at a time (a point can be missed), and checking how often the margin disagrees with the predicted parts (the net spent heat it needed for Thermalist though its own award forecast fell).

**Running** (all light; leave the user's page `mars-advisor-14` on port 8765 alone)
- `mars-duel-advisor-9`: adviser, http://127.0.0.1:8767, net `data/duel_2/w27.bin`. It keeps the engine it started with: after `make build/duel` restart it. The game is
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
- Rulebook over other sources, as in solo: a card whose tile fits nowhere can still be played.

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
