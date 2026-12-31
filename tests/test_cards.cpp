// Random playouts of the card game with invariants checked after every move.
// Rerun one failure with: ./build/test_cards <seed>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

#include "../src/game/cardgame.hpp"

using namespace mars;

namespace {

unsigned g_seed = 0;

#define CHECK(x)                                                             \
    do {                                                                     \
        if (!(x)) {                                                          \
            std::printf("FAIL seed %u line %d: %s\n", g_seed, __LINE__, #x); \
            std::exit(1);                                                    \
        }                                                                    \
    } while (0)

int id_of(const char* name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (!std::strcmp(cards()[i].name, name)) return static_cast<int>(i);
    std::printf("no card %s\n", name);
    std::exit(1);
}

void check(const Game& g) {
    const State& s = g.s;
    CHECK(s.money >= 0 && s.steel >= 0 && s.titanium >= 0 && s.plants >= 0 && s.energy >= 0 && s.heat >= 0);
    CHECK(s.money_prod >= -5 && s.steel_prod >= 0 && s.titanium_prod >= 0 && s.plant_prod >= 0 &&
          s.energy_prod >= 0 && s.heat_prod >= 0);
    CHECK(s.temp <= kTempSteps && s.oxygen <= kMaxOxygen && s.oceans <= kMaxOceans);
    CHECK(std::popcount(s.ocean_tiles) == s.oceans);
    Mask all = 0;
    for (Mask m : {s.ocean_tiles, s.greeneries, s.cities, s.neutral_greeneries, s.neutral_cities, s.special_tiles}) {
        CHECK(!(all & m));
        all |= m;
    }
    CHECK(!(all >> kSpaces));
    // Every card in play was used, and no card is played twice.
    CHECK((g.played & ~g.used).none());
    CHECK(g.bought <= (s.generation == 1 ? 10 : 4));
    CHECK(s.hand <= g.drawn);
}

void playout(unsigned seed) {
    g_seed = seed;
    std::mt19937 rng(seed);
    Game g = new_card_game(static_cast<Corp>(rng() % static_cast<int>(Corp::Count)));
    bool rich = rng() % 2;
    check(g);
    for (int step = 0; step < 3000 && !g.over; ++step) {
        if (rich && !g.research && rng() % 8 == 0) g.s.money += 60, g.s.titanium += 2, g.s.steel += 2;
        auto moves = legal_moves(g);
        CHECK(!moves.empty());
        if (seed % 20 == 0 || step % 16 == 0) {  // the same moves in the same order as is_legal() one by one
            std::vector<int> each;
            for (int m = 0; m < kPlay; ++m)
                if (is_legal(g, m)) each.push_back(m);
            for (int id = 0; id < kMaxCards; ++id)
                for (int m : {kPlay + id, kPlayAlt + id, kUse + 2 * id, kUse + 2 * id + 1})
                    if (is_legal(g, m)) each.push_back(m);
            CHECK(each == moves);
        }
        CHECK(at_least(g, g));
        // Passing less often than chance makes longer generations.
        int move = moves[rng() % moves.size()];
        if (move == kPass && moves.size() > 1 && rng() % 4) move = moves[1 + rng() % (moves.size() - 1)];
        Game before = g;
        play(g, move);
        check(g);
        CHECK(g.s.temp >= before.s.temp && g.s.oxygen >= before.s.oxygen && g.s.oceans >= before.s.oceans);
        CHECK((g.used & before.used) == before.used);
        if (move >= kPlay && move < kUse) {
            int id = (move - kPlay) % kMaxCards;
            if (move >= kPlayAlt && copies(id)) {
                CHECK(before.played[id]);
                id = id_of("Robotic Workforce");
            }
            CHECK(!before.used[id] && g.used[id]);
        }
    }
    CHECK(g.over);
}

void scripted() {
    Game g = new_card_game(Corp::Teractor);
    play(g, kBuy);
    play(g, kBuy);
    CHECK(g.s.money == 54 && g.s.hand == 2);
    play(g, kPass);  // end research
    int heating = id_of("Deep Well Heating");
    play(g, kPlay + heating);
    CHECK(g.s.money == 41 && g.s.energy_prod == 1 && g.s.temp == 1 && g.s.tr == 15 && g.s.hand == 1);
    auto moves = legal_moves(g);
    CHECK(std::find(moves.begin(), moves.end(), kPlay + heating) == moves.end());

    Game t = new_card_game(Corp::PhoboLog);  // titanium is worth 4
    play(t, kBuy);
    play(t, kPass);
    int asteroid = id_of("Asteroid");
    play(t, kPlay + asteroid);  // 14: three titanium (12) and 2 money
    CHECK(t.s.titanium == 10 - 3 + 2 && t.s.money == 23 - 3 - 2);
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(cards().size() <= kMaxCards);
    scripted();
    if (argc > 2) {  // part k of n, so the seeds can run in parallel
        unsigned k = std::strtoul(argv[1], nullptr, 10), n = std::strtoul(argv[2], nullptr, 10);
        for (unsigned seed = k; seed < 3000; seed += n) playout(seed);
    } else if (argc > 1) {
        playout(std::strtoul(argv[1], nullptr, 10));
    } else {
        for (unsigned seed = 0; seed < 3000; ++seed) playout(seed);
    }
    std::puts("cards ok");
}
