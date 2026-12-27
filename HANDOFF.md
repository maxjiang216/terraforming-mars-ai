# Handoff (2026-12-26, night)

## Goal
Solo Terraforming Mars, "ideal luck": player picks all randomness, game must stay a legal
possible game. Minimise the generation Mars is terraformed; tiebreak VP. Any corporation
(no Beginner). Engine in C++. User checks card data against their phone app.

User decisions: rulebook over the reference implementation; loose reading for tiles that
cannot be placed (strict version if a best line exploits it); VP can be rough for now; keep plants
and heat separate in bounds. **Full-width (30000) searches only overnight or when the user takes a
break**; narrow ones (up to width 4000) while they work, and nothing heavy beside a wide run (15 GB RAM).

The user wants cards tried as complements to good things, not forced alone; steel and titanium used whenever possible
(play matching cards after the metal arrives). The user approved
retraining the net (2026-12-26): new files, keep `data/w40.bin`.

## State
Nothing running for this part. Another chat works on the cardless solver at the same time (`need.hpp`, `exact*`, `lean/`, their tests)
and shares this folder and branch (`main`); do not edit or commit its files. Our part is committed: `src/`, `tests/`, `tools/`, `train/`, `Makefile`, notes.
Not in git: `cards.html` (source of `src/cards_data.cpp`), `data/w40.bin`, `lines/`, most of `certificates/`, `viewer/`, `run_*.sh`. Leave the two paper PDFs out.

- The beam is 6 to 7.5 times faster than this morning, same games. `build/az` and `build/az_full` are the current build.
- Time-aware ranking (user's idea) `--target 6 --exact-hash 1 --lambda 3`: width 4000, nothing forced, mean gen 7.92 against 8.83
  (10 corporations faster, 0 slower). With the best opening forced: 7.67 against 7.50, no gain. With only Media Group and Aerobraking forced
  in gen 1: 7.75, Teractor gen 6.
- Earth Catapult forced in gen 2, 3 or 4 on top of that: no gain. Interest rate on money (`--growth`) and limiting the net (`--floor`): worse.
- `grow-media-2`: Earth Office and Sponsors added to Media Group and Aerobraking: Teractor gen 6, seven others gen 7; not audited.

## Next: train a new net on fast games (approved)
Why: `w40.bin` has only seen gen 9 or slower. It gives Earth Catapult a probability of about 0.0001, and one generation moves its value by only 0.03 of
a 0 to 1 scale, which may be why ranking by value did badly. Hand-tuning the ranking looks close to its limit.

Plan, not started:
1. **Data.** Seed: 1,305 different saved games of gen 6 to 8 replay on the current engine (12, 318, 975); 63 older ones do not, skip those.
   They share a few forced openings, so generate more: `imitate` in `src/az.cpp` runs an unguided beam with random weights; give it the net,
   `--target` (5 to 8) and random forced openings. A width 300 game takes roughly 0.6 s on one core. Keep the best games per corporation, not all.
   Store the finishing generation and VP separately, not `outcome()`. More data from the same game: other legal orders of its plays (AlphaTensor swaps actions).
2. **Net** (`train/train.py`, `Net` in `src/az.cpp`): same input and policy, but two value heads: a distribution over the finishing generation, and VP.
   Late cards (190-207) then get trained, so `late_prior` turns itself off. New weights file and format; `w40.bin` must still load.
3. **Search**: rank by the predicted finishing generation, optimistically (AlphaTensor averages the top quarter of its predicted outcomes), alone and mixed with
   `heuristic()`. Policy as now, lambda 3 first.
4. **Loop**: beam with the new net, keep the best games, train, repeat (the Gumbeldore recipe, arXiv 2403.15180).
5. **Judge** at width 4000 on all 12 corporations. To beat: 7.92 with nothing forced, 7.50 with the best opening. Hold out whole games, not positions. Audit all games.
   Differences of about 0.2 gen in the mean may be noise.

Also read: AlphaDev has separate value heads for its two goals and reports a large gain (`alphadev.py` in google-deepmind/alphadev is readable pseudocode).

## Later
1. **Full-width run, only when the user is leaving or taking a break**: `run-exp full train/full.sh`, then `runs wait full`. A restart skips
   finished parts. The script does not use `--target` yet: add it as extra variants. Run time and memory at width 30000 not measured.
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

## Best results with cards (generation), all audited
| Gen | Corporations |
|---|---|
| 6 | Teractor (90 VP, `lines/beam_11_w4000_policy3_pairs_sci_media_aero.txt`; also `..._aero1_early.txt`, 90 VP) |
| 7 | CrediCor, Interplanetary, Helion, Inventrix, PhoboLog, Saturn, Tharsis, Ecoline |
| 8 | UNMI, ThorGate, Mining Guild |

All from width 4000 or less. Files: shown per game in the viewer data. Certificate: `certificates/teractor_gen6_science.txt` (older, 88 VP).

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
| Ecoline | 14 | 15 (**14 open**) |
| Tharsis | 15 | 16 |
| Teractor | 16 | 16 (matches bound) |
| Helion | 13 | 15 (14 open, start slack 20) |
| UNMI | 15 | 16 (14 ruled out by the table, short by 24 M€) |

Others, bound / found: Inventrix, Saturn 16 / 17; Interplanetary, Mining Guild 17 / 18; PhoboLog 18 / 19.
Solo deadline is gen 14: only Ecoline and Helion are still open.

**Next: find out whether Helion or Ecoline can win in gen 14** (user wants to discuss this first).
- The user's idea: use slack to *find* games, not only to tighten bounds. Not working yet for Helion.
- Quick mode finds no Helion win at 14, but it also misses the known gen 15 game (`lines/cardless/2.txt`), so that says nothing about 14.
  Control: `build/exact 2 15 1000 2 0.5 42 0 out.txt 4`. Slack of kept positions climbs to 60-70 and then falls; the known game mostly stays at 20-30.
  Likely cause (not shown): ranking by slack favours money that comes too late. Ranking by slack for one or two generations sooner (last argument, `early`) was not enough.
- Proposed first step: follow the known gen 15 game through the search and see in which generation it is cut, and by what.
  Then the same control for Ecoline 15, and only then 14.
- Other ideas: tile limits that depend on land tiles and oceans together (the DP pays Ecoline's early greeneries as if all 9 oceans were there);
  value spaces by what they open up; let the DP's own plan guide the search.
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
