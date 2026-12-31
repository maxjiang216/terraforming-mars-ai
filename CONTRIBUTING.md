# Contributing

Run commands from the repository root. Before opening a pull request, run:

```sh
make -j2 all test build/solo
python3 -m unittest discover -s tests -p test_solo.py
node --check web/app.js
```

Change the source card list in [cards/](cards/) or the rules in
[tools/gen_cards.py](tools/gen_cards.py), then regenerate the C++ data:

```sh
python3 tools/gen_cards.py
git diff -- src/game/cards_data.cpp
```

For search and training changes, record the seed range, checkpoint, and search
settings alongside the results. Put new local runs and model checkpoints in
`runs/` and `data/`. Link to reproducible results in the PR and keep large
generated outputs out of Git.
