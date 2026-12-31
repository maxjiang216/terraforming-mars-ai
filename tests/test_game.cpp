#include <bit>
#include <cstdio>
#include <cstdlib>

#include "../src/game/game.hpp"

#define CHECK(x)                                                \
    do {                                                        \
        if (!(x)) {                                             \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);    \
            std::exit(1);                                       \
        }                                                       \
    } while (0)

int main() {
    using namespace mars;
    State s = new_game(Corp::CrediCor);
    CHECK(s.tr == 14 && s.money == 57);

    for (int i = 0; i < 3; ++i) raise_temperature(s);  // -24 C
    CHECK(s.heat_prod == 1);
    for (int i = 3; i < 15; ++i) raise_temperature(s);  // 0 C
    CHECK(s.heat_prod == 2 && s.oceans == 1 && s.tr == 14 + 15 + 1);

    State o = new_game(Corp::CrediCor);
    for (int i = 0; i < 8; ++i) raise_oxygen(o);
    CHECK(o.temp == 1 && o.tr == 14 + 8 + 1);

    State p = new_game(Corp::CrediCor);
    CHECK(apply(p, Action::City));
    CHECK(p.money == 57 - 25 + 4 && p.money_prod == 1 && std::popcount(p.cities) == 1);
    p.energy_prod = 2;
    produce(p);
    CHECK(p.energy == 2 && p.heat == 0 && p.money == 36 + 14 + 1);
    produce(p);
    CHECK(p.energy == 2 && p.heat == 2);

    State h = new_game(Corp::Helion);
    h.money = 10;
    h.heat = 5;
    CHECK(apply(h, Action::Asteroid) && h.money == 0 && h.heat == 1);

    State full = new_game(Corp::Ecoline);
    full.oxygen = kMaxOxygen;
    full.plants = 7;
    int tr = full.tr;
    CHECK(apply(full, Action::ConvertPlants) && full.tr == tr && std::popcount(full.greeneries) == 1);

    State r = new_game(Corp::RobinsonIndustries);
    CHECK(!apply(r, Action::UnmiRaiseTr) && apply(r, Action::RaisePlants));
    CHECK(r.money == 43 && r.plant_prod == 1 && !apply(r, Action::RaiseHeat));  // once per generation
    produce(r);
    CHECK(r.plants == 1 && !apply(r, Action::RaisePlants) && apply(r, Action::RaiseSteel));  // lowest only
    CHECK(!apply(h, Action::RaiseMoney));

    int oceans = 0, volcanoes = 0;
    for (int i = 0; i < kSpaces; ++i) {
        const Space& a = board()[i];
        oceans += a.ocean_area;
        volcanoes += a.volcanic;
        for (int j : a.around)
            if (j >= 0) CHECK(board()[j].neighbours & bit(i));
    }
    CHECK(oceans == 12 && volcanoes == 4);
    CHECK(std::popcount(board()[0].neighbours) == 3);
    CHECK(std::popcount(board()[30].neighbours) == 6);

    NeutralLayout n = place_neutrals({1, 1, 1, 1});
    CHECK(n.cities == (bit(0) | bit(60)) || std::popcount(n.cities) == 2);
    CHECK(std::popcount(n.greeneries) == 2 && !(n.cities & n.greeneries));

    State w = new_game(Corp::CrediCor);
    place_ocean(w);
    int first = std::countr_zero(w.ocean_tiles);
    CHECK(legal_spaces(w, Tile::City) & board()[first].neighbours);
    CHECK(!(legal_spaces(w, Tile::City) & w.ocean_tiles));

    std::puts("ok");
}
