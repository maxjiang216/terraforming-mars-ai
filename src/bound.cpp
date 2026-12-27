// Lower bound on the earliest terraforming generation with no project cards.
//
// Exact DP over a relaxation of the game that is never harder than the real one:
//  * geometry is ignored: the k-th tile gets the k-th best plant and card bonus,
//    with no greenery or city placement restrictions and no neutral tiles;
//  * the k-th tile gets the ocean adjacency money of the k-th best space, as if
//    every ocean were already there. (The --oceans scheme caps it by the oceans
//    placed so far. That is NOT a valid bound: waiting for an ocean before
//    converting plants can pay more, and this DP converts at once.)
//  * UNMI may raise its TR every generation, whether or not TR rose already;
//  * cards from bonuses are sold at once;
//  * plants and heat are converted as soon as there is enough (same step, TR
//    income sooner), so both stay small and are tracked exactly;
//  * Helion's heat doubles as money, so it is kept as its own number and
//    converting it is a choice. Once temperature is full it is only money;
//  * --merge-plants / --merge-heat turn that resource into money at its
//    standard-project rate (8 plants = a greenery, 8 heat = an asteroid);
//  * optionally, resources are rounded UP to multiples of --grain.
// Within the relaxation the DP is exact: states equal in everything but money
// keep only the richest one. Every action strictly increases progress(), so
// expanding in that order visits each state once, after its money is final.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <vector>

#include "game.hpp"

using mars::Corp;

