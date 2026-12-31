CXX := g++
CXXFLAGS := -std=c++20 -O3 -Wall -Wextra

all: build/solve build/bound

build:
	mkdir -p build

build/solve: src/main.cpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ src/main.cpp src/game.cpp src/board.cpp

build/test: tests/test_game.cpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_game.cpp src/game.cpp src/board.cpp

build/test_properties: tests/test_properties.cpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_properties.cpp src/game.cpp src/board.cpp

CARD_SRC := src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp
CARD_DEPS := $(CARD_SRC) src/cardgame.hpp src/game.hpp src/board.hpp

src/cards_data.cpp: tools/gen_cards.py cards/cards.html
	python3 tools/gen_cards.py

build/test_cards: tests/test_cards.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_cards.cpp $(CARD_SRC)

test: build/test build/test_properties build/test_cards build/test_tags build/test_tiles build/test_deal
	./build/test
	./build/test_properties
	seq 0 7 | xargs -P 8 -I{} ./build/test_cards {} 8
	./build/test_tags
	./build/test_tiles
	./build/test_deal

clean:
	rm -rf build

.PHONY: all test clean

build/bound: src/bound.cpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ src/bound.cpp src/game.cpp src/board.cpp

build/az: src/az.cpp src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp src/cardgame.hpp src/game.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -o $@ src/az.cpp src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp

# The same program under another name, so that rebuilding az does not disturb a training run.
build/alpha: src/az.cpp src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp src/cardgame.hpp src/game.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/az.cpp src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp

# The search with the net on the GPU (libtorch from the project's virtual environment).
TORCH := $(CURDIR)/.venv/lib/python3.13/site-packages
build/gpu_net.o: src/gpu_net.cpp src/gpu_net.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -isystem $(TORCH)/torch/include -isystem $(TORCH)/torch/include/torch/csrc/api/include -c -o $@ $<
build/alpha_gpu: src/az.cpp build/gpu_net.o src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp src/cardgame.hpp src/game.hpp src/gpu_net.hpp
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -DWITH_GPU -o $@ src/az.cpp build/gpu_net.o src/cardgame.cpp src/cards_data.cpp src/game.cpp src/board.cpp \
	  -L$(TORCH)/torch/lib -Wl,--no-as-needed -ltorch -ltorch_cpu -ltorch_cuda -lc10 -lc10_cuda -Wl,--as-needed -ldl \
	  -Wl,-rpath,$(TORCH)/torch/lib -Wl,-rpath,$(TORCH)/nvidia/cu13/lib -Wl,--allow-shlib-undefined

build/trace: tools/trace.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -o $@ tools/trace.cpp $(CARD_SRC)

viewer: build/trace
	python3 tools/make_viewer.py

.PHONY: viewer

build/test_tags: tests/test_tags.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_tags.cpp $(CARD_SRC)

build/polish: tools/polish.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -o $@ tools/polish.cpp $(CARD_SRC)

build/test_need: tests/test_need.cpp src/need.hpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ tests/test_need.cpp src/game.cpp src/board.cpp

build/raises: src/raises.cpp src/need.hpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ src/raises.cpp src/game.cpp src/board.cpp

build/exact: src/exact.cpp src/exact_search.hpp src/need.hpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ src/exact.cpp src/game.cpp src/board.cpp

build/test_exact: tests/test_exact.cpp src/exact_search.hpp src/need.hpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -D_GLIBCXX_ASSERTIONS -pthread -o $@ tests/test_exact.cpp src/game.cpp src/board.cpp

build/test_need_lines: tests/test_need_lines.cpp src/exact_search.hpp src/need.hpp src/game.cpp src/board.cpp src/game.hpp src/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ tests/test_need_lines.cpp src/game.cpp src/board.cpp

build/test_tiles: tests/test_tiles.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_tiles.cpp $(CARD_SRC)

LEAN := cd lean && LEAN_PATH=../build/lean $(HOME)/.elan/bin/lean

lean/Board.lean: tools/lean_board.cpp src/need.hpp src/board.cpp | build
	$(CXX) $(CXXFLAGS) -march=native -pthread -o build/lean_board tools/lean_board.cpp src/game.cpp src/board.cpp
	./build/lean_board > $@

# Checks the proofs; see docs/HANDOFF.md. Only files that changed are checked again.
lean: build/lean/Tharsis.olean
build/lean/Tharsis.olean: build/lean/Mars.olean build/lean/Board.olean
build/lean/%.olean: lean/%.lean
	mkdir -p build/lean
	$(LEAN) -o ../$@ $*.lean

