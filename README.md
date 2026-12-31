# Terraforming Mars AI

[![CI](https://github.com/maxjiang216/terraforming-mars-ai/actions/workflows/ci.yml/badge.svg)](https://github.com/maxjiang216/terraforming-mars-ai/actions/workflows/ci.yml)

An unofficial research project for solo play on the Tharsis board in
*Terraforming Mars*. It includes cardless search and lower bounds, a solo agent
that learns from self-play, a local browser adviser, and Lean proofs.

## Quick start

On Linux, install Make, a C++20 compiler, and Python 3. Run from the repository
root:

```sh
make -j2
./build/solve 2000 2 0
make -j2 test
```

The solver arguments are beam width, placement choices, and corporation index.
This example searches a cardless game for corporation 0.

## Solo adviser and training

Build the CPU adviser and pass a compatible solo checkpoint stored under
`data/`:

```sh
make build/advise
python3 web/server.py --net data/solo_warm/w0.bin
```

Open <http://127.0.0.1:8765>. The checkpoint path is an example. For training
commands, checkpoint details, and CUDA build requirements, see the
[solo handoff](docs/HANDOFF.md).

## Repository map

| Path | Contents |
| --- | --- |
| [src/game/](src/game/) | Board, rules, cards, and deals |
| [src/search/](src/search/) | Cardless solvers, bounds, and exact search |
| [src/solo/](src/solo/) | Solo search, evaluation, and adviser |
| [src/selfplay/](src/selfplay/) | Card-aware self-play executable |
| [src/inference/](src/inference/) | LibTorch GPU inference |
| [tests/](tests/) | C++ and Python regression tests |
| [cards/](cards/) | Card list used to generate the engine data |
| [train/](train/) and [data/](data/) | Self-play, model training, and tracked checkpoints |
| [web/](web/) and [viewer/](viewer/) | Local adviser and recorded-game viewer |
| [scripts/](scripts/) and [tools/](tools/) | Search launchers, generators, and analysis |
| [lean/](lean/), [certificates/](certificates/), and [lines/](lines/) | Proofs, certificates, and recorded solutions |
| [docs/](docs/) | Research notes, handoff, and performance measurements |

See the [contributor guide](CONTRIBUTING.md) for checks and reporting.
Terraforming Mars and its card text belong to their respective rights holders.
