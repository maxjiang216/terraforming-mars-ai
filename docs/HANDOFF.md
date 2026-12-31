# Handoff (2026-12-27, about 19:20)

## START HERE: state and next steps (details in the sections below)
**Next, in the user's order (2026-12-27, evening)**
1. **Ideal luck, most points in 14 generations:** the user wants to see whether a chosen deck can reach an absurd score. Our cards only (208, base and Corporate Era, no expansions). Before, ideal luck was only searched for the earliest generation. For comparison: the best of 10,000 real games is 131. Someone on BoardGameGeek claims 300 to 490, but with all promos, Venus and Colonies and stacked discounts.
2. **Two-player version:** the user does this in another chat (2026-12-27); do nothing for it here.
3. **Real Prelude games** (solo, random deals): original Prelude proposed (35 preludes, its corporations and project cards), not confirmed. Put the cure for undervalued cards into that training: random gifts, or twin games (a position with and without a card on the same deck, training on the difference).

**Running**
- Page `mars-advisor-14`, http://127.0.0.1:8765, net w33 (`python3 web/server.py --net data/solo_lock_usual/w33.bin`). w35 and w36 of `data/solo_improved` are 0.5 points better; switch after the user's game.
- Nothing else.
- No training runs.

**Measured this evening**
- **Best nets:** w35 98.11% / 92.38, w36 97.79% / 92.39 (10,000 deals); w33 97.97% / 91.92.
- **`gifts` DONE (user's test), w36, 2500 random positions of generations 2 to 14, a gift against none, both played to the end on the same deck** (`data/draws/gifts.txt`; code `data/draws/solo_gifts.cpp`). Points, net's change / real change:
  1 free draw -1.09 / +0.84 +- 0.13; 2 draws -0.71 / +1.93 +- 0.14; a known random card in hand -0.19 / +0.88 +- 0.14; 10 M€ +2.22 / +3.24 +- 0.15; AI Central in play +2.95 / +7.79 +- 0.25 (generations 2 to 5: +3.2 / +14.0; there the net has hardly seen it, it needs 3 science tags).
  Draws are not rare: 2.2 per game. In positions the bot chose itself the net is not too low after a draw (rather high), so training on its own games never shows the error. Likely cause, not proven: in those games cards in hand go with other things (cards that could not be played), and the net learns that link, not what a card gives.
  **Proposed for the Prelude training:** random gifts in self-play (a card, a draw, M€, a card in play, at a random moment), so that they go with nothing else; this test again afterwards as the check.
- **`gift-bias` DONE: forced random purchases (`--gift 0.3`, last night, w25) hardly cure this.** 1200 positions, net / real: known card control -1.29 / +1.18, gift net -1.16 / +0.93; 1 draw -2.36 / +1.06 and -2.10 / +0.72; AI Central -8.7 / +4.4 and -8.2 / +3.3. The gap shrinks by 0.3 to 1.6 points of 2.5 to 13, much of it within the noise. w36 is far less wrong (known card gap 1.1, AI Central 4.8), after more rounds and with locks. So prefer **twin games**: one position with and without a gift, same deck, training on the difference; check with this test and with strength.
- **`--blank` (user's argument: a card is worth at least the 1 M€ it sells for), 6000 paired deals, w36, both parts on (now `--blank 3`):** score +0.14 +- 0.14, wins -0.17 +- 0.16%, VP both won +0.27 +- 0.065; 4% more evaluations. (60 games had said +1.8: luck.) Apart: **part 2 (last generation searched through draws) +0.21 +- 0.05**, wins -0.03 +- 0.05%, VP both won +0.24 +- 0.03, no slower: use `--blank 2`, also on the page (not done yet: `web/server.py` must pass it, play-outs take it from the options). Part 1 (floor before that) -0.16 +- 0.15, wins -0.40 +- 0.17%: leave off.
- **w37 (`data/solo_tiles`, one round of `train/tiles.py`, stopped by the user) on the same 10,000 deals:** spots 1 91.69, spots 4 91.68 (w36: 92.39 and 87.93). The tile training closed the gap of the grouped spaces, but normal play lost 0.7.
- `--width 0` hung since the rule on sales (a lone sale was taken back for ever): fixed, that rule now needs a searched plan.
- **Checks on the committed code:** `make test` and `tests/test_solo.py` pass (the latter needs `PYTHONPATH=.`); `solo check --convert 0`, 21 games: 110 of 896,369 end points missing (known kind and rate). It cannot judge `--bundle 2`: brute force counts sales for nothing, which bundling leaves out. New options are off by default, and 60 whole games are then the same as before.
- Scripts and copies of code for the tests are in `data/draws` and `data/bundles`, which git ignores.
- The user does not want ad hoc rules: find the cause in net or search.

**Flag 17:10 (heat and plants interleaved), fixed:** `group_steps()` in `src/solo/advisor.hpp` shows heat to temperature, then plants to greenery, side by side whenever the end position is the same. 139 plans: 39 reordered, all with the same win and VP; the 3 still interleaved all cross 0 C (ocean).

**Flag 17:20 (last greeneries, no titanium), checked:** generation 14, hand empty, so titanium buys nothing. All 81 legal pairs of spaces played to the end: 106 points is the most, reached both by the advice and by row 4, space 1 (plant and titanium). A pure tie, nothing changed.
**Bundled sales with w33 and the current code, 4000 paired deals, bundled minus single:** with locks score -0.21 +- 0.15, wins -0.10 +- 0.18%, VP both won -0.12 +- 0.06; without locks +0.25 +- 0.62, +0.33 +- 0.67%, +0.08 +- 0.06. The big loss of the first test (w30, older code) did not come back; its cause is not known. No gain in the beam either (15% fewer evaluations). Next: `--bundle 2` for the page's full search.
Without locks w33 wins only 77%: it was trained with them.

**`improved` DONE (18:12), 10,000 same deals (seed 960000000), wins / score / VP when won:** w33 97.97 / 91.92 / 93.8 (3 spaces: 91.11), w35 98.11 / 92.38 / 94.2 (92.13), w36 97.79 / 92.39 / 94.5 (92.19). About +0.5 points on w33; the loss from trying 3 spaces fell from 0.8 to about 0.2, so playing unusual spaces does teach the net. 3 spaces still do not beat 1.
**CrediCor (user's question):** 400 deals, w33 quick play, 54 with CrediCor: 12.6 purchases of 20+ M€ a game against 9.8 for others, two thirds in the last four generations; big cards 3.7 +- 0.2 against 3.3 +- 0.1. Card regret could begin with CrediCor and cards of 20+.

**Flags 18:17 and 18:19 (cards bought in generations 13 and 14 and never used), cause found, NOT fixed:** Titanium Mine + AI Central beat buying nothing by 0.22 +- 0.03 in 1300 paired play-outs, though both were sold in 100% of them: their presence made the quick player (w33) play Large Convoy in 66% instead of 11% of games. With w35 the same pair loses 0.34. Giant Space Mirror was an exact tie.
A rule against it (a bought card that under 5% of the play-outs use ranks last) was built and **taken out again: the user does not want such ad hoc rules.** So the page can still advise such purchases until the cause is fixed.
**Cause (traced on 2142 decks of the 18:17 flag, files in `data/draws`):** in generation 14 the net's value after Large Convoy (2 cards still to come) is 3.2 points too low: 93.5 against 96.7 really scored when it is forced (w36: 93.1 / 96.3). All lines without a draw end on exact points, so the draw line loses though it is 1.5 points better than what the quick player does (w36: 1.9). The two extra cards moved the net by only 0.11 (own inputs +0.59, hand count -0.62, readiness counts +0.12), enough to tip a close choice.
Across games a dead card in hand moves the value by -0.3 to -0.5 points in generations 11 to 14 (sd 0.4 to 0.5), three by -0.6 to -1.6; the truth is about 0. Caution: dead cards are sold at once, so the net rarely saw them.
**Proposed, not started:** in the last generation do not ask the net at all: search on through a draw with `reveal_blank()` (each unknown card counts as 1 M€). That is a true lower bound, exact in points, and leaves nothing for unrelated cards to push. For earlier generations: train on pairs of the same position with and without cards that were never used.
**Idea (user, 2026-12-27): let the search know which things are orthogonal.** Not started. (a) Share plans: a line found with a card that never uses it is also open without the card, with more money, so the smaller set must be worth at least as much; play it out for both. (b) Teach the net the same: extra loss where V(with an unused card) exceeds V(without, money back). Goes with card regret.

**New options in `src/` (all off by default; 60 games identical to before):** `--spots 4` (per kind of bonus the space with most of it and with most city points), `--spots 9` (all spaces), `--explore P` (self-play plays a tile on a random legal space, keeps a known lock), `--bundle 1|2|3` (sales together with the move that needs them: beam, full, both), `--alike K` (beam keeps the best K of the same move on other spaces or with other sales).
**Pilot, 400 deals, w33, score:** spots 1 91.8, 3 90.8, 4 86.2 (with alike 1 or 2: 86.5, 86.8), 9 with alike 2 82.2. So more spaces hurt because the net overrates spaces it never saw played, not because they crowd the beam. `--explore 0.15` was too much (3.5 random tiles a game, wins 93 to 84%).

**Next**
1. Check the net's value of a pending draw: play on with many real cards and compare the mean with its guess.
2. Card regret (user's idea): about 2,000 bought (and declined) cards, played on with and without on the same 8 or so decks, full purchase search on both sides; a table by card and generation. If it is clearly not zero, train on the difference: extra loss `(V(with) - V(without) - measured)^2`. `solo delays` is a similar tool.
3. Play-outs of the page with the training's purchase search (`buy 2, grow 2` instead of `buy 0`): see "VP estimates".

**Open question:** why bundled sales in the beam lose 1.2% of wins (suspects: many sets of sales crowd the 20 places; a clash with locks). Test without locks, then with a cap on sets per move, then in the full search only.
**Ideas:** a "risky" bot for the best of X games: value `u(points)` with slope `F(points)^(X-1)`, F the bot's own distribution of scores; score bins instead of one points output; play-outs average `u`.
**The tile result below is limited:** moves were fixed, so bonuses that would open other moves are not in it.
Leave the two PDFs and `IMG_5821.webp` out of commits.
The user wants terse answers (caveman mode) and to be asked before long runs.


## Rules in force and details of 2026-12-27
Goal: points if won, 0 if lost; a win-rate loss of 1% is worth about 10 points to the user. The user plays on BoardGameArena with the page (http://127.0.0.1:8765, net w30, usual weights).

**Rules the engine now follows** (whole games and page unless noted; user's ideas, all in `src/solo/solo.cpp`, `src/solo/lock.hpp`):
1. Heat: never end a generation with 8 or more unless a card in hand or still unseen needs it that cold. Not Helion (heat is money).
2. Plants: the same with maximum oxygen; also may wait while Herbivores is in hand or can still come.
3. Where waiting is left open, it must look 3 points better (burden of proof; replays said waiting really loses about 0.4 to 0.5).
4. Card actions that only give something are never skipped (not those that raise a parameter).
5. Locks: once a plan wins whatever cards come up, never give that up.
6. Cards are sold only if the money is used before the next cards are seen (Helion: nor if keeping them costs heat). Not at the end of the game.
7. Last generation: plants become greeneries before passing, never for fewer points.
   Added in the afternoon of 2026-12-27 (`narrow()`, `must_use()`, `delay_idle()` in `src/solo/solo.cpp`): Space Elevator turns a steel into 5 M€ at once (unless Electro Catapult could take it); Catapult never unused with steel;
   Aquifer Pumping and Water Import From Europa before the ocean of 18 M€; Caretaker Contract once the temperature is at its maximum (not Helion, not with Local Heat Trapping in hand); Security Fleet in the last generation;
   Hired Raiders' steel waits if it would lie idle until the next generation; free offers (Invention Contest, Business Contacts) are always taken in full.
   On 1200 paired deals no measurable change: score +0.005 +- 0.09, 98.08% wins both.
8. Page only: cards that the best plans leave out are played out too, also at a purchase (not events); certain wins come first; your own tile moves ask for the space.

Measured on w30, 6000 paired deals, rules 5 and 6 together: wins 96.1 to about 98.0%, score +1.5. Rule 7 is too small to see in 1000 games (run-to-run noise changes a third of the games). Rule 8 was checked on the flagged turn only.

**Fixed:** plans of locks that no longer worked (5.8 per 1000 games, always 1 M€ short): free offers were not taken in full, though locks count 1 M€ for each such card. Now 0.0.
**Cards with "or":** Hired Raiders can now also take 3 M€ (`other_stock`); before, the engine only knew the steel. The page names the options of Hired Raiders and Insulation and what Viral Enhancers gives.

Idea, not decided: a note on plan steps that only become possible during the plan ("playable from 6% oxygen").

**`lock-training` DONE (2026-12-27, 16:20), 10,000 same fresh deals, all played with locks, wins / score / VP when won:** usual w30 97.88 / 90.76 / 92.7, w32 98.03 / 91.81 / 93.7, **w33 97.90 / 91.92 / 93.9**; played light: w30 97.64 / 88.06 / 90.2, w32 97.65 / 88.23 / 90.4, w33 97.52 / 87.60 / 89.8.
So training with locks and usual points gave about 1.1 points, all in VP; light points gave nothing. The page still uses w30; `--net data/solo_lock_usual/w33.bin` was offered. `improved` started from w33 at 16:22 (binary of 14:36: without dead cards, plants first). Proposed, not decided: restart it with spaces grouped by bonus plus one random space.

**Running, was queued (user asked for it, 2026-12-27): `improved`**, `train/improved.py`, log `runs/improved.log`; starts by itself when `lock-training` has ended without error. 3 rounds of 80,000 games in `data/solo_improved`, from the last net of `data/solo_lock_usual`, with `--lock 10`, the purchase search and rule 7
(`build/solo_gpu` rebuilt), and new `--spread 0.3`: 30% of self-play games try 3 other spaces for each tile, so that the net learns what they are worth (before, `--spots 3` cost 2.8 points because it had never seen them).
At the end the starting net and the last two on the same 10,000 deals (seed 960000000), with 1 and with 3 other spaces: lines `==== wN, K other spaces`. To check: does the score rise, and does K = 3 now beat 1? The rounds' own `eval` uses 1.
By hand after a stop: `run-exp improved nice -n 10 .venv/bin/python -u train/improved.py`. Not included: `--rescue`, placing all tiles of a plan together.

**Locks and cards (user's question, checked 2026-12-27):** a lock only limits the choice; cards are still bought for points. 300 paired deals, w30: buying as usual against buying nothing once a lock is known: VP when won 92.9 / 76.3, +16.6 +- 0.5, better in 290 of 295 games won both ways, no game lost after a lock.
**Flaw found, since fixed (see `proofs` above):** the page and its play-outs did not remember a known lock, they search for one again each time (play-outs width 10, page 40), so a certain win can be missed later and then lost: a plan marked certain won 99 of 100 play-outs. The proof was right: replayed on 200 decks it won all, and
play-outs that were given the lock (`p.held`, `p.held_hand`, `p.ever_held` in `Advisor::test`) won all 200. Fix: give play-outs the lock found, and let the page keep the last lock and carry it on with `Lock::adapt`. Offered to the user.

**Bundled sales (user's flag of 15:00, 2026-12-27), tested in a scratch copy, NOT in `src/` yet:** instead of opening a branch for every set of sales, a move that is k M€ short comes with each set of exactly k other cards sold for it (`offers()`); not for Helion (heat pays too), and passing in the last generation sells the rest.
560 positions from 40 games, limit 60,000: full search has 2.3 / 4.2 / 6.1 times fewer positions with 1-2 / 3-4 / 5-6 cards in hand (time 1.5 / 2.8 / 3.7 times less), too big 80 before, 36 now; plan's worth 34 better, 446 equal, 0 worse.
Beam in whole games: first 300 deals -0.75 +- 0.57 points; 1600 more (`sell-bundles`, seed 981000000, done): score -1.180 +- 0.253, VP when both won -0.307 +- 0.095 (bundled minus old). Code: `data/bundles/solo_bundles.cpp`.

**Purchases are compared through one plan each (user's flag "check fishes", 15:10, 2026-12-27), since fixed:** `Advisor::choices` played out each set only with the net's favourite plan after it, and compares several plans only for the winning set. In the flag (Tharsis, generation 2) Comet + Fish + Import of Advanced GHG beat the same without Fish by 2.6 +- 0.3 VP (400 paired games), though Fish was played in 38 of 400:
without Fish the net's favourite plan was a bad one (Corporate Stronghold). With the same plan (Import of Advanced GHG, Electro Catapult, pass) Fish costs 1.35 +- 0.29 VP; best without Fish 104.9, with 103.3. Fix: play out the best 2 or 3 plans of each of the top sets. Early Fish in 600 other games: bought 5 of 87 times in generations 1 to 7, never played.
Two-ocean cards (Lake Marineris, Ice Asteroid, Giant Ice Asteroid): only the first ocean has other spaces tried; the second goes to the fixed rule's space. The order does not matter, the pair does.

**Added late 2026-12-27 (user's rules; page is `mars-advisor-10`), all in `src/` but `build/solo_gpu` not rebuilt since 14:36:**
- Dead cards (`Player::dead`: limit passed even with every slack that may still come; never with Mars University at hand): not bought, taken for nothing only if nothing better is offered (`pointless`), sold at once before anything else (`narrow`). 300 paired deals: +0.017 +- 0.012.
- Page purchases: the best 3 plans of each set (2 in generation 1) are played out a little, the best 6 more. The Fish flag now gives Comet + Import of Advanced GHG without Fish.
- Page remembers proved wins (`proofs`, `remember`, `carry`), and play-outs get them. A restart of the server forgets them.
- Page shows each sale right before the paid move that needs it (`sell_late`), dead cards first. The search itself still sells first (see bundled sales).
- No greenery of 23 M€ while plants can be converted, unless Electro Catapult may still want them (`narrow`): 800 paired deals -0.04 +- 0.10, neutral; NOT yet in the page's binary.

**Tiles in hindsight (user's idea, 2026-12-27):** `solo hindsight` (`src/solo/hindsight.hpp`, run `hindsight`, data and `table.py` in `data/hindsight`) replays finished games of w30 with the same cards, moves and order and looks for better spaces, knowing the whole game. See the table: `python3 data/hindsight/table.py data/hindsight/*.txt`.
Gain about 0.5 VP with every payment kept possible, about 1.1 when 30 M€ may be borrowed. Check: scrambled tiles (7 to 8 VP lost) were repaired to within about 1 VP of the real game, so the search misses some and the true limit may be 1 or so higher. Not covered: when to place, other numbers of tiles, plans that would follow from more M€.
So a tile net has little to win; "where" is nearly solved, "when" is not measured. Plants-first rule for greeneries (800 deals, -0.04 +- 0.10, neutral) goes on the page at its next restart.

**Page corrections (user, 2026-12-27), on the page:** click a tile of yours, "Remove this tile" (event `untile SPACE`): also takes back the space's bonus, the M€ for oceans beside it, the Tharsis city income, and the ocean / oxygen / 8% temperature step with its TR; not what other cards gave for it.
Click a card under "In play" to put it back in the hand or remove it (`hold`, then `drop`); "Correct the hand" also takes back played cards and events (`hold`): tags, card points and resources on it go, numbers and tiles stay for the user to correct. Checked on all flagged games: 127 tiles, 116 cards, and the page in Node with a stub page (not in a browser). Neutral tiles cannot be removed.

**VP estimates are too low early (checked 2026-12-27, done):** `run-exp vp-bias`, files in `data/bias` (`bias.py`, `an.py`, `bias.jsonl`), w30 with `--lock 10 --spots 1`, seeds from 777000001.
- Final VP minus the net's guess, won games, at the start of generation 2 / 5 / 8 / 11 / 14: page play-outs (`--buy 0`, 2000 games) +0.9 / +1.2 / +0.8 / +0.6 / 0.0; training play (`--buy 2 --grow 2`, 2000) +2.7 / +2.7 / +1.8 / +1.2 / +0.1; strong play (`--full 30000 --width 60 --buy 8`, 500) +3.0 / +3.2 / +2.4 / +1.5 / +0.1. One game varies by +- 7 VP at generation 2.
- Same decks: training play beats the page's play-outs by 2.25 +- 0.13 VP (both won), 3.48 +- 0.30 score; strong play beats them by 2.8 +- 0.3 VP. The play-outs in `Advisor::test` use `buy = 0`. Offered: `buy 2, grow 2` there too. Not decided.
- Flag of 14:17 (last ocean on the space with a card): the user was right, the page never tried that space (`--spots 1`). Offered: place all tiles of a plan together, exact points in the last generation first; then self-play with varied placements. Not decided.

**Open:**
- Small: Adaptation Technology still in hand does not count in the heat and plant rule (played, and Inventrix, do). Viral Enhancers' choice (plant or resource) is still made by the engine. The waiting rule still has the margin of 3 points; "never wait for unseen cards" was suggested, not decided.
- `solo check` needs `--convert 0`: otherwise the brute force lacks the rules on passing and reports many missing ends (84,499 of 1.76 million; with 0: 47 of 1.57 million, before today's changes 27).
- **Next training (user's idea, built, not started): `--rescue WIDTH`** in self-play and `train/solo.py`. Self-play without locks at full speed; a lost game is searched backwards for its last lock and played again from there on the same deck with locks kept.
  Both endings are learned; positions before the lock get the win. Test with w30, 1200 games, width 40: 58 lost, 24 had a lock, all 24 won when played again (79.4 VP). Rebuild `build/solo_gpu` first. Compare with the lock training. Ask the user before starting.
- Ideas agreed with the user, not started: train on the difference between two choices played out on the same decks (waiting, cards left out), instead of the margin of 3 points; list all draws in the last generation.
- The net undervalues slow cards such as Herbivores (4 points in the user's flag). Idea, not started: count the points of a fixed plan to the end of the game exactly (as the lock search does for the win) and use that to compare plans, also in self-play.
- Event cards that the best plans leave out are still not played out on the page.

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

**Older state (2026-12-26, about 21:00).** Goal is now **points if won, 0 if lost** (user). The user has stopped playing the example game.
- **Running: `solo-score`** (`runs/solo-score.log`), self-play for that goal, approved by the user as a 30 minute trial: `run-exp solo-score nice -n 10 train/solo_score.sh 30`, folder `data/solo_score`,
  w0 = `data/solo_full/w5.bin`. The same command goes on after the last finished round. Wait with `runs wait solo-score` in the background.
  Check `eval: ... score` per round against the starting net with the same settings: **score 53.20, 72.45% wins, 73.4 VP when won**. The question: does the net learn to value point cards (VP when won up, wins not down)?
  Settings `--buy 4 --full 3000` were chosen for speed only. Not a long run: ask the user before one (the 8 hours were never approved).
- **Page** (2026-12-27): `run-exp mars-advisor python3 web/server.py`, http://127.0.0.1:8765, rebuilt, plays with the newest net of `data/solo_night` (w30); `--net FILE` for another one with 1118 inputs.
- **Advisor changes (2026-12-27):** corporations are typed like cards; after taking a recommended set the plan already found is shown at once (`plain ` question, button "Compare other plans"); options of cards are named (Extreme-Cold Fungus: take 1 plant);
  moving a tile onto a space with cards now asks for them also while an offer is open (they were dropped before);
  the last greeneries are shown at the end (`last_greeneries()`; they were always counted) and now feed Herbivores;
  payments with steel, titanium or Helion's heat are shown (`payment()` in `cardgame.cpp`, the engine's fixed rule: metal first without waste, titanium before steel, then M€; it never saves metal);
  full search up to 3,000,000 positions (200,000 per set of cards) and `--spots 1` in search and play-outs. The page had no `--spots` before, though training used 1: worth about 4 points in quick play (79.9 to 84.0, 1500 deals); 3 is no better.
- **`--convert` (user's rule, `must_convert()` in `src/solo/solo.cpp`)**: 1 = never end a generation with 8 heat unless the step shuts out a card in hand or unseen by its highest temperature (steps 6, 8, 9, 10, plus slack), not for Helion; 2 = the same for plants to greenery (not with Herbivores in hand); 4 = never leave a pure-gain card action unused (Extreme-Cold Fungus, AI Central, free animals and microbes; not those that raise a parameter): +0.12 +- 0.03 points on 8,000 deals; default 7 = all.
  Exceptions for greenery: also while Herbivores is in hand or can still come (user). Where an exception leaves waiting open, it must look `--proof` points better (default 3; user's idea of a burden of proof). `solo delays` replays such choices both ways on the same decks:
  1000 games, the net claimed +0.88 (heat, 745 cases) and +0.71 (greenery, 1169), waiting really gave -0.41 +- 0.18 and -0.50 +- 0.20, with no sign that larger claims come true. In whole games (4000 deals) margins 1, 3, 100: +0.12, +0.20, +0.24 +- 0.20, so not proven there.
  The page tries every placement of up to three last greeneries; the engine's quick rule missed 14 points in 1236 games.
  Paired on w30, quick play: heat +0.44 +- 0.10 points, greenery +0.17 +- 0.07 (16,000 deals), both +0.70 +- 0.15 and wins +0.6 +- 0.2% (8,000). Also for self-play once `build/solo_gpu` is rebuilt.
- **Points 10 times lighter (user's idea), 2026-12-27, `train/light_points.py`, log `runs/light-points.log`, done**: 1% of winning worth about 10 points instead of 1: `--vp 0.1 --base 83.8`. 4 rounds of 80,000 games each from w30 with today's rules, last two nets on the same 10,000 deals:
  light w33 96.07% / 85.83 / 89.3 (wins / score / VP when won), light w34 92.49 / 81.13 / 87.7; usual w33 95.96 / 89.30 / 93.1, usual w34 95.68 / 89.23 / 93.3; usual nets played light 96.08 / 86.71 / 90.2 and 95.51 / 86.40 / 90.5.
  Light nets swing from round to round (2000 deals: 97.05, 94.85, 95.35, 92.05%). Before training, w30 with the light weights only, 4000 paired deals: wins +0.20 +- 0.31%, score -2.59 +- 0.26. The user does not want the test that bans single cards.
  Fresh deals (20,000, seed 940000000, no locks), wins / score: light w31 96.78 / 87.44 (picked after seeing results; the gain held), light w33 96.01 / 85.88, w30 96.07 / 89.35, w30 played light 95.91 / 86.62, usual w31 96.04 / 89.45, usual w33 96.19 / 89.65. So one good net, not steady progress.
- **Locks (user's idea), `src/solo/lock.hpp`, `--lock WIDTH` (10 in play, 0 = off)**: a plan that terraforms by gen 14 with the known cards and standard projects, whatever comes up (an unknown card counts as the 1 M€ it sells for). Once there is one, play only takes plans and purchases that keep one, else follows it. A found plan is a proof; none found proves nothing.
  `solo locks --seeds FILE --limit WIDTH` looks for them at the start of each generation of played games. Light w31: 47% of the lost games of CrediCor, Ecoline, Helion, ThorGate had one (width 200), 29% over all corporations (width 40); 59% of won games had one in generation 1. All plans replayed on the real decks.
  `eval` prints how often locks decided and "games lost after a lock", which must be 0.
- **`--hold 1` (user's rule, default)**: no card is sold unless its money is used before the next cards are seen (`keep_unsold()`; for Helion not if it would cost heat): score +0.57 +- 0.12, wins +0.3 +- 0.15% (4000 paired deals).
- Both together on w30, usual points, 6000 paired deals: wins +1.9 +- 0.2% (about 98.0%), score +1.53 +- 0.16, none lost after a lock. Self-play costs about twice the time with locks.
- **DONE, result above (2026-12-27): `run-exp lock-training nice -n 10 .venv/bin/python -u train/locks.py`**, log `runs/lock-training.log`; the same command goes on where it stopped. 3 rounds of 80,000 games each for `data/solo_lock_usual` and `data/solo_lock_light` from w30 with `--lock 10`, then the last two nets and w30 on the same 10,000 deals (seed 950000000). Question: do wins learned with locks help further? See the lines `==== ... points`.
- Page, after the user's Herbivores flag (net 4 points too low on it, never played out): for each card in hand that the net's best 6 plans leave out, its best plans with up to three different sets of cards are played out too (6 more at most; not events).
  The turn shown after the best purchase is now picked by play-outs among its plans as well (about 4 s more). On the flag: 106.6 to 108.7 points. Not in self-play or `eval`, where the net alone still judges.
- Last generation (user's rule, `plant_before_end()`): plants become greeneries before passing, on the spaces the end would use, never for fewer points; the space's bonus is then gained. BoardGameArena, where the user plays, counts Herbivores for greeneries after the end too, as the engine does.
- Page: a move of your own that places a tile (hand card or "Any other move") first asks for the space on the map (`places` in the answer, `deal_spaces()`); 798 placements checked. Only the first tile of a move; the rest can be corrected as before.
- Page: plans and purchases that keep a certain win come first and say "Win is certain" (search width 40); play-outs keep locks too. "Correct the hand" no longer suggests played cards.
- **Net**: 1168 inputs (128 numbers on the position + 5 x 208 cards), two hidden layers of 256 with ReLU, 4 outputs (win, missing steps, points, M€); 366,084 weights; no policy, all choice is by search.
- Next: greenery rule test (offered, not approved), steel or titanium shown on the page (flag 2), wider net, play-outs as training targets, tile placement.
- Nothing of this section is committed. Codex has finished; its files may be edited.
- Fixed from the user's play earlier: choice of bonus for Imported Hydrogen and others; the card box losing focus during a reveal.

**`solo-score` has finished** (old inputs, 10,000 games a round). Start, then each round, as wins % / score / VP when won: 72.45 / 53.20 / 73.4, 66.20 / 48.37 / 73.1, 72.80 / 53.58 / 73.6, 72.30 / 53.32 / 73.7, 71.90 / 53.45 / 74.3, 73.60 / 54.59 / 74.2, 73.30 / 54.67 / 74.6 (score +- about 0.8).

**New inputs and tile placement (user, 2026-12-26, built and tested, not trained yet):**
- Inputs 1326: the "playable" flag per hand card is gone (3 hand totals instead); new are 6 x 61 one-hot map inputs (own greenery, city, ocean, special, neutral city, neutral greenery) and
  4 numbers (city points now, room beside cities, most cities a greenery could touch, most greeneries a city could touch).
- `--spots K` (0 to 3, default 0): each tile also tries up to K other spaces (best for points, room, bonus). Only the first tile of a move; the Tharsis starting city keeps the fixed rule.
  Hook: `placing` in `game.hpp` (no effect unless active; `game.cpp` is shared with the cardless solver). With 0, 1000 games were the same as before.
- `deal_vp` now also tries the last greeneries beside cities and counts the better way: 54 of 1000 games gained, 60 VP in all.
- `train/new_inputs.py OLD.pt DIR` converts a net; w5 converted is `data/solo_map/w0.bin`. **Old nets do not load in new builds** (`build/advise` was rebuilt on 2026-12-27)
  (`--net data/solo_map/w0.bin` works). `train/solo.py` keeps the inputs of the folder's w0.
- 200 games with the converted net: spots 0, 1, 3 won 74, 76.5, 72% (+- 3): no difference seen; the net has not learned the map yet.
- `solo check` on 40 games: 239 of 1.42 million end points missing without spots, 211 of 1.50 million with 3. Not looked into; a higher rate than noted below, other games.
- **Audit by leaving inputs out** (saved games of `data/solo_full`, 3 seeds, held-out win loss): all 0.297, without "gone" cards **0.281**, without flags and gone 0.279, without flags 0.296 (1 seed). The gone cards help memorising.
  1 seed each: without counters 0.296, without the one-hot generation and parameters 0.323, hidden 64 0.302. **User: keep the gone cards** (part of the game state), the counters, the one-hot inputs and hidden 256; more games per round in the overnight run.
- **Points and M€ are now learned from won games only** (`--won-points`, always on in `train/solo.py`): the search multiplies them by the chance to win. Before, lost games counted too (58.5 VP against 66.7).
  On saved games, 2 seeds: VP error in won games 2.45 to 2.22, bias -0.78 to -0.22; error of win x points unchanged (20.4 to 20.3).
- **Gone cards, tested in play** (user leaned to dropping them for now; decision open again after this). All refitted on the 120,000 saved games, points from won games only, 1000 test deals, old binary:
  from w5 with everything **77.3% wins, score 57.4**; without the flags 77.0%, 57.6; **without gone 45.5%, 34.1**; from random weights with gone 15.8%, without 24.4%. Held-out loss (0.32, 0.32, 0.32, 0.31, 0.30) does not predict play.
  w5 relies on gone; a fresh net does better without. Both are ready: `build/solo_gpu` and `data/solo_map` without, `build/solo_gpu_gone` and `data/solo_gone` with (`DIR=data/solo_gone GONE=_gone` before `train/solo_map.sh`).
  Inputs are now 1118 without and 1326 with gone; 600 training steps a round.
- **`solo-gone` was stopped by the user after round 2** to restart it faster; rounds 1 and 2 are kept in `data/solo_gone` (full 3000, width 30: start 58.52, w1 49.25, w2 **60.01**, 77.7% wins).
  Go on with: `run-exp solo-gone env DIR=data/solo_gone GONE=_gone nice -n 10 train/solo_map.sh MINUTES` (now beam width 20). Ask the user first. w2 with the new search: eval: won 77.35% +- 0.94 of 2000, score 59.48, missing 0.704, VP when won 76.9, 31372 evaluations per game.
- **Restarted from round 2 for a 30 minute trial (user, 2026-12-26 late evening)**, beam width 20, name `solo-gone` (see `runs`). Compare each round with **60.0** (w2, beam 20). A long run after it: ask the user.
- **`solo-gone-2` has finished** (with gone cards, beam 20), rounds 3 on, wins % / score / VP when won: 80.30 / 62.71 / 78.1, 82.90 / 65.53 / 79.1, 82.75 / 65.71 / 79.4, 85.65 / 70.21 / 82.0.
- **DONE: `run-exp solo-count env DIR=data/solo_count nice -n 10 train/solo_map.sh 480`**, started 2026-12-26 about 23:15, beam 20, log `runs/solo-count.log`, nets `data/solo_count/wN.bin`, begins with round 6.
  **Without the gone cards (user), only their number.** Start (w5 of `data/solo_gone` refitted by `train/drop_gone.py` on games 2 to 5): **61.33, 76.7% wins, 80.0 VP when won**; from random weights on the same games 26.4% wins.
  To beat: `data/solo_gone` w5 with gone cards **65.71, 82.75%** (w3 62.71, w4 65.53; later rounds in `runs/solo-gone-2.log`). Nets of `solo_gone` need `build/solo_gone_run`; `build/solo_gpu` has 1118 inputs now, without gone cards.
- More search with w13 (2000 deals, score against `--width 20 --buy 4 --spots 1` = 80.12): width 60 +0.47 +- 0.24, **`--buy 12` +1.67 +- 0.37** (3.2 times the positions), **`--spots 3` -2.76 +- 0.41** (the net has not trained on those spaces). Buying is what the net judges worst.
- **DONE, night of 2026-12-27 (user is asleep, back 8 to 10, asked for these experiments and leaves the decisions open): `run-exp solo-night nice -n 10 .venv/bin/python -u train/night.py --until 07:50`**, log `runs/solo-night.log`; the same command goes on where it stopped.
  From `data/solo_count` w16 (82.64 on the 2000 usual deals with the new purchase search; 81.29 with the old), 9 rounds of 80,000 games each: `data/solo_control`; `data/solo_gift` (`--gift 0.3`: in 30% of games one random
  offered card must be taken and is never sold; the user said 10%, raised because a card would get only some 40 tries a round); `data/solo_nosale` (`--no-sale`: no selling in self-play, user's idea to teach long-term value of cards).
  Judged by the mean of their last three nets on 6000 fresh deals with the usual play. The best goes on in `data/solo_night` with every change that beat the control, 160,000 games a round. Differences below about 0.7 are noise.
  `solo-count` (40,000 games a round) went from 74.2 (round 6) to 81.9 (round 15), 81.3 (round 16); `solo-count-2` was stopped after minutes for this.
  **Result** (score, mean of w23 to w25 on 6000 fresh deals, start 82.58): control 86.51, gift 86.30, no-sale 86.18: no measurable difference. Both changes off.
  Then five rounds of 160,000 games from the control: `data/solo_night/w30.bin` **88.09, 95.27% wins, 92.5 VP when won** on 10,000 deals (its start w25 86.82, 95.41%). Points still rise, win rate has been flat since w25.
  Cards per game, bought/played/sold (300 deals from 900010000): w16 15.0/12.7/2.3, control 16.4/14.1/2.1, gift 16.9/14.3/2.6, no-sale 18.4/15.3/3.0, w30 17.4/14.7/2.6. w30 buys 28 of 208 cards in under 3% of offers (control 38, gift 18, no-sale 19).
- **DONE (2026-12-27, 07:35): `run-exp solo-forced`**, log `runs/solo-forced.log`, about 40 min: w30 on 100,000 deals from 910000000, with and without one forced random card it had declined (`eval --gift 1`, output `data/forced/gift{0,1}.txt`: seed, corporation, missing, VP, M€, card id, generation).
  To check: per card, the paired difference in score (VP if won, else 0). A card that gains points when forced is wrongly declined.
  **Result:** a forced declined card costs 1.81 +- 0.05 points (wins 95.26 to 94.15%), 2.8 in generation 1, 1.1 in generation 12. No card reliably gains (about 480 tries per card, +- 0.6); of the almost never bought: AI Central -2.1 +- 0.6, Research -2.7 +- 0.6, Anti-Gravity -0.1 +- 0.6.
  This holds for how the net itself plays the card afterwards, not for perfect play. **Steelworks -6.2 +- 0.8, Ore Processor -6.1 +- 0.8, Pets -5.8 +- 1.0** lose more than the typical declined card, though they need not be played: perhaps the net overrates using them. Not tested; idea: ban each card from play and compare.
  Scripts copied to `data/forced/forced.py`, `cards.py` (paths inside point at a scratch folder).
- **Buying (user's idea), `--grow K --grow-first L`**: search no card and each card alone, then up to K (first ten cards: L) larger sets by the sum of what their cards add alone, plus the net's top `--buy`.
  2600 offers of four with all 16 sets searched: the best has 0, 1, 2, 3, 4 cards in 32, 42, 21, 5, 0.5%; 35% of the best sets of two or more hold a card that alone is worse than nothing.
  Points lost against the best, searches: net top 4 0.37, 4.0; net top 8 0.03, 8.0; this with K 2 and top 2 0.05, 5.7. In play with w13: `--buy 1 --grow 1 --grow-first 3` +1.35 +- 0.43 at 1.3 times the positions; `--buy 8` +1.46 at 2.1 times.
- `train/solo_map.sh` now uses `--buy 2 --grow 2`, 80,000 games and 1200 steps a round (`GAMES`, `STEPS`); the running copy of `solo-count` still has the old settings unless noted here.
- Why: fresh nets trained on rounds 3 and 4, tested on round 5, 3 runs, win loss: with gone cards 0.229, without 0.215, only the number 0.213. Swapping them between games moved the win chance of w4 by 17 points: it leaned on them.
- **Speed (2026-12-26)**: the beam scored positions one by one on the CPU (65% of the CPU time). Now a whole layer goes to the GPU, and the search made while buying is reused. Games identical (120, CPU).
  Self-play alone on the machine, w2, 1000 games: old 30.0 games/s; new with full 3000 80.7; beam only (`--full 1`) width 30 90.7, 15 134.4, 10 163.7. Beams now also get the exploration noise.
- **Full search against beam only**, 1000 deals, net w0, score against full 3000 with width 30 (57.44): beam 60 +1.26 +- 0.47, 30 +0.26 +- 0.42, 15 -0.29 +- 0.55, 10 -0.64 +- 0.61.
  Again with w2, 2000 deals, score (against 15), self-play games/s: 15 59.29, 134; 20 60.01 (+0.72 +- 0.30), 113; 25 59.92 (+0.64 +- 0.34), 99; 30 59.76 (+0.48 +- 0.34), 91; 60 60.65 (+1.36 +- 0.37), 58.
  Width 30 prunes a position that could still reach a best plan in 2.7% of prunes, and misses the best plan in 2.6% of turns: moves mostly commute (93% of pairs possible in both orders), so another order survives.
  `solo beams` compares found values.
- Later: two runs from scratch, with and without gone, for the same time. The version without gone, not started: `run-exp solo-map nice -n 10 train/solo_map.sh MINUTES` (40,000 games a round, `--spots 1`, folder `data/solo_map`). Not beside `solo-score`. Ask the user before starting.

**Found from the user's game (2026-12-26, later):**
- *Building Industries bought, sold a generation later.* Purchases were judged by the net alone, with no search. Now `--buy K` (`src/solo/solo.cpp`) searches the turn after each of the K best sets
  (user's idea too; 16 = every set of four cards). 2000 fixed deals, w5, `--full 30000`: **70.75% with `--buy 0`, 79.0% with `--buy 8`**; **79.80% with `--buy 16`**. Those runs predate the rule
  that drops a set when the plan sells one of its cards before anything new is known (`sells_any`). About 15 times the CPU per game (CPU eval, 2.7 s against 0.17 s in the search). Off by default: **self-play and training do not use it yet**.
- *Greenery not placed (first line of `web/flags.jsonl`).* The net guessed 47% for power plant and 44 to 47% for the greenery plans; played out 1500 times each: Comet + greenery 76.5%, greenery 69.5%, power plant 65.9%.
  The page now plays every plan and set out on shuffled decks for 4 s (`test GAMES ` before the game, `kSeconds` in `src/solo/advisor.hpp`; at least 20 decks) and ranks by that. Steps within a plan reuse its result (`followed()` in `web/app.js`), undo is cached, and a question overtaken by a newer one is dropped. Play-outs use the net with quick search and `--buy 0`.
- **New goal (user, 2026-12-26): points if won, 0 if lost**, instead of win first and points only once Mars is terraformed (that gave points no worth until then, and a jump for finishing early).
  `--vp 1 --missing 0.2` in `src/solo/solo.cpp`. 2000 fixed deals, w5, `--buy 0`: 70.8% wins either way, VP when won 69.0 to 71.6, mean score 48.9 to 50.7 (+1.8 +- 0.5); small weights (0.0005 to 0.004) gain 0.5 to 1.2.
  **Together with `--buy 8` no gain with w5**: old goal 78.65% wins, 70.9 VP when won; new goal 74.45%, 74.0 VP; score lower by 0.63 +- 0.58. More points per win, fewer wins: the net's estimates are too rough for the trade.
  `train/solo.py --score --buy K` trains for the new goal.
- Open, second line of `web/flags.jsonl`: the page should say when a card is paid with steel or titanium.
- Offered to the user, not yet approved: a rule never to pass with a greenery (or 8 heat for a temperature step) available unless a hand card needs the plants or low oxygen; measure on the 2000 fixed deals.
- `tools/card_fate.py GAMES [show options]`: share of bought cards played or sold. `--buy 0`: 19% sold at once.
- Ideas, not tested: play-out results as training targets; games without cards mixed into training (user asked; the warm net came from the ideal-luck card games, there is no net for play without cards).

- `src/deal.*` the game on a real deck (wraps the card engine; also all points and extra microbes/animals), `src/solo/solo.cpp` self-play, eval, show, count,
  `train/solo.py` the loop, `train/solo_net.py` the net (win, missing steps, VP, M€), `tests/test_deal.cpp`. Commands: `NOTES.md`.
- Trial, 10 rounds of 15,000 games without search, one run each, 5 to 6 minutes: from scratch 15.1%, warm start from `data/alpha_net.bin` 24.7% (4000 fixed deals).
- Same nets with search within the generation (`--width 30`), 2000 other deals: 52.1% and 57.2% (+- 1.1). Width 1000 gives 57.2% against 54.8% at 30 (scratch net, 600 deals, within noise).
- Simplification left: tiles go to the top-ranked space.
- **Full search** (user's idea; `--full L` in `src/solo/solo.cpp`): every position up to the next draw or the end of the generation, transpositions merged,
  dominated ones dropped (same cards and board, at least as much of everything; for Helion heat, and M€ + heat). Over L positions it falls back on `--width`.
  About 15 searches, 23,500 positions and 11,800 scored end points per game; 0.4 searches per game over 30,000. Sizes per generation: `build/solo count`.
  `build/solo check` compares with brute force: of 5.7 million end points 248 not covered; those looked at differ by 1 metal against 2 or 3 M€, or 1 M€ (how a payment is split).
  With the present net it wins as often as width 30 (57.2% and 57.2%): the net is the limit, not the search.
- **Advisor page** (user, 2026-12-26: to look for holes in the play): `run-exp mars-advisor python3 web/server.py`, then http://127.0.0.1:8765. `web/` is the page,
  `src/solo/advisor.hpp` the engine side (whole game as a list of events, so undo is dropping the last). Takes the newest net of `data/solo_full`. Positions flagged by the user, with notes:
  `web/flags.jsonl`: **read it**. Tested in Node with a stub page, never seen in a browser. Clicking a plan plays tiles on the engine's top-ranked space; the user can move them.
  `make build/advise` after engine changes, then restart the page.
- **Choice of target** (user, 2026-12-26): Imported Hydrogen, Large Convoy, Local Heat Trapping, Imported Nitrogen, Ammonia Asteroid, Eos Chasma, CEO's Favorite Project and the
  two fungi now offer every choice as its own (negative) move, `choosers()` in `deal.cpp`; before, a fixed rule chose. Nets w1 to w5 were trained before this; w5 scores the same with it
  (70.65%). Tile placement is still fixed.
- `solo check` exits 1 on larger samples (710 of 11.3 million end points, seeds 900050000+): those looked at are splits between metal and a few M€; none involve the new choices, and the old rules give the same misses.
- **Codex's optimisation** (`SOLO_SEARCH_PERFORMANCE.md`, with the overnight command): self-play about 141 games/s against 95, half the memory, same wins on the 2000 fixed deals.
- **GPU** (`build/solo_gpu --gpu 1 --threads 96`, `src/inference/gpu_value.cpp`), before that optimisation: about 120 games/s with full search, start-up included; hidden 512 about 94, 1024 about 73 (GPU about half used).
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
3. With a win: check it on every neutral setup (`layouts()` in `src/search/exact_search.hpp`), then simplify it to rules for playing by hand.
4. Without one: a gen 15 plan plus a few cards; that needs testing on many random deals.

## State
**`alpha-gpu` has finished** (round 30 of 30, log `runs/alpha-gpu-3.log`): mean gen 4.92 at width 4000, the same as round 25, so it was flattening.
The user runs the real solo mode on the night of 2026-12-26; the full-width run waits for another night (not both: memory).
Next training run: do the steps under "Before the next run" and the time classes ("Next", 3), add the five new records to the pool and the opening
Earth Catapult gen 1, Quantum Extractor gen 2, Anti-Gravity gen 3 to `make_jobs` (needs `--loose 1`: the strict mode only allows a card as the next move).

Another chat works on the cardless solver at the same time (`need.hpp`, `exact*`, `layout_search.cpp`, `scripts/run_ecoline14.sh`, `lean/`, their tests) and shares
this folder and branch (`main`); do not edit or commit its files, or stop its jobs (`curve*`, `exact`). Its jobs can take most of the CPU and memory: each
step of our loop waits for 4.5 to 6 GB free. No remote: commits exist only on this machine.
In git since this handoff: the pool and seed after round 30 (`data/alpha_pool.txt`, `alpha_seed.txt`), the net of round 30 converted for the freed setup cards (`data/alpha_net30.bin`) and of round 15 (`data/alpha_net.bin`), `data/w40.bin`, `cards/cards.html`,
our saved games, `viewer/`. The live files are in `data/alpha` (ignored). Left out: the PDFs, `IMG_5821.webp`.

## The training run
Beam search and training in turn (Gumbeldore recipe; no MCTS, in spite of the names). `train/alpha.py` is the loop, `train/alpha_net.py` the net,
`src/selfplay/az.cpp` the search (modes `import`, `search`, `export`, `lines`), `src/inference/gpu_net.cpp` the net on the GPU. Numbers and dates: end of `NOTES.md`.
- Each round: 960 beams of width 300 with varied openings, aims, weights and bonus cards; the best 150 games per corporation train the policy (each also in
  another legal order). Finishing time (48 classes) and VP learn from positions sampled in the beams, labelled by a width 20 beam from there.
- Ranking: old heuristic + 3 x log-probability - `mu` x predicted finishing time (mean of the best quarter). `mu` 100 is best so far.
- Aim (user's idea): one generation below the corporation's best, since round 13.
- Speed: about 180 s search per round. The GPU takes the net (fused fp16 batches); what is left on the CPU is game rules and beam bookkeeping.

Mean gen at width 4000, nothing forced, `mu` 100 (old net 7.92, with its best opening 7.50): round 5 **6.00**, round 10 **5.33**, round 15 **5.17**,
round 20 **5.08**, round 25 **4.92**: still falling.
Differences of about 0.2 may be noise.

In `src/selfplay/az.cpp` since the run started, **not in its binary** (`build/alpha_gpu_run`): UNMI's TR raise is always made last and passes at once, saved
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
2. If still improving: more rounds (`--iterations 60`). If flat: wider net (GPU time is mostly transfer, so it should cost little; `kHidden` in `src/selfplay/az.cpp`,
   `HIDDEN` in `train/alpha_net.py`), more variety in the beam, or a full-width run when the user is away.
3. **Do before the next run:** the time classes start at gen 4, and gen 3 games now exist, so they count the same as the best gen 4. Extend `kFirstTime` in `src/selfplay/az.cpp`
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
3. Tile placement search that records the chosen space: `spot_value` (`src/game/game.cpp`) gives 0 for steel and titanium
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
1. `run-exp ecoline14 ./scripts/run_ecoline14.sh`, **only when the user leaves**: one gen 14 search for each of the 220 final ocean layouts. Not started.
   At most 9-10 hours expected, up to 6.5 GB, 16 threads: not beside a training run. Memory at width 100,000 is untested. See `NOTES.md` for what to check.
2. If every layout runs dry: cities (`-DCITIES=3`, a larger table), more than 1 power plant (`E`), other neutral setups. Only then is gen 14 ruled out.
3. Helion: in the `Need` constructor of `src/search/need.hpp` raise `kPower` 9 to 14 and `kHeats` 32 to 64 (2.5 GB instead of 0.9 for gen 14).

- **Helion**: past 31 heat the table paid for a temperature step and 8 M€ as well, and power plants past the cap paid all their heat at once.
  Slack at gen 14 with (plants, heat tracked): (9, 31) 20, (14, 31) 15, (9, 47) 9, (14, 63) **-4**. Checks at (14, 63): known gen 15 game never negative,
  84,864 positions of random games 0 bad, 110,478 endgames 0 wrong. Measured before the joint tile money below, which can only lower the slack.
- **Joint tile money** (user's idea, in `need.hpp`): `Tiles::money[w][k]`, the most w oceans and k land tiles can pay together; a tile pays the increase.
  Ecoline's slack 14 to 10; no other bound that was run again changed. All saved games, 440,231 random positions and 70,716 endgames clean. Not covered by the Lean proofs (`limits_valid` is about separate limits).
- **Plant/money curve** (user's idea): the same per number of plants collected, with that number in the state. 10 to 7 (exact value between 7 and 13). The curve agrees with a second method on all 11,520 entries.
  Not letting oceans pay for older greeneries: only about 1 more, not worth it.
- **`src/search/layout_search.cpp`**: fixes the final nine oceans, uses the curve for that layout, and credits a position only with what the free spaces can still pay (`owed`).
  Every cut is safe within its limits: no cities, at most 1 power plant, usual neutral setup. "RAN DRY (nothing cut)" is an answer; `FEW` above 0 is for finding wins only.
  Modes `find` (depth first), `beam` (by generation; `RANKS`: 0 slack, 1 time-aware as in `az.cpp`, 2 both, 3 as in `main.cpp`), `replay`, `check`.
- Results: gen 15 control found at width 400 by all four rankings in seconds (`lines/cardless/deadline/1_gen15_nocity_*.txt`). Gen 14: nothing on the 28 layouts with
  slack 4 to 7 (best one at width 4000, the others 1000, choices cut). Three low-slack layouts tried ran dry in seconds. 139 of 220 layouts have negative slack in a cut-down table; the script checks all again.
- Memory: a Helion or UNMI table for gen 14 takes about 0.9 GB. Put `ulimit -v` around searches and tests: one test used 8 GB and was killed.

- `src/search/need.hpp`: backward DP, least money needed per position (flat arrays). Slack = money - need; negative
  slack is a proof of failure. Caps on power plants and cities matter a lot: too low is valid but weak.
- `src/search/exact_search.hpp`, `build/exact corp T width threads alpha seconds layouts out spaces early`: forward search with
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
- `src/`: `board`, `game` (cardless rules), `cardgame` (cards), `cards_data.cpp` (generated from `cards/cards.html`),
  `az.cpp` (selfplay, imitate, beam), `bound.cpp`, `main.cpp`. `NOTES.md`: run log. 

## Known gaps
- "1 VP per Jovian tag" not scored; reshuffles not modelled; card tiles go to the top-ranked
  spot only; some special-tile restrictions loose.
- Kelp Farming confirmed in the app. Other cards were compared with `cards/cards.html` only.
