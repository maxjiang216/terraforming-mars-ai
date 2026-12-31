CXX := g++
CXXFLAGS := -std=c++20 -O3 -Wall -Wextra

all: build/solve build/bound

build:
	mkdir -p build

build/solve: src/search/main.cpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ src/search/main.cpp src/game/game.cpp src/game/board.cpp

build/test: tests/test_game.cpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_game.cpp src/game/game.cpp src/game/board.cpp

build/test_properties: tests/test_properties.cpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_properties.cpp src/game/game.cpp src/game/board.cpp

CARD_SRC := src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp
CARD_DEPS := $(CARD_SRC) src/game/cardgame.hpp src/game/game.hpp src/game/board.hpp

src/game/cards_data.cpp: tools/gen_cards.py cards/cards.html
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

build/bound: src/search/bound.cpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -o $@ src/search/bound.cpp src/game/game.cpp src/game/board.cpp

build/az: src/selfplay/az.cpp src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp src/game/cardgame.hpp src/game/game.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -o $@ src/selfplay/az.cpp src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp

# The same program under another name, so that rebuilding az does not disturb a training run.
build/alpha: src/selfplay/az.cpp src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp src/game/cardgame.hpp src/game/game.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/selfplay/az.cpp src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp

# The search with the net on the GPU (libtorch from the project's virtual environment).
TORCH := $(CURDIR)/.venv/lib/python3.13/site-packages
build/gpu_net.o: src/inference/gpu_net.cpp src/inference/gpu_net.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -isystem $(TORCH)/torch/include -isystem $(TORCH)/torch/include/torch/csrc/api/include -c -o $@ $<
build/alpha_gpu: src/selfplay/az.cpp build/gpu_net.o src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp src/game/cardgame.hpp src/game/game.hpp src/inference/gpu_net.hpp
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -DWITH_GPU -o $@ src/selfplay/az.cpp build/gpu_net.o src/game/cardgame.cpp src/game/cards_data.cpp src/game/game.cpp src/game/board.cpp \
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

build/test_need: tests/test_need.cpp src/search/need.hpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ tests/test_need.cpp src/game/game.cpp src/game/board.cpp

build/raises: src/search/raises.cpp src/search/need.hpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ src/search/raises.cpp src/game/game.cpp src/game/board.cpp

build/exact: src/search/exact.cpp src/search/exact_search.hpp src/search/need.hpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ src/search/exact.cpp src/game/game.cpp src/game/board.cpp

build/test_exact: tests/test_exact.cpp src/search/exact_search.hpp src/search/need.hpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -D_GLIBCXX_ASSERTIONS -pthread -o $@ tests/test_exact.cpp src/game/game.cpp src/game/board.cpp

build/test_need_lines: tests/test_need_lines.cpp src/search/exact_search.hpp src/search/need.hpp src/game/game.cpp src/game/board.cpp src/game/game.hpp src/game/board.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -flto -pthread -o $@ tests/test_need_lines.cpp src/game/game.cpp src/game/board.cpp

build/test_tiles: tests/test_tiles.cpp $(CARD_DEPS) | build
	$(CXX) $(CXXFLAGS) -o $@ tests/test_tiles.cpp $(CARD_SRC)

LEAN := cd lean && LEAN_PATH=../build/lean $(HOME)/.elan/bin/lean

lean/Board.lean: tools/lean_board.cpp src/search/need.hpp src/game/board.cpp | build
	$(CXX) $(CXXFLAGS) -march=native -pthread -o build/lean_board tools/lean_board.cpp src/game/game.cpp src/game/board.cpp
	./build/lean_board > $@

# Checks the proofs; see HANDOFF.md. Only files that changed are checked again.
lean: build/lean/Tharsis.olean
build/lean/Tharsis.olean: build/lean/Mars.olean build/lean/Board.olean
build/lean/%.olean: lean/%.lean
	mkdir -p build/lean
	$(LEAN) -o ../$@ $*.lean

.PHONY: lean

# The real solo game with a value net; see src/solo/solo.cpp and train/solo.py.
DEAL_DEPS := src/game/deal.cpp src/game/deal.hpp $(CARD_DEPS)
build/solo: src/solo/solo.cpp src/solo/advisor.hpp src/solo/lock.hpp src/solo/hindsight.hpp src/inference/gpu_value.hpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/solo/solo.cpp src/game/deal.cpp $(CARD_SRC)

build/test_deal: tests/test_deal.cpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -g -fsanitize=undefined -D_GLIBCXX_ASSERTIONS -fno-sanitize-recover -o $@ tests/test_deal.cpp src/game/deal.cpp $(CARD_SRC)

build/gpu_value.o: src/inference/gpu_value.cpp src/inference/gpu_value.hpp | build
	$(CXX) $(CXXFLAGS) -march=native -isystem $(TORCH)/torch/include -isystem $(TORCH)/torch/include/torch/csrc/api/include -c -o $@ $<
build/solo_gpu build/solo_gpu_gone: src/solo/solo.cpp src/solo/advisor.hpp src/solo/lock.hpp src/solo/hindsight.hpp build/gpu_value.o $(DEAL_DEPS)
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -DWITH_GPU $(if $(findstring gone,$@),-DGONE_CARDS=1) -o $@ src/solo/solo.cpp build/gpu_value.o src/game/deal.cpp $(CARD_SRC) \
	  -L$(TORCH)/torch/lib -Wl,--no-as-needed -ltorch -ltorch_cpu -ltorch_cuda -lc10 -lc10_cuda -Wl,--as-needed -ldl \
	  -Wl,-rpath,$(TORCH)/torch/lib -Wl,-rpath,$(TORCH)/nvidia/cu13/lib -Wl,--allow-shlib-undefined

# Local page that advises during a game: http://127.0.0.1:8765 (web/server.py).
build/advise: src/solo/solo.cpp src/solo/advisor.hpp src/solo/lock.hpp src/solo/hindsight.hpp src/inference/gpu_value.hpp $(DEAL_DEPS) | build
	$(CXX) $(CXXFLAGS) -march=native -ffast-math -pthread -flto=4 -o $@ src/solo/solo.cpp src/game/deal.cpp $(CARD_SRC)
advise: build/advise
	python3 web/server.py
.PHONY: advise