.PHONY: lean

# The real solo game with a value net; see src/solo.cpp and train/solo.py.
DEAL_DEPS := src/deal.cpp src/deal.hpp $(CARD_DEPS)
build/solo: src/solo.cpp src/advisor.hpp src/lock.hpp src/hindsight.hpp src/gpu_value.hpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/solo.cpp src/deal.cpp $(CARD_SRC)

build/test_deal: tests/test_deal.cpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_deal.cpp src/deal.cpp $(CARD_SRC)

build/gpu_value.o: src/gpu_value.cpp src/gpu_value.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -isystem $(TORCH)/torch/include -isystem $(TORCH)/torch/include/torch/csrc/api/include -c -o $@ $<
build/solo_gpu build/solo_gpu_gone: src/solo.cpp src/advisor.hpp src/lock.hpp src/hindsight.hpp build/gpu_value.o $(DEAL_DEPS)
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -DWITH_GPU $(if $(findstring gone,$@),-DGONE_CARDS=1) -o $@ src/solo.cpp build/gpu_value.o src/deal.cpp $(CARD_SRC) \
	  -L$(TORCH)/torch/lib -Wl,--no-as-needed -ltorch -ltorch_cpu -ltorch_cuda -lc10 -lc10_cuda -Wl,--as-needed -ldl \
	  -Wl,-rpath,$(TORCH)/torch/lib -Wl,-rpath,$(TORCH)/nvidia/cu13/lib -Wl,--allow-shlib-undefined

# Local page that advises during a game: http://127.0.0.1:8765 (web/server.py).
build/advise: src/solo.cpp src/advisor.hpp src/lock.hpp src/hindsight.hpp src/gpu_value.hpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/solo.cpp src/deal.cpp $(CARD_SRC)
advise: build/advise
	python3 web/server.py
.PHONY: advise

# Two players (src/duel.*); see docs/DUEL.md.
DUEL_SRC := src/duel.cpp $(CARD_SRC)
DUEL_DEPS := src/duel.hpp src/card_sets.hpp $(DUEL_SRC) $(CARD_DEPS)
build/test_duel: tests/test_duel.cpp $(DUEL_DEPS) | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_duel.cpp $(DUEL_SRC)
# The same for up to five players: SEATS=5. Two-player games come out alike in both.
build/test_table: tests/test_duel.cpp $(DUEL_DEPS) | build
	$(CXX) $(CXXFLAGS) -DSEATS=5 -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_duel.cpp $(DUEL_SRC)
build/table: src/duel_play.cpp src/duel_advisor.hpp src/duel_solo.hpp src/duel_net.hpp build/duel_net.o $(DUEL_DEPS)
	$(CXX) $(CXXFLAGS) -DSEATS=5 -march=native -ffast-math -pthread -flto=4 -DWITH_GPU -o $@ src/duel_play.cpp build/duel_net.o $(DUEL_SRC) \
	  -L$(TORCH)/torch/lib -Wl,--no-as-needed -ltorch -ltorch_cpu -ltorch_cuda -lc10 -lc10_cuda -Wl,--as-needed -ldl \
	  -Wl,-rpath,$(TORCH)/torch/lib -Wl,-rpath,$(TORCH)/nvidia/cu13/lib -Wl,--allow-shlib-undefined
build/table_cpu: CXXFLAGS += -DSEATS=5
build/duel_cpu build/table_cpu: src/duel_play.cpp src/duel_advisor.hpp src/duel_solo.hpp $(DUEL_DEPS) | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/duel_play.cpp $(DUEL_SRC)
build/duel_net.o: src/duel_net.cpp src/duel_net.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -isystem $(TORCH)/torch/include -isystem $(TORCH)/torch/include/torch/csrc/api/include -c -o $@ $<
build/duel: src/duel_play.cpp src/duel_advisor.hpp src/duel_solo.hpp src/duel_net.hpp build/duel_net.o $(DUEL_DEPS)
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -DWITH_GPU -o $@ src/duel_play.cpp build/duel_net.o $(DUEL_SRC) \
	  -L$(TORCH)/torch/lib -Wl,--no-as-needed -ltorch -ltorch_cpu -ltorch_cuda -lc10 -lc10_cuda -Wl,--as-needed -ldl \
	  -Wl,-rpath,$(TORCH)/torch/lib -Wl,-rpath,$(TORCH)/nvidia/cu13/lib -Wl,--allow-shlib-undefined
