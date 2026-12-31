# terraforming-mars-ai

Search and self-play agents for the board game *Terraforming Mars* (Tharsis map, base game and Corporate Era), with local web pages that advise during a real game.

- **Solo:** full-width search and a value net for the solo game, plus exact and bounded search without cards.
- **Two to five players:** an engine, a net trained by self-play, and an adviser page.
- **Proofs:** Lean checks in `lean/`.

This is a personal, unofficial project, not affiliated with the game's publisher. Card names and texts belong to their owners.

## Requirements

- Linux and a C++20 compiler (developed with g++ 13)
- Python 3.13, with the packages in `requirements.txt`
- An NVIDIA GPU with CUDA for training and the GPU builds
- Node.js for the page tests (optional)
- Lean for the proofs (optional)

```sh
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
```

## Build and test

```sh
make          # cardless solver and bounds
make test     # engine tests
make advise   # solo adviser on http://127.0.0.1:8765
make lean     # check the proofs
```

Other targets (`build/duel`, `build/table`, `build/solo`, ...) are listed in the `Makefile`.

## Advising a game

```sh
python3 web/server.py --net NET            # solo, port 8765
python3 web/server.py --duel  --net NET    # two players, port 8767
python3 web/server.py --table --net NET    # three to five players, port 8768
```

Each mode needs its program built (`build/advise`, `build/duel`, `build/table`). Trained nets live in `data/`, mostly outside git, so a fresh clone has to train its own.

## Layout

| Path | Contents |
|---|---|
| `src/` | engines and searches (C++) |
| `tests/` | C++, Python and JavaScript tests |
| `train/` | self-play and training scripts |
| `tools/` | code generators, checkers, game inspection |
| `web/` | adviser pages and their local server |
| `viewer/` | static viewer for recorded games |
| `cards/` | card list, the source of `src/cards_data.cpp` |
| `data/` | the few nets and game pools kept in git |
| `lines/`, `certificates/` | recorded solutions |
| `lean/` | proofs |
| `scripts/` | long search runs |
| `runs/` | run logs (ignored, apart from a few experiment scripts) |
| `docs/` | working notes |

## Documentation

- [docs/HANDOFF.md](docs/HANDOFF.md): solo state and results
- [docs/DUEL.md](docs/DUEL.md): multiplayer state and results
- [docs/NOTES.md](docs/NOTES.md): run log
- Performance work: [solo](docs/SOLO_SEARCH_PERFORMANCE.md), [no luck](docs/NO_LUCK_SEARCH_PERFORMANCE.md), [two players](docs/DUEL_SPEED.md), [three to five](docs/TABLE_SPEED.md)
