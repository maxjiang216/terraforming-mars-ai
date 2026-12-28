#include "game.hpp"

#include <algorithm>
#include <bit>

namespace mars {
namespace {

void gain_tr(State& s) {
    ++s.tr;
    s.tr_raised = true;
}

// Helion may top up M€ payments with heat.
bool pay(State& s, int cost) {
    int available = s.money + (s.corp == Corp::Helion ? s.heat : 0);
    if (available < cost) return false;
    int from_money = std::min<int>(s.money, cost);
    s.money -= from_money;
    s.heat -= cost - from_money;
    return true;
}

// A standard project; CrediCor refunds 4 on those costing 20 or more.
bool pay_project(State& s, int cost) {
    if (!pay(s, cost)) return false;
    if (s.corp == Corp::CrediCor && cost >= 20) s.money += 4;
    return true;
}

// Robinson Industries' action; prod is one of the six productions of s.
bool raise_lowest(State& s, int16_t& prod) {
    if (s.corp != Corp::RobinsonIndustries || s.unmi_used) return false;
    if (prod > std::min({s.money_prod, s.steel_prod, s.titanium_prod, s.plant_prod, s.energy_prod, s.heat_prod}))
        return false;
    if (!pay(s, 4)) return false;
    ++prod;
    s.unmi_used = true;
    return true;
}

// Puts the tile on the board and pays out bonuses.
void put_tile(State& s, Tile tile, int i) {
    const Space& space = board()[i];
    s.plants += space.plants;
    s.steel += space.steel;
    s.titanium += space.titanium;
    if (s.corp == Corp::MiningGuild && (space.steel || space.titanium)) ++s.steel_prod;
    s.hand += space.cards;
    s.money += 2 * std::popcount(space.neighbours & s.ocean_tiles);
    (tile == Tile::Ocean ? s.ocean_tiles : tile == Tile::Greenery ? s.greeneries : s.cities) |= bit(i);
}

void gain_city(State& s, int i) {
    put_tile(s, Tile::City, i);
    if (s.corp == Corp::TharsisRepublic) {
        ++s.money_prod;
        s.money += 3;
    }
}

void gain_greenery(State& s, int i) {
    put_tile(s, Tile::Greenery, i);
    raise_oxygen(s);
}

// How attractive a space is right now; ties go to the earlier space.
int spot_value(const State& s, Tile tile, int i) {
    const Space& space = board()[i];
    Mask taken = s.ocean_tiles | s.greeneries | s.cities | s.neutral_greeneries | s.neutral_cities | s.special_tiles;
    int value = 5 * space.plants + 2 * space.cards +
                4 * std::popcount(space.neighbours & s.ocean_tiles);
    int free_around = std::popcount(space.neighbours & ~taken);
    if (tile == Tile::Ocean) return value * 4 + free_around;
    if (tile == Tile::Greenery)
        return value * 4 + 8 * std::popcount(space.neighbours & s.cities) + free_around;
    return value * 4 +
           8 * std::popcount(space.neighbours & (s.greeneries | s.neutral_greeneries)) +
           2 * free_around;
}

int plants_per_greenery(const State& s) { return s.corp == Corp::Ecoline ? 7 : 8; }

}  // namespace

const char* corp_name(Corp c) {
    static const char* names[] = {
        "CrediCor", "Ecoline", "Helion", "Interplanetary Cinematics", "Inventrix",
        "Mining Guild", "PhoboLog", "Tharsis Republic", "ThorGate",
        "United Nations Mars Initiative", "Saturn Systems", "Teractor",
        "Cheung Shing MARS", "Point Luna", "Robinson Industries", "Vitor"};
    return names[static_cast<int>(c)];
}

const char* action_name(Action a) {
    static const char* names[] = {"power-plant", "asteroid", "aquifer", "greenery",
                                  "city", "plants->greenery", "heat->temp",
                                  "unmi-tr", "sell-card", "raise-money", "raise-steel",
                                  "raise-titanium", "raise-plants", "raise-energy", "raise-heat"};
    return names[static_cast<int>(a)];
}

void raise_temperature(State& s) {
    if (s.temp >= kTempSteps) return;
    ++s.temp;
    gain_tr(s);
    int celsius = -30 + 2 * s.temp;
    if (celsius == -24 || celsius == -20) ++s.heat_prod;
    if (celsius == 0) place_ocean(s);
}

void raise_oxygen(State& s) {
    if (s.oxygen >= kMaxOxygen) return;
    ++s.oxygen;
    gain_tr(s);
    if (s.oxygen == 8) raise_temperature(s);
}

bool place(State& s, Tile tile, Mask allowed) {
    int spot = -1;
    if (!allowed) {
        spot = ranked_space(s, tile, 0);
    } else {
        for (int k = 0; (spot = ranked_space(s, tile, k)) >= 0; ++k)
            if (allowed & bit(spot)) break;
    }
    if (spot < 0 || (tile == Tile::Ocean && s.oceans >= kMaxOceans)) return false;
    if (placing.active) spot = pick_space(legal_spaces(s, tile) & (allowed ? allowed : ~Mask{0}), spot);
    if (tile == Tile::Ocean) {
        put_tile(s, tile, spot);
        ++s.oceans;
        gain_tr(s);
    } else if (tile == Tile::Greenery) {
        gain_greenery(s, spot);
    } else {
        gain_city(s, spot);
    }
    return true;
}

Mask legal_spaces(const State& s, Tile tile) {
    Mask taken = s.ocean_tiles | s.greeneries | s.cities | s.neutral_greeneries |
                 s.neutral_cities | s.special_tiles;
    Mask cities = s.cities | s.neutral_cities, own = s.cities | s.greeneries | s.special_tiles;
    static constexpr auto spaces_that = [](auto test) {
        Mask m = 0;
        for (int i = 0; i < kSpaces; ++i)
            if (test(board()[i])) m |= bit(i);
        return m;
    };
    static const Mask kOcean = spaces_that([](const Space& a) { return a.ocean_area && !a.noctis; });
    static const Mask kLand = spaces_that([](const Space& a) { return !a.ocean_area && !a.noctis; });
    auto beside = [](Mask tiles) {
        Mask m = 0;
        for (; tiles; tiles &= tiles - 1) m |= board()[std::countr_zero(tiles)].neighbours;
        return m;
    };
    Mask legal = (tile == Tile::Ocean ? kOcean : kLand) & ~taken;
    if (tile == Tile::City) return legal & ~beside(cities);
    if (tile == Tile::Ocean) return legal;
    Mask beside_own = legal & beside(own);
    return beside_own ? beside_own : legal;
}

int ranked_space(const State& s, Tile tile, int choice) {
    if (choice == 0) {
        // Many move orders, purchases and production phases share a board.
        // Both legality and ranking depend only on these masks and the tile.
        struct Layout {
            Mask oceans, greens, cities, neutral_greens, neutral_cities, specials;
            bool operator==(const Layout&) const = default;
        };
        struct Entry { Layout layout{}; int best = -2; };
        thread_local Entry cache[3][128];
        const Layout layout{s.ocean_tiles, s.greeneries, s.cities, s.neutral_greeneries, s.neutral_cities, s.special_tiles};
        const Mask occupied = s.ocean_tiles | s.greeneries | s.cities | s.special_tiles;
        Entry& entry = cache[static_cast<int>(tile)][(occupied * 0x9E3779B97F4A7C15ull) >> 57];
        if (entry.best != -2 && entry.layout == layout) return entry.best;
        int best = -1, best_value = -1;
        for (Mask legal = legal_spaces(s, tile); legal; legal &= legal - 1) {
            int i = std::countr_zero(legal), value = spot_value(s, tile, i);
            if (value > best_value) best = i, best_value = value;
        }
        entry = {layout, best};
        return best;
    }
    Mask legal = legal_spaces(s, tile);
    if (choice >= std::popcount(legal)) return -1;
    std::array<int, kSpaces> order{};
    int n = 0;
    for (; legal; legal &= legal - 1) {
        int i = std::countr_zero(legal);
        order[n++] = spot_value(s, tile, i) * 64 + (63 - i);
    }
    std::nth_element(order.begin(), order.begin() + choice, order.begin() + n, std::greater<>());
    return 63 - order[choice] % 64;
}

bool places_tile(Action a) {
    return a == Action::Aquifer || a == Action::Greenery || a == Action::City ||
           a == Action::ConvertPlants;
}

void place_ocean(State& s, int choice, int* placed) {
    if (s.oceans >= kMaxOceans) return;
    int i = ranked_space(s, Tile::Ocean, choice);
    if (i < 0) return;
    if (placing.active) i = pick_space(legal_spaces(s, Tile::Ocean), i);
    put_tile(s, Tile::Ocean, i);
    if (placed) *placed = i;
    ++s.oceans;
    gain_tr(s);
}

State new_game(Corp corp) {
    State s;
    s.corp = corp;
    s.neutral_cities = best_neutral_layout().cities;
    s.neutral_greeneries = best_neutral_layout().greeneries;
    switch (corp) {
        case Corp::CrediCor: s.money = 57; break;
        case Corp::Ecoline: s.money = 36; s.plants = 3; s.plant_prod = 2; break;
        case Corp::Helion: s.money = 42; s.heat_prod = 3; break;
        case Corp::InterplanetaryCinematics: s.money = 30; s.steel = 20; break;
        case Corp::Inventrix: s.money = 45; s.hand = 3; break;
        case Corp::MiningGuild: s.money = 30; s.steel = 5; s.steel_prod = 1; break;
        case Corp::PhoboLog: s.money = 23; s.titanium = 10; break;
        case Corp::TharsisRepublic:
            s.money = 40;
            s.money_prod = 2;  // the two neutral cities
            gain_city(s, ranked_space(s, Tile::City, 0));  // first action
            break;
        case Corp::ThorGate: s.money = 48; s.energy_prod = 1; break;
        case Corp::Unmi: s.money = 40; break;
        case Corp::SaturnSystems: s.money = 42; s.titanium_prod = 1; s.money_prod = 1; break;  // own Jovian tag
        case Corp::Teractor: s.money = 60; break;
        case Corp::CheungShingMars: s.money = 44; s.money_prod = 3; break;
        case Corp::PointLuna: s.money = 38; s.titanium_prod = 1; s.hand = 1; break;  // a card for its own Earth tag
        case Corp::RobinsonIndustries: s.money = 47; break;
        case Corp::Vitor: s.money = 48; break;  // 45, and 3 for its own VP icon
        case Corp::All: break;
    }
    return s;
}

bool apply(State& s, Action a, int choice, int* placed) {
    // Find the space before paying, so an impossible placement changes nothing.
    int spot = -1;
    if (places_tile(a)) {
        Tile tile = a == Action::Aquifer ? Tile::Ocean
                    : a == Action::City  ? Tile::City
                                         : Tile::Greenery;
        spot = ranked_space(s, tile, choice);
        if (spot < 0) return false;
        // place_ocean() below picks for itself.
        if (placing.active && tile != Tile::Ocean) spot = pick_space(legal_spaces(s, tile), spot);
        if (placed) *placed = spot;
    } else if (choice > 0) {
        return false;
    }
    switch (a) {
        case Action::PowerPlant:
            if (!pay_project(s, s.corp == Corp::ThorGate ? 8 : 11)) return false;
            ++s.energy_prod;
            return true;
        case Action::Asteroid:
            if (s.temp >= kTempSteps || !pay_project(s, 14)) return false;
            raise_temperature(s);
            return true;
        case Action::Aquifer:
            if (s.oceans >= kMaxOceans || !pay_project(s, 18)) return false;
            place_ocean(s, choice);
            return true;
        case Action::Greenery:
            if (!pay_project(s, 23)) return false;
            gain_greenery(s, spot);
            return true;
        case Action::City:
            if (!pay_project(s, 25)) return false;
            ++s.money_prod;
            gain_city(s, spot);
            return true;
        case Action::ConvertPlants:
            if (s.plants < plants_per_greenery(s)) return false;
            s.plants -= plants_per_greenery(s);
            gain_greenery(s, spot);
            return true;
        case Action::ConvertHeat:
            if (s.temp >= kTempSteps || s.heat < 8) return false;
            s.heat -= 8;
            raise_temperature(s);
            return true;
        case Action::UnmiRaiseTr:
            if (s.corp != Corp::Unmi || s.unmi_used || !s.tr_raised || !pay(s, 3))
                return false;
            s.unmi_used = true;
            gain_tr(s);
            return true;
        case Action::SellCard:
            if (s.hand == 0) return false;
            --s.hand;
            ++s.money;
            return true;
        case Action::RaiseMoney: return raise_lowest(s, s.money_prod);
        case Action::RaiseSteel: return raise_lowest(s, s.steel_prod);
        case Action::RaiseTitanium: return raise_lowest(s, s.titanium_prod);
        case Action::RaisePlants: return raise_lowest(s, s.plant_prod);
        case Action::RaiseEnergy: return raise_lowest(s, s.energy_prod);
        case Action::RaiseHeat: return raise_lowest(s, s.heat_prod);
        case Action::All: break;
    }
    return false;
}

void produce(State& s) {
    s.heat += s.energy;
    s.energy = s.energy_prod;
    s.money += s.tr + s.money_prod;
    s.plants += s.plant_prod;
    s.steel += s.steel_prod;
    s.titanium += s.titanium_prod;
    s.heat += s.heat_prod;
    s.tr_raised = false;
    s.unmi_used = false;
    ++s.generation;
}

void place_last_greeneries(State& s) {
    while (s.plants >= plants_per_greenery(s)) {
        int i = ranked_space(s, Tile::Greenery, 0);
        if (i < 0) break;
        s.plants -= plants_per_greenery(s);
        put_tile(s, Tile::Greenery, i);
    }
}

int final_vp(State s) {
    place_last_greeneries(s);
    int vp = s.tr + std::popcount(s.greeneries);
    for (Mask c = s.cities; c; c &= c - 1)
        vp += std::popcount(board()[std::countr_zero(c)].neighbours &
                            (s.greeneries | s.neutral_greeneries));
    return vp;
}

}  // namespace mars