namespace {

enum Field { Money, Heat, Plants, Energy, MoneyProd, HeatProd, EnergyProd, PlantProd, Tr, Spare, kFields };

struct S {
    std::array<int32_t, kFields> v{};  // larger is never worse
    uint8_t temp = 0, oxygen = 0, oceans = 0;
    uint8_t flags = 0;  // UNMI: 1 = TR raised this generation, 2 = action used
    // v[Spare] holds land tiles still placeable, so larger is better too.
    bool operator==(const S&) const = default;
};

// Everything except money.
struct Key {
    std::array<uint8_t, 13> b;
    bool operator==(const Key&) const = default;
};

struct Hash {
    size_t operator()(const Key& k) const {
        uint64_t h = 1469598103934665603ULL;
        for (uint8_t x : k.b) h = (h ^ x) * 1099511628211ULL;
        return h;
    }
};

constexpr int kLandSpaces = 120;  // never binding: tiles past the map get no bonus

struct Bonuses {
    std::vector<int> land_plants, land_cards, ocean_plants, ocean_cards, land_adj, ocean_adj;
    int land_adj_max, ocean_adj_max;
} g_bonus;

void load_bonuses() {
    mars::Mask ocean_areas = 0;
    for (int i = 0; i < mars::kSpaces; ++i)
        if (mars::board()[i].ocean_area) ocean_areas |= mars::bit(i);
    for (const auto& space : mars::board()) {
        if (space.noctis) continue;
        int adj = __builtin_popcountll(space.neighbours & ocean_areas);
        (space.ocean_area ? g_bonus.ocean_plants : g_bonus.land_plants).push_back(space.plants);
        (space.ocean_area ? g_bonus.ocean_cards : g_bonus.land_cards).push_back(space.cards);
        (space.ocean_area ? g_bonus.ocean_adj : g_bonus.land_adj).push_back(adj);
    }
    for (auto* list : {&g_bonus.land_plants, &g_bonus.land_cards, &g_bonus.land_adj})
        list->resize(kLandSpaces + 1, 0);
    for (auto* list : {&g_bonus.land_plants, &g_bonus.land_cards, &g_bonus.ocean_plants,
                       &g_bonus.ocean_cards, &g_bonus.land_adj, &g_bonus.ocean_adj})
        std::sort(list->begin(), list->end(), std::greater<>());
    g_bonus.land_adj_max = g_bonus.land_adj[0];
    g_bonus.ocean_adj_max = g_bonus.ocean_adj[0];
}

Corp g_corp;
// false: adjacency capped by oceans on the board; true: capped by k-th best space.
bool g_sorted_adjacency = true;
int g_grain = 1;
bool g_merge_plants = false, g_merge_heat = false;
constexpr int kUnit = 56;  // money is counted in 1/56 M€ so the rates are exact

int plant_rate() {
    if (g_corp == Corp::Ecoline) return 23 * kUnit / 7;
    return (g_corp == Corp::CrediCor ? 19 : 23) * kUnit / 8;
}
void gain_plants(S& s, int n) {
    if (g_merge_plants) s.v[Money] += n * plant_rate();
    else s.v[Plants] += n;
}
void gain_heat(S& s, int n) {
    // Heat is worthless (except to Helion) once temperature is full.
    if (!g_merge_heat) s.v[Heat] += n;
    else if (s.temp < mars::kTempSteps) s.v[Money] += n * 14 * kUnit / 8;
    else if (g_corp == Corp::Helion) s.v[Money] += n * kUnit;
}

void tile_bonus(S& s, bool ocean, int k) {
    int oceans = s.oceans;
    gain_plants(s, (ocean ? g_bonus.ocean_plants : g_bonus.land_plants)[k]);
    s.v[Money] += kUnit * (ocean ? g_bonus.ocean_cards : g_bonus.land_cards)[k];
    int adj = g_sorted_adjacency
                  ? (ocean ? g_bonus.ocean_adj : g_bonus.land_adj)[k]
                  : std::min(oceans, ocean ? g_bonus.ocean_adj_max : g_bonus.land_adj_max);
    s.v[Money] += 2 * adj * kUnit;
}

void raise_temp(S& s);

void place_ocean(S& s) {
    if (s.oceans >= mars::kMaxOceans) return;
    tile_bonus(s, true, s.oceans);
    ++s.oceans;
    ++s.v[Tr];
    s.flags |= 1;
}

void raise_temp(S& s) {
    if (s.temp >= mars::kTempSteps) return;
    ++s.temp;
    ++s.v[Tr];
    s.flags |= 1;
    int celsius = -30 + 2 * s.temp;
    if (celsius == -24 || celsius == -20) ++s.v[HeatProd];
    if (celsius == 0) place_ocean(s);
}

void raise_oxygen(S& s) {
    if (s.oxygen >= mars::kMaxOxygen) return;
    ++s.oxygen;
    ++s.v[Tr];
    s.flags |= 1;
    if (s.oxygen == 8) raise_temp(s);
}

bool place_land(S& s) {
    if (s.v[Spare] <= 0) return false;
    tile_bonus(s, false, kLandSpaces - s.v[Spare]);
    --s.v[Spare];
    return true;
}

bool pay(S& s, int mega) {
    int cost = mega * kUnit;
    int heat = g_corp == Corp::Helion ? s.v[Heat] * kUnit : 0;
    if (s.v[Money] + heat < cost) return false;
    int from_money = std::min<int>(s.v[Money], cost);
    s.v[Money] -= from_money;
    s.v[Heat] -= (cost - from_money + kUnit - 1) / kUnit;
    return true;
}

bool project(S& s, int cost) {
    // CrediCor's rebate is taken off the price, which is slightly generous.
    return pay(s, g_corp == Corp::CrediCor && cost >= 20 ? cost - 4 : cost);
}

void city(S& s) {
    place_land(s);
    if (g_corp == Corp::TharsisRepublic) {
        ++s.v[MoneyProd];
        s.v[Money] += 3 * kUnit;
    }
}

void settle(S& s) {
    int per_greenery = g_corp == Corp::Ecoline ? 7 : 8;
    for (;;) {
        if (g_corp == Corp::Helion && s.temp >= mars::kTempSteps && s.v[Heat] > 0) {
            s.v[Money] += s.v[Heat] * kUnit;  // identical from here on
            s.v[Heat] = 0;
        } else if (g_corp != Corp::Helion && !g_merge_heat && s.temp < mars::kTempSteps &&
                   s.v[Heat] >= 8) {
            s.v[Heat] -= 8;
            raise_temp(s);
        } else if (!g_merge_plants && s.v[Spare] > 0 && s.v[Plants] >= per_greenery) {
            s.v[Plants] -= per_greenery;
            place_land(s);
            raise_oxygen(s);
        } else {
            return;
        }
    }
}

constexpr int kActions = 7;

bool act(S& s, int a) {
    switch (a) {
        case 0:  // power plant
            if (s.temp >= mars::kTempSteps && g_corp != Corp::Helion) return false;
            if (!project(s, g_corp == Corp::ThorGate ? 8 : 11)) return false;
            ++s.v[EnergyProd];
            return true;
        case 1:  // asteroid
            if (s.temp >= mars::kTempSteps || !project(s, 14)) return false;
            raise_temp(s);
            return true;
        case 2:  // aquifer
            if (s.oceans >= mars::kMaxOceans || !project(s, 18)) return false;
            place_ocean(s);
            return true;
        case 3:  // greenery
            if (s.v[Spare] <= 0 || !project(s, 23)) return false;
            place_land(s);
            raise_oxygen(s);
            return true;
        case 4:  // city
            if (s.v[Spare] <= 0 || !project(s, 25)) return false;
            ++s.v[MoneyProd];
            city(s);
            return true;
        case 5:  // UNMI
            if (g_corp != Corp::Unmi || (s.flags & 2) || !pay(s, 3)) return false;
            s.flags |= 2;
            ++s.v[Tr];
            return true;
        case 6:  // Helion: heat to temperature (others convert in settle)
            if (g_corp != Corp::Helion || s.temp >= mars::kTempSteps || s.v[Heat] < 8)
                return false;
            s.v[Heat] -= 8;
            raise_temp(s);
            return true;
    }
    return false;
}

void produce(S& s) {
    gain_heat(s, s.v[Energy] + s.v[HeatProd]);
    s.v[Energy] = s.v[EnergyProd];
    s.v[Money] += (s.v[Tr] + s.v[MoneyProd]) * kUnit;
    gain_plants(s, s.v[PlantProd]);
    s.flags = 0;
    // Resources that can no longer matter are zeroed so states merge.
    if (s.temp >= mars::kTempSteps) {
        s.v[HeatProd] = s.v[EnergyProd] = s.v[Energy] = 0;
        if (g_corp != Corp::Helion) s.v[Heat] = 0;
    }
    if (g_grain > 1)
        for (int f : {Money, Heat, Plants}) {
            int step = f == Money ? g_grain * kUnit : g_grain;
            s.v[f] = (s.v[f] + step - 1) / step * step;
        }
}

S start() {
    S s;
    mars::State real = mars::new_game(g_corp);
    s.v[MoneyProd] = real.money_prod;
    s.v[HeatProd] = real.heat_prod;
    s.v[EnergyProd] = real.energy_prod;
    s.v[PlantProd] = real.plant_prod;
    s.v[Tr] = real.tr;
    s.v[Spare] = kLandSpaces;
    if (g_corp == Corp::TharsisRepublic) {
        // The first city is redone with relaxed bonuses.
        s.v[Money] = 40 * kUnit;
        s.v[MoneyProd] = 2;
        city(s);
    } else {
        s.v[Money] = real.money * kUnit;
        gain_plants(s, real.plants);
    }
    if (g_corp == Corp::Inventrix) s.v[Money] += 3 * kUnit;  // three starting cards, sold
    return s;
}

Key key_of(const S& s) {
    Key k;
    k.b = {s.temp, s.oxygen, s.oceans, s.flags};
    // Unmerged heat and plants go in the key, capped so they fit a byte; no
    // generation can use more than the cap.
    const int fields[] = {Heat, Plants, Energy, HeatProd, EnergyProd, MoneyProd, Tr, Spare};
    for (int i = 0; i < 8; ++i) k.b[4 + i] = std::min<int>(s.v[fields[i]], 255);
    k.b[4] = s.v[Heat] & 255;
    k.b[12] = s.v[Heat] >> 8;
    return k;
}

S state_of(const Key& k, int money, int plant_prod) {
    S s;
    s.temp = k.b[0];
    s.oxygen = k.b[1];
    s.oceans = k.b[2];
    s.flags = k.b[3];
    const int fields[] = {Heat, Plants, Energy, HeatProd, EnergyProd, MoneyProd, Tr, Spare};
    for (int i = 0; i < 8; ++i) s.v[fields[i]] = k.b[4 + i];
    s.v[Heat] += k.b[12] << 8;
    s.v[Money] = money;
    s.v[PlantProd] = plant_prod;  // fixed by the corporation when there are no cards
    return s;
}

// Rises with every action.
int progress(const S& s) {
    return s.temp + s.oxygen + s.oceans + s.v[EnergyProd] + (kLandSpaces - s.v[Spare]) +
           (s.flags & 2);
}

using Table = std::unordered_map<Key, int, Hash>;  // richest money per key

bool improve(Table& table, const Key& key, int money) {
    auto [it, added] = table.try_emplace(key, money);
    if (added) return true;
    it->second = std::max(it->second, money);
    return false;
}

// Returns the first generation in which the relaxed game can be terraformed.
// If the state limit is hit, the generation reached is still a valid bound.
int solve(size_t limit, bool verbose, bool& finished) {
    S first = start();
    int plant_prod = first.v[PlantProd];
    settle(first);
    Table front = {{key_of(first), first.v[Money]}};
    finished = false;
    for (int gen = 1; gen <= 60; ++gen) {
        Table table;
        std::vector<std::vector<Key>> buckets(512);
        for (const auto& [key, money] : front) {
            table.emplace(key, money);
            buckets[progress(state_of(key, money, plant_prod))].push_back(key);
        }
        Table next;
        for (size_t level = 0; level < buckets.size(); ++level) {
            for (const Key& key : buckets[level]) {
                S s = state_of(key, table.at(key), plant_prod);
                if (s.temp == mars::kTempSteps && s.oxygen == mars::kMaxOxygen &&
                    s.oceans == mars::kMaxOceans) {
                    finished = true;
                    return gen;
                }
                for (int a = 0; a < kActions; ++a) {
                    S child = s;
                    if (!act(child, a)) continue;
                    settle(child);
                    Key k = key_of(child);
                    if (improve(table, k, child.v[Money])) buckets[progress(child)].push_back(k);
                }
                produce(s);
                settle(s);
                improve(next, key_of(s), s.v[Money]);
            }
            std::vector<Key>().swap(buckets[level]);
            if (table.size() > limit) return gen;  // no earlier generation can finish
        }
        if (verbose) {
            std::printf("    gen %2d: %zu reachable, %zu kept\n", gen, table.size(), next.size());
            std::fflush(stdout);
        }
        front = std::move(next);
    }
    return 61;
}

}  // namespace

// Usage: bound <corporation index> [--grain N] [--oceans] [--limit N] [-v]
int main(int argc, char** argv) {
    if (argc < 2) return 1;
    g_corp = static_cast<Corp>(std::atoi(argv[1]));
    size_t limit = 30000000;
    bool verbose = false;
    for (int i = 2; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--grain") && i + 1 < argc) g_grain = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--limit") && i + 1 < argc) limit = std::atoll(argv[++i]);
        else if (!std::strcmp(argv[i], "--merge-plants")) g_merge_plants = true;
        else if (!std::strcmp(argv[i], "--merge-heat")) g_merge_heat = true;
        else if (!std::strcmp(argv[i], "--oceans")) g_sorted_adjacency = false;
        else if (!std::strcmp(argv[i], "-v")) verbose = true;
    }
    load_bonuses();
    bool finished = false;
    int gen = solve(limit, verbose, finished);
    std::printf("%-32s grain %d %s%s%s: bound gen %d%s\n", mars::corp_name(g_corp), g_grain,
                g_sorted_adjacency ? "sorted" : "oceans", g_merge_plants ? " merge-plants" : "",
                g_merge_heat ? " merge-heat" : "", gen, finished ? "" : " (state limit hit)");
}
