// Randomised playouts with invariants checked after every step.
// Failures print the seed; rerun with: ./build/test_properties <seed>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <random>

#include "../src/game/game.hpp"

using namespace mars;

namespace {

unsigned g_seed = 0;

#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            std::printf("FAIL seed %u line %d: %s\n", g_seed, __LINE__, #x);  \
            std::exit(1);                                                     \
        }                                                                     \
    } while (0)

void check_state(const State& s, int unmi_raises) {
    CHECK(s.money >= 0 && s.heat >= 0 && s.plants >= 0 && s.energy >= 0);
    CHECK(s.temp <= kTempSteps && s.oxygen <= kMaxOxygen && s.oceans <= kMaxOceans);
    CHECK(s.tr == kSoloStartTr + s.temp + s.oxygen + s.oceans + unmi_raises);
    CHECK(std::popcount(s.ocean_tiles) == s.oceans);

    Mask all = 0;
    for (Mask m : {s.ocean_tiles, s.greeneries, s.cities, s.neutral_greeneries, s.neutral_cities}) {
        CHECK(!(all & m));  // one tile per space
        all |= m;
    }
    CHECK(!(all >> kSpaces));
    for (int i = 0; i < kSpaces; ++i) {
        if (!(all & bit(i))) continue;
        CHECK(!board()[i].noctis);
        CHECK(board()[i].ocean_area == bool(s.ocean_tiles & bit(i)));
        if ((s.cities | s.neutral_cities) & bit(i))
            CHECK(!(board()[i].neighbours & (s.cities | s.neutral_cities)));
    }
}

void random_playout(unsigned seed) {
    g_seed = seed;
    std::mt19937 rng(seed);
    Corp corp = static_cast<Corp>(rng() % static_cast<int>(Corp::All));
    State s = new_game(corp);
    int unmi_raises = 0;
    check_state(s, unmi_raises);

    // Rich games reach the corners: full boards and maxed parameters.
    bool rich = rng() % 2;
    for (int generation = 0; generation < 60; ++generation) {
        if (rich) s.money += 100;
        for (int tries = 0; tries < 40; ++tries) {
            Action a = static_cast<Action>(rng() % static_cast<int>(Action::All));
            int choice = rng() % 4 ? 0 : rng() % kSpaces;
            State before = s;
            int placed = -1;
            if (!apply(s, a, choice, &placed)) {
                CHECK(s == before);  // a refused action changes nothing
                continue;
            }
            if (a == Action::UnmiRaiseTr) ++unmi_raises;
            check_state(s, unmi_raises);

            // Parameters and tiles never go backwards.
            CHECK(s.temp >= before.temp && s.oxygen >= before.oxygen && s.oceans >= before.oceans);
            CHECK((s.greeneries & before.greeneries) == before.greeneries);
            CHECK((s.cities & before.cities) == before.cities);
            CHECK(s.neutral_cities == before.neutral_cities);
            CHECK(s.neutral_greeneries == before.neutral_greeneries);

            if (places_tile(a)) {
                CHECK(placed >= 0 && !(before.ocean_tiles & bit(placed)));
                Mask own = before.cities | before.greeneries;
                if (a == Action::Greenery || a == Action::ConvertPlants) {
                    CHECK(s.greeneries & bit(placed));
                    // Must touch your own tile whenever some legal space does.
                    bool could = false;
                    for (Mask m = legal_spaces(before, Tile::Greenery); m; m &= m - 1)
                        could |= (board()[std::countr_zero(m)].neighbours & own) != 0;
                    if (could) CHECK(board()[placed].neighbours & own);
                }
            }
        }
        State before = s;
        int vp = final_vp(s);
        CHECK(s == before && vp >= s.tr);
        produce(s);
        CHECK(s.money == before.money + before.tr + before.money_prod);
        CHECK(s.plants == before.plants + before.plant_prod);
        CHECK(s.heat == before.heat + before.energy + before.heat_prod);
        CHECK(s.energy == before.energy_prod);
        check_state(s, unmi_raises);
    }
}

void random_layout(unsigned seed) {
    g_seed = seed;
    std::mt19937 rng(seed);
    std::array<int, 4> costs{};
    for (int& c : costs) c = rng() % 45;
    NeutralLayout n = place_neutrals(costs);
    CHECK(std::popcount(n.cities) == 2 && std::popcount(n.greeneries) == 2);
    CHECK(!(n.cities & n.greeneries));
    for (int i = 0; i < kSpaces; ++i) {
        if (!((n.cities | n.greeneries) & bit(i))) continue;
        CHECK(!board()[i].ocean_area && !board()[i].noctis);
        if (n.cities & bit(i)) {
            CHECK(!(board()[i].neighbours & n.cities));
            CHECK(board()[i].neighbours & n.greeneries);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        random_playout(std::strtoul(argv[1], nullptr, 10));
        random_layout(std::strtoul(argv[1], nullptr, 10));
    } else {
        for (unsigned seed = 0; seed < 20000; ++seed) random_playout(seed);
        for (unsigned seed = 0; seed < 100000; ++seed) random_layout(seed);
    }
    std::puts("properties ok");
}
