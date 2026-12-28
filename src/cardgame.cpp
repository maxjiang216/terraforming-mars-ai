#include "cardgame.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <memory>

namespace mars {
namespace {

using CardSet = std::bitset<kMaxCards>;

// Sets of cards the inner loops need, so that they need not visit all cards.
struct Index {
    const Card* card = cards().data();
    CardSet discount, steel, titanium, slack, off_map_city, microbe, heat_capped, actions;
    Index() {
        for (int i = 0; i < kMaxCards; ++i) {
            const Card& c = card[i];
            discount[i] = c.discount;
            steel[i] = c.steel_value;
            titanium[i] = c.titanium_value;
            slack[i] = c.requirement_slack;
            off_map_city[i] = c.is_city && !c.city;
            microbe[i] = c.tags[Microbe];
            heat_capped[i] = c.max_temp < kTempSteps;
            actions[i] = !c.actions.empty();
        }
    }
};
const Index& index() {
    static const Index i;
    return i;
}
template <class F>
void each(const CardSet& set, F f) {
    for (size_t i = set._Find_first(); i < set.size(); i = set._Find_next(i)) f(static_cast<int>(i));
}

int index_of(const char* name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (!std::strcmp(cards()[i].name, name)) return static_cast<int>(i);
    return -1;
}

// Cards whose lasting effects are triggers.
struct Triggers {
    int arctic_algae = index_of("Arctic Algae");
    int rover = index_of("Rover Construction");
    int immigrant = index_of("Immigrant City");
    int standard_tech = index_of("Standard Technology");
    int media_group = index_of("Media Group");
    int aerobraking = index_of("Optimal Aerobraking");
    int decomposers = index_of("Decomposers");
    int ecological_zone = index_of("Ecological Zone");
    int herbivores = index_of("Herbivores");
    int olympus = index_of("Olympus Conference");
    int pets = index_of("Pets");
    int viral = index_of("Viral Enhancers");
    int robotic = index_of("Robotic Workforce");
    int media_archives = index_of("Media Archives");
    int virus = index_of("Virus");
};
const Triggers& triggers() {
    static const Triggers t;
    return t;
}
bool has(const Game& g, int card) { return card >= 0 && g.played[card]; }

std::array<int, kResources> stocks(const State& s) {
    return {s.money, s.steel, s.titanium, s.plants, s.energy, s.heat};
}
std::array<int, kResources> productions(const State& s) {
    return {s.money_prod, s.steel_prod, s.titanium_prod, s.plant_prod, s.energy_prod, s.heat_prod};
}
int16_t& stock_ref(State& s, int r) {
    int16_t* p[] = {&s.money, &s.steel, &s.titanium, &s.plants, &s.energy, &s.heat};
    return *p[r];
}
int16_t& prod_ref(State& s, int r) {
    int16_t* p[] = {&s.money_prod, &s.steel_prod, &s.titanium_prod,
                    &s.plant_prod, &s.energy_prod, &s.heat_prod};
    return *p[r];
}
void add_stock(State& s, int r, int n) { stock_ref(s, r) = std::min(999, stock_ref(s, r) + n); }

// What the cards in play and the corporation change about paying and requirements.
struct Terms {
    int steel = 2, titanium = 3, slack = 0, discount = 0;
    std::array<int, kTags> tag_discount{};

    explicit Terms(const Game& g) {
        const Index& x = index();
        each(g.played & x.steel, [&](int i) { steel += x.card[i].steel_value; });
        each(g.played & x.titanium, [&](int i) { titanium += x.card[i].titanium_value; });
        each(g.played & x.slack, [&](int i) { slack += x.card[i].requirement_slack; });
        each(g.played & x.discount, [&](int i) {
            const Card& d = x.card[i];
            (d.discount_tag < 0 ? discount : tag_discount[d.discount_tag]) += d.discount;
        });
        if (g.s.corp == Corp::PhoboLog) ++titanium;
        if (g.s.corp == Corp::ThorGate) tag_discount[Power] += 3;
        if (g.s.corp == Corp::Teractor) tag_discount[Earth] += 3;
        if (g.s.corp == Corp::Inventrix) slack += 2;
        if (g.special_design) slack += 2;
        if (g.indentured) discount += 8;
    }
};

int price(const Terms& terms, const Card& c) {
    int cost = c.cost - terms.discount;
    for (int t = 0; t < kTags; ++t) cost -= c.tags[t] ? terms.tag_discount[t] : 0;
    return std::max(cost, 0);
}

// Pays with metal first (without waste), then money, then Helion heat, and only
// then by overpaying with metal. Leaves the state unchanged when unaffordable.
bool pay(State& state, const Terms& terms, int cost, bool steel, bool titanium) {
    int money = state.money, heat = state.heat, st = state.steel, ti = state.titanium;
    auto metal = [&](int& have, int value, bool overpay) {
        int units = std::min(have, overpay ? (cost + value - 1) / value : cost / value);
        have -= units;
        cost = std::max(0, cost - units * value);
    };
    if (titanium) metal(ti, terms.titanium, false);
    if (steel) metal(st, terms.steel, false);
    int from_money = std::min(money, cost);
    money -= from_money;
    cost -= from_money;
    if (state.corp == Corp::Helion) {
        int from_heat = std::min(heat, cost);
        heat -= from_heat;
        cost -= from_heat;
    }
    if (cost && steel) metal(st, terms.steel, true);
    if (cost && titanium) metal(ti, terms.titanium, true);
    if (cost) return false;
    state.money = money, state.heat = heat, state.steel = st, state.titanium = ti;
    return true;
}

// Can the price be paid and the card's own resource costs still be met?
bool affordable(const Game& g, const Terms& terms, const Card& c) {
    State copy = g.s;
    if (!pay(copy, terms, price(terms, c), c.tags[Building], c.tags[Space_])) return false;
    auto left = stocks(copy);
    for (int r = 0; r < kResources; ++r)
        if (left[r] + c.stock[r] < 0) return false;
    return true;
}

std::array<int, kResources> production_of(const Card& c, int option) {
    auto prod = c.prod;
    if (!c.alternatives.empty())
        for (int r = 0; r < kResources; ++r) prod[r] += c.alternatives[option][r];
    return prod;
}

int options(const Card& c) {
    if (!c.alternatives.empty()) return static_cast<int>(c.alternatives.size());
    if (c.other_stock != std::array<int, kResources>{}) return 2;
    return c.special == Special::Insulation ? 2 : 1;
}

// The neutral setup discarded four cards, whose costs place the neutral tiles. Any four
// that give the same tiles will do, so no card is ruled out by name: a card can be played
// as long as four such cards stay unused. For each of the four, the cards that fit:
const std::array<CardSet, 4>& setup_choices() {
    static const auto fits = [] {
        std::array<CardSet, 4> out;
        const NeutralLayout& best = best_neutral_layout();
        for (int p = 0; p < 4; ++p)
            for (size_t i = 0; i < cards().size(); ++i) {
                auto costs = best.costs;
                costs[p] = cards()[i].cost;
                const NeutralLayout same = place_neutrals(costs);
                if (same.cities == best.cities && same.greeneries == best.greeneries) out[p].set(i);
            }
        return out;
    }();
    return fits;
}

// Four different unused cards exist if every group of k places has k cards to
// choose from (Hall's theorem).
bool spare_for_setup(const Game& g, int id) {
    if (g.dealt) return true;
    struct Group { CardSet fits; size_t needed; };
    static const auto groups = [] {
        std::array<Group, 15> out;
        for (unsigned places = 1; places < 16; ++places) {
            CardSet any;
            for (int p = 0; p < 4; ++p)
                if (places >> p & 1) any |= setup_choices()[p];
            out[places - 1] = {any, static_cast<size_t>(std::popcount(places))};
        }
        return out;
    }();
    for (const Group& x : groups)
        if (x.fits[id] && (x.fits & ~g.used).count() <= x.needed) return false;
    return true;
}

int cities_in_play(const Game& g, bool on_mars) {
    int n = std::popcount(g.s.cities | g.s.neutral_cities);
    if (!on_mars) n += static_cast<int>((g.played & index().off_map_city).count());
    return n;
}

// Can the card still turn its counters into terraforming?
bool uses_counters(const Game& g, int id) {
    for (const CardAction& a : cards()[id].actions)
        if (a.need_counter && !(a.temperature && g.s.temp >= kTempSteps) && !(a.oxygen && g.s.oxygen >= kMaxOxygen))
            return true;
    return false;
}

// The card furthest from its next use of microbes, or -1.
int feed_target(const Game& g) {
    int best = -1, most = -1000;
    each(g.played & index().microbe, [&](int i) {
        if (!uses_counters(g, i)) return;
        for (const CardAction& a : cards()[i].actions)
            if (a.need_counter && a.need_counter - g.counter[i] > most)
                most = a.need_counter - g.counter[i], best = i;
    });
    return best;
}

// The microbe card Search For Life turns up: one we are least likely to want.
int reveal_target(const Game& g) {
    static const auto order = [] {
        std::vector<int> ids;
        for (const char* name : {"Virus", "Ants", "Tardigrades", "Decomposers"}) ids.push_back(index_of(name));
        for (size_t i = 0; i < cards().size(); ++i)
            if (cards()[i].tags[Microbe] && std::find(ids.begin(), ids.end(), static_cast<int>(i)) == ids.end())
                ids.push_back(static_cast<int>(i));
        return ids;
    }();
    for (int id : order)
        if (!g.used[id] && spare_for_setup(g, id)) return id;
    return -1;
}

// Production box of a card already in play, as Robotic Workforce would repeat it.
std::array<int, kResources> copied_production(const Game& g, int id) {
    const Card& c = cards()[id];
    auto prod = c.prod;
    if (c.tag_prod.per) prod[c.tag_prod.resource] += g.tags[c.tag_prod.tag] / c.tag_prod.per;
    if (c.special == Special::MiningRights && g.mined[0]) ++prod[g.mined[0] - 1];
    if (c.special == Special::MiningArea && g.mined[1]) ++prod[g.mined[1] - 1];
    return prod;
}

bool can_copy(const Game& g, const Terms& terms, int id) {
    const int robotic = triggers().robotic;
    if (g.used[robotic] || !g.s.hand || !g.played[id] || !cards()[id].tags[Building] || !copies(id)) return false;
    auto prod = copied_production(g, id), have = productions(g.s);
    bool gain = false;
    for (int r = 0; r < kResources; ++r) {
        if (have[r] + prod[r] < (r == MC ? -5 : 0)) return false;
        gain |= prod[r] > 0;
    }
    return gain && affordable(g, terms, cards()[robotic]) && spare_for_setup(g, robotic);
}

bool can_play(const Game& g, const Terms& terms, int id, int option) {
    const State& s = g.s;
    if (g.used[id] || !s.hand) return false;
    const Card& c = index().card[id];
    if ( option >= options(c)) return false;
    if (id == triggers().robotic) return false;  // played through can_copy()
    // Events without any effect are legal, but worth a move only as triggers.
    if (c.special == Special::NoEffect && !has(g, triggers().media_group) &&
        s.corp != Corp::InterplanetaryCinematics &&
        !(id == triggers().virus && (has(g, triggers().viral) || has(g, triggers().decomposers))))
        return false;

    const int slack = terms.slack;
    if (s.temp < c.min_temp - slack || s.temp > c.max_temp + slack) return false;
    if (s.oxygen < c.min_oxygen - slack || s.oxygen > c.max_oxygen + slack) return false;
    if (s.oceans < c.min_oceans - slack || s.oceans > c.max_oceans + slack) return false;
    for (int t = 0; t < kTags; ++t)
        if (g.tags[t] < c.req_tags[t]) return false;
    if (std::popcount(s.greeneries) < c.req_greeneries) return false;
    if (std::popcount(s.cities | s.neutral_cities) < c.req_cities) return false;
    if (c.req_steel_prod && !s.steel_prod) return false;
    if (c.req_titanium_prod && !s.titanium_prod) return false;

    auto prod = production_of(c, option);
    auto have = productions(s);
    for (int r = 0; r < kResources; ++r) {
        if (have[r] + prod[r] < (r == MC ? -5 : 0)) return false;
    }
    if (c.special == Special::Insulation && s.heat_prod < 1 + option) return false;
    return affordable(g, terms, c) && spare_for_setup(g, id);
}

Mask free_spaces(const State& s) {
    Mask taken = s.ocean_tiles | s.greeneries | s.cities | s.neutral_greeneries | s.neutral_cities |
                 s.special_tiles;
    return ~taken & ((Mask{1} << kSpaces) - 1);
}

// A tile outside the ordinary placement rules. Returns false if `allowed` is empty.
bool place_special(State& s, Mask State::* layer, Mask allowed) {
    int best = -1, best_value = -1;
    for (Mask m = allowed & free_spaces(s); m; m &= m - 1) {
        int i = std::countr_zero(m);
        const Space& space = board()[i];
        int value = 5 * space.plants + 2 * space.cards + space.steel + space.titanium +
                    4 * std::popcount(space.neighbours & s.ocean_tiles);
        if (value > best_value) best = i, best_value = value;
    }
    if (best < 0) return false;
    best = pick_space(allowed & free_spaces(s), best);
    const Space& space = board()[best];
    s.plants += space.plants;
    s.steel += space.steel;
    s.titanium += space.titanium;
    s.hand += space.cards;
    s.money += 2 * std::popcount(space.neighbours & s.ocean_tiles);
    if (s.corp == Corp::MiningGuild && (space.steel || space.titanium)) ++s.steel_prod;
    s.*layer |= bit(best);
    return true;
}

template <class Predicate>
Mask spaces_where(Predicate p) {
    Mask m = 0;
    for (int i = 0; i < kSpaces; ++i)
        if (p(board()[i])) m |= bit(i);
    return m;
}

Mask restriction(const State& s, Where where) {
    switch (where) {
        case Where::OceanArea: return spaces_where([](const Space& a) { return a.ocean_area; });
        case Where::Volcano: return spaces_where([](const Space& a) { return a.volcanic; });
        case Where::Isolated: {
            Mask tiles = s.ocean_tiles | s.greeneries | s.cities | s.neutral_greeneries | s.neutral_cities | s.special_tiles;
            return spaces_where([&](const Space& a) { return !(a.neighbours & tiles); });
        }
        default: return ~Mask{0};
    }
}

void greenery_from(State& s, Where where) {
    if (where == Where::OceanArea) {  // Mangrove and the like
        if (place_special(s, &State::greeneries, restriction(s, where))) raise_oxygen(s);
    } else {
        place(s, Tile::Greenery);
    }
}

// Places the best mining tile; returns the resource whose production rises, or -1.
int mine(State& s, bool adjacent_to_own) {
    Mask own = s.cities | s.greeneries | s.special_tiles;
    Mask metal = spaces_where([&](const Space& a) {
        return !a.ocean_area && !a.noctis && (a.steel || a.titanium) &&
               (!adjacent_to_own || (a.neighbours & own));
    }) & free_spaces(s);
    if (!metal) return -1;
    int spot = std::countr_zero(metal);
    for (Mask m = metal; m; m &= m - 1)  // titanium production is worth more
        if (board()[std::countr_zero(m)].titanium) {
            spot = std::countr_zero(m);
            break;
        }
    spot = pick_space(metal, spot);
    const Space& space = board()[spot];
    s.steel += space.steel;
    s.titanium += space.titanium;
    s.plants += space.plants;
    s.hand += space.cards;
    s.money += 2 * std::popcount(space.neighbours & s.ocean_tiles);
    if (s.corp == Corp::MiningGuild) ++s.steel_prod;
    s.special_tiles |= bit(spot);
    return space.titanium ? TI : ST;
}

// `copied` is the card whose production Robotic Workforce repeats.
void apply_card(Game& g, int id, int option, int copied = -1) {
    const Card& c = cards()[id];
    State& s = g.s;
    const Terms terms(g);
    pay(s, terms, price(terms, c), c.tags[Building], c.tags[Space_]);
    if (s.corp == Corp::CrediCor && c.cost >= 20) s.money += 4;
    g.indentured = false;
    g.special_design = false;
    --s.hand;
    g.used.set(id);
    if (c.type == Type::Event) {
        ++g.events;
    } else {
        g.played.set(id);
        for (int t = 0; t < kTags; ++t) g.tags[t] += c.tags[t];
    }
    g.card_vp += c.vp;

    g.counter[id] = c.counter;

    auto prod = copied >= 0 ? copied_production(g, copied) : production_of(c, option);
    const auto& stock = option && copied < 0 && c.other_stock != std::array<int, kResources>{} ? c.other_stock : c.stock;
    const int city_count = cities_in_play(g, c.cities_on_mars);
    for (int r = 0; r < kResources; ++r) {
        prod_ref(s, r) += prod[r] + c.city_prod[r] * city_count;
        add_stock(s, r, stock[r] + c.city_stock[r] * city_count);
    }
    if (c.tag_prod.per)  // tags of this card are already counted
        prod_ref(s, c.tag_prod.resource) += g.tags[c.tag_prod.tag] / c.tag_prod.per;

    for (int i = 0; i < c.temperature; ++i) raise_temperature(s);
    for (int i = 0; i < c.oxygen; ++i) raise_oxygen(s);
    for (int i = 0; i < c.oceans; ++i) place(s, Tile::Ocean);
    if (c.tr) s.tr += c.tr, s.tr_raised = true;
    if (c.greenery) greenery_from(s, c.greenery_on);
    if (c.city) {
        if (c.city_on == Where::Normal)
            place(s, Tile::City);
        else if (Mask fits = restriction(s, c.city_on) & legal_spaces(s, Tile::City))  // 0 would mean anywhere
            place(s, Tile::City, fits);
    }
    if (c.tile == TileOn::Land)
        place_special(s, &State::special_tiles,
                      spaces_where([](const Space& a) { return !a.ocean_area && !a.noctis; }) &
                          restriction(s, c.city_on));  // Natural Preserve only
    if (c.tile == TileOn::Volcanic)
        place_special(s, &State::special_tiles, restriction(s, Where::Volcano));
    if (c.tile == TileOn::Ocean)  // Mohole Area: on a space reserved for ocean
        place_special(s, &State::special_tiles, restriction(s, Where::OceanArea));
    if (c.tile == TileOn::City) place(s, Tile::City);
    s.hand += c.draw;
    g.drawn += c.draw;

    switch (c.special) {
        case Special::ArtificialLake:
            if (s.oceans < kMaxOceans &&
                place_special(s, &State::ocean_tiles,
                              spaces_where([](const Space& a) { return !a.ocean_area && !a.noctis; }))) {
                ++s.oceans;
                ++s.tr;
                s.tr_raised = true;
            }
            break;
        case Special::IndenturedWorkers: g.indentured = true; break;
        case Special::SpecialDesign: g.special_design = true; break;
        case Special::Insulation: {
            int n = option ? (s.heat_prod + 1) / 2 : s.heat_prod;
            s.heat_prod -= n;
            s.money_prod += n;
            break;
        }
        case Special::MiningRights:
        case Special::MiningArea: {
            int r = mine(s, c.special == Special::MiningArea);
            if (r >= 0) ++prod_ref(s, r), g.mined[c.special == Special::MiningArea] = r + 1;
            break;
        }
        case Special::NitrogenRich: s.plant_prod += g.tags[Plant] >= 3 ? 4 : 1; break;
        case Special::NoctisCity: {
            int i = std::countr_zero(spaces_where([](const Space& a) { return a.noctis; }));
            s.cities |= bit(i);
            s.plants += board()[i].plants;
            s.money += 2 * std::popcount(board()[i].neighbours & s.ocean_tiles);
            if (s.corp == Corp::TharsisRepublic) ++s.money_prod, s.money += 3;
            break;
        }
        case Special::TerraformingGanymede:
            s.tr += g.tags[Jovian];
            s.tr_raised = true;
            break;
        case Special::UrbanizedArea: {
            Mask cities = s.cities | s.neutral_cities, two = 0;
            for (int i = 0; i < kSpaces; ++i)
                if (std::popcount(board()[i].neighbours & cities) >= 2 && !board()[i].ocean_area &&
                    !board()[i].noctis)
                    two |= bit(i);
            // Rulebook reading: playable even when there is nowhere to put the city.
            if (place_special(s, &State::cities, two) && s.corp == Corp::TharsisRepublic)
                ++s.money_prod, s.money += 3;
            break;
        }
        case Special::EcologicalZone: {
            Mask green = s.greeneries | s.neutral_greeneries;
            // Rulebook reading: playable even when there is nowhere to put the tile.
            place_special(s, &State::special_tiles, spaces_where([&](const Space& a) {
                return !a.ocean_area && !a.noctis && (a.neighbours & green);
            }));
            break;
        }
        case Special::IndustrialCenter: {
            Mask cities = s.cities | s.neutral_cities;
            place_special(s, &State::special_tiles, spaces_where([&](const Space& a) {
                return !a.ocean_area && !a.noctis && (a.neighbours & cities);
            }));
            break;
        }
        case Special::MediaArchives: s.money += g.events; break;
        default: break;
    }

    // Effects on tags, which count the card's own.
    const int life = c.tags[Plant] + c.tags[Microbe] + c.tags[Animal];
    if (has(g, triggers().decomposers)) g.counter[triggers().decomposers] += life;
    if (has(g, triggers().ecological_zone)) g.counter[triggers().ecological_zone] += c.tags[Plant] + c.tags[Animal];
    if (life && has(g, triggers().viral)) {
        if (c.type != Type::Event && uses_counters(g, id)) g.counter[id] += life;
        else s.plants += life;
    }
    if (has(g, triggers().olympus))
        for (int i = 0; i < c.tags[Science]; ++i) {  // add a resource, then trade it for a card
            uint8_t& resource = g.counter[triggers().olympus];
            if (resource) ++s.hand, ++g.drawn;
            resource = !resource;
        }

    if (s.corp == Corp::InterplanetaryCinematics && c.type == Type::Event) s.money += 2;
    if (s.corp == Corp::SaturnSystems) s.money_prod += c.tags[Jovian];
    if (c.type == Type::Event && has(g, triggers().media_group)) s.money += 3;
    if (c.type == Type::Event && c.tags[Space_] && has(g, triggers().aerobraking))
        s.money += 3, s.heat += 3;
}

bool affordable_action(const Game& g, const Terms& terms, const CardAction& a) {
    const State& s = g.s;
    auto prod = productions(s);
    for (int r = 0; r < kResources; ++r)
        if (prod[r] + a.prod[r] < (r == MC ? -5 : 0)) return false;
    int cost = a.spend[MC] + 3 * a.buy;
    State copy = s;
    if (!pay(copy, terms, cost, a.steel_ok, a.titanium_ok)) return false;
    auto left = stocks(copy);
    for (int r = ST; r < kResources; ++r)
        if (left[r] < a.spend[r]) return false;
    return true;
}

bool can_use(const Game& g, const Terms& terms, int id, int option) {
    const Card& c = cards()[id];
    if (!g.played[id] || g.acted[id] || option >= static_cast<int>(c.actions.size())) return false;
    const CardAction& a = c.actions[option];
    bool power_infrastructure = c.special == Special::PowerInfrastructure;
    if (power_infrastructure) return g.s.energy > 0;
    if (g.counter[id] < a.need_counter) return false;
    if (a.feed && feed_target(g) < 0) return false;
    if (a.reveal && (g.counter[id] || reveal_target(g) < 0)) return false;  // one find is enough
    // Collecting resources matters only if the card can spend them on something.
    if (!g.dealt && a.add_counter &&
        std::none_of(c.actions.begin(), c.actions.end(),
                     [](const CardAction& x) { return x.need_counter > 0; }))
        return false;
    // Raising a full parameter does nothing.
    if (a.temperature && !a.ocean && !a.oxygen && g.s.temp >= kTempSteps) return false;
    if (a.ocean && g.s.oceans >= kMaxOceans) return false;
    return affordable_action(g, terms, a);
}

void use(Game& g, int id, int option) {
    const Card& c = cards()[id];
    State& s = g.s;
    g.acted.set(id);
    if (c.special == Special::PowerInfrastructure) {
        s.money += s.energy;
        s.energy = 0;
        return;
    }
    const CardAction& a = c.actions[option];
    pay(s, Terms(g), a.spend[MC] + 3 * a.buy, a.steel_ok, a.titanium_ok);
    for (int r = 0; r < kResources; ++r) {
        if (r != MC) stock_ref(s, r) -= a.spend[r];
        prod_ref(s, r) += a.prod[r];
        add_stock(s, r, a.stock[r]);
    }
    g.counter[id] += a.add_counter - a.need_counter;
    if (a.feed) g.counter[feed_target(g)] += a.feed;
    if (a.reveal) {
        g.used.set(reveal_target(g));
        ++g.drawn;
        g.counter[id] = 1;
    }
    if (a.temperature) raise_temperature(s);
    if (a.oxygen) raise_oxygen(s);
    if (a.ocean) place(s, Tile::Ocean);
    if (a.tr) s.tr += a.tr, s.tr_raised = true;
    s.hand += a.draw + a.buy;
    g.drawn += a.draw + a.buy;
}

void begin_research(Game& g, int offered) {
    g.research = true;
    g.bought = 0;
    g.drawn += offered;
}

}  // namespace

const std::vector<Card>& cards() {
    static const std::vector<Card> all = make_cards();
    return all;
}

bool copies(int id) { return options(cards()[id]) == 1; }

Game new_card_game(Corp corp) {
    Game g;
    g.s = new_game(corp);
    g.s.hand = corp == Corp::Inventrix ? 3 : 0;
    g.drawn = g.s.hand;
    auto tag = [&](TagId t) { ++g.tags[t]; };
    switch (corp) {
        case Corp::Ecoline: tag(Plant); break;
        case Corp::Helion: case Corp::PhoboLog: tag(Space_); break;
        case Corp::InterplanetaryCinematics: case Corp::TharsisRepublic: tag(Building); break;
        case Corp::MiningGuild: tag(Building); tag(Building); break;
        case Corp::Inventrix: tag(Science); break;
        case Corp::ThorGate: tag(Power); break;
        case Corp::Unmi: case Corp::Teractor: tag(Earth); break;
        case Corp::SaturnSystems: tag(Jovian); break;
        default: break;
    }
    begin_research(g, 10);
    return g;
}

namespace {
// Cards that the planet and a generous budget do not rule out; can_play() decides. Saves
// legal_moves() most of its calls.
CardSet candidates(const Game& g, const Terms& terms) {
    constexpr int kLevels = 64, kGroups = 8;  // groups: building, space and Earth tags
    struct Table {
        // Per parameter: cards whose minimum is at most a level, and whose maximum is at least it.
        std::array<std::array<CardSet, kLevels>, 3> low, high;
        std::array<std::array<CardSet, kLevels>, kGroups> cost;  // cards of the group costing at most that
        std::array<CardSet, kGroups> group;
    };
    static const auto table = [] {
        auto t = std::make_unique<Table>();
        for (size_t i = 0; i < cards().size(); ++i) {
            const Card& c = cards()[i];
            const int least[] = {c.min_temp, c.min_oxygen, c.min_oceans}, most[] = {c.max_temp, c.max_oxygen, c.max_oceans};
            const int group = !!c.tags[Building] + 2 * !!c.tags[Space_] + 4 * !!c.tags[Earth];
            t->group[group].set(i);
            for (int v = 0; v < kLevels; ++v) {
                for (int p = 0; p < 3; ++p) t->low[p][v][i] = least[p] <= v, t->high[p][v][i] = most[p] >= v;
                t->cost[group][v][i] = c.cost <= v;
            }
        }
        return t;
    }();
    const State& s = g.s;
    int budget = s.money + (s.corp == Corp::Helion ? s.heat : 0) + terms.discount;
    for (int t = 0; t < kTags; ++t)
        if (t != Earth && t != Space_ && t != Building) budget += terms.tag_discount[t];
    CardSet fits;
    for (int group = 0; group < kGroups; ++group) {
        int most = budget;
        if (group & 1) most += s.steel * terms.steel + terms.tag_discount[Building];
        if (group & 2) most += s.titanium * terms.titanium + terms.tag_discount[Space_];
        if (group & 4) most += terms.tag_discount[Earth];
        fits |= most >= kLevels ? table->group[group] : table->cost[group][std::max(most, 0)];
    }
    const int level[] = {s.temp, s.oxygen, s.oceans};
    for (int p = 0; p < 3; ++p)
        fits &= table->low[p][std::min(level[p] + terms.slack, kLevels - 1)] &
                table->high[p][std::max(level[p] - terms.slack, 0)];
    return fits;
}

// False if a standard action lacks the means: apply() looks for a space first, which is slow.
bool has_means(const State& s, Action a) {
    const int money = s.money + (s.corp == Corp::Helion ? s.heat : 0);
    switch (a) {
        case Action::Aquifer: return s.oceans < kMaxOceans && money >= 18;
        case Action::Greenery: return money >= 23;
        case Action::City: return money >= 25;
        case Action::ConvertPlants: return s.plants >= (s.corp == Corp::Ecoline ? 7 : 8);
        default: return true;
    }
}
}  // namespace

std::vector<int> legal_moves(const Game& g) {
    std::vector<int> moves;
    legal_moves(g, moves);
    return moves;
}

void legal_moves(const Game& g, std::vector<int>& moves) {
    moves.clear();
    if (g.over) return;
    moves.reserve(g.research ? 2 : 48);
    moves.push_back(kPass);
    if (g.research) {
        int limit = g.s.generation == 1 ? 10 : 4;
        State copy = g.s;
        if (g.bought < limit && g.drawn < 190 && pay(copy, Terms(g), 3, false, false)) moves.push_back(kBuy);
        return;
    }
    for (int a = 0; a < static_cast<int>(Action::Count); ++a) {
        if (!has_means(g.s, static_cast<Action>(a))) continue;
        State s = g.s;
        if (apply(s, static_cast<Action>(a))) moves.push_back(kStandard + a);
    }
    const Terms terms(g);
    // A card can be played while unused, copied or used once in play.
    // Real hands are small. Check them directly and skip passive cards
    // unless Robotic Workforce can copy a building.
    CardSet visit = g.played;
    if (g.used[triggers().robotic]) visit &= index().actions & ~g.acted;
    if (g.s.hand) visit |= g.dealt ? ~g.used : (candidates(g, terms) & ~g.used);
    each(visit, [&](int id) {
        if (!g.used[id]) {
            if (can_play(g, terms, id, 0)) moves.push_back(kPlay + id);
            if (options(cards()[id]) > 1 && can_play(g, terms, id, 1)) moves.push_back(kPlayAlt + id);
        }
        if (g.played[id]) {
            if (can_copy(g, terms, id)) moves.push_back(kPlayAlt + id);
            for (int option = 0; option < 2; ++option)
                if (can_use(g, terms, id, option)) moves.push_back(kUse + 2 * id + option);
        }
    });
}

bool is_legal(const Game& g, int move) {
    if (g.over) return false;
    if (move == kPass) return true;
    if (g.research) {
        State copy = g.s;
        return move == kBuy && g.bought < (g.s.generation == 1 ? 10 : 4) && g.drawn < 190 &&
               pay(copy, Terms(g), 3, false, false);
    }
    if (move < kStandard) return false;
    if (move < kPlay) {
        State s = g.s;
        return apply(s, static_cast<Action>(move - kStandard));
    }
    if (move < kPlayAlt)
        return move - kPlay < static_cast<int>(cards().size()) && can_play(g, Terms(g), move - kPlay, 0);
    if (move < kUse) {
        int id = move - kPlayAlt;
        return id < static_cast<int>(cards().size()) && (copies(id) ? can_copy(g, Terms(g), id) : can_play(g, Terms(g), id, 1));
    }
    int id = (move - kUse) / 2;
    return id < static_cast<int>(cards().size()) && can_use(g, Terms(g), id, (move - kUse) % 2);
}

bool dominates(const Game& a, const Game& b) {
    if ((a.used & ~b.used).any()) return false;
    int ahead = a.s.temp - b.s.temp;
    if (ahead < 0) return false;
    Game other = b;
    other.used = a.used;
    // Media Archives would pay b more for the events it has played.
    if (!a.used[triggers().media_archives]) other.s.money += std::max(0, b.events - a.events);
    if (ahead) {
        // UNMI may want the raise itself; 0 C places an ocean.
        constexpr int kZero = 15;
        if (a.s.corp == Corp::Unmi || (b.s.temp < kZero && a.s.temp >= kZero)) return false;
        constexpr int kMostSlack = 6;  // Inventrix, Special Design, Adaptation Technology
        bool lost = false;
        each(index().heat_capped & ~a.used, [&](int i) {
            const int most = index().card[i].max_temp;
            lost |= a.s.temp > most && b.s.temp <= most + kMostSlack;
        });
        if (lost) return false;
        other.s.temp = a.s.temp;
        other.s.tr += ahead;
        for (int bonus : {3, 5})  // -24 C and -20 C
            other.s.heat_prod += b.s.temp < bonus && a.s.temp >= bonus;
    }
    return at_least(a, other);
}

bool at_least(const Game& a, const Game& b) {
    const State &s = a.s, &t = b.s;
    if (a.used != b.used || a.played != b.played || a.acted != b.acted || a.tags != b.tags ||
        a.mined != b.mined || a.research != b.research || a.over != b.over ||
        a.indentured != b.indentured || a.special_design != b.special_design || a.bought != b.bought ||
        a.drawn > b.drawn || a.card_vp < b.card_vp)
        return false;
    if (s.corp != t.corp || s.generation != t.generation || s.temp != t.temp || s.oxygen != t.oxygen ||
        s.oceans != t.oceans || s.ocean_tiles != t.ocean_tiles || s.greeneries != t.greeneries ||
        s.cities != t.cities || s.special_tiles != t.special_tiles || s.unmi_used != t.unmi_used ||
        s.tr_raised < t.tr_raised || s.tr < t.tr || s.hand < t.hand)
        return false;
    auto have = stocks(s), want = stocks(t), making = productions(s), wanted = productions(t);
    for (int r = 0; r < kResources; ++r)
        if (have[r] < want[r] || making[r] < wanted[r]) return false;
    for (int i = 0; i < kMaxCards; ++i)
        if (a.counter[i] < b.counter[i]) return false;
    return true;
}

void play(Game& g, int move) {
    State& s = g.s;
    if (g.research) {
        if (move == kBuy) {
            pay(s, Terms(g), 3, false, false);
            ++g.bought;
            ++s.hand;
        } else {
            g.research = false;
        }
        return;
    }
    if (move == kPass) {
        bool finished = s.terraformed();
        produce(s);
        g.acted.reset();
        g.indentured = g.special_design = false;
        if (finished || s.generation > kMaxGeneration)
            g.over = true;
        else
            begin_research(g, 4);
        return;
    }

    int oceans = s.oceans;
    int cities = std::popcount(s.cities);
    int greeneries = std::popcount(s.greeneries);
    int off_map = 0;
    if (move < kPlay) {
        Action a = static_cast<Action>(move - kStandard);
        apply(s, a);
        bool project = a == Action::PowerPlant || a == Action::Asteroid || a == Action::Aquifer ||
                       a == Action::Greenery || a == Action::City;
        if (project && has(g, triggers().standard_tech)) s.money += 3;
    } else if (move < kUse) {
        int id = (move - kPlay) % kMaxCards;
        if (move >= kPlayAlt && copies(id)) {
            apply_card(g, triggers().robotic, 0, id);
            return;  // places nothing
        }
        off_map = cards()[id].is_city && !cards()[id].city;
        apply_card(g, id, move >= kPlayAlt);
    } else {
        use(g, (move - kUse) / 2, (move - kUse) % 2);
    }
    int new_cities = std::popcount(s.cities) - cities + off_map;
    if (has(g, triggers().arctic_algae)) s.plants += 2 * (s.oceans - oceans);
    if (s.corp == Corp::TharsisRepublic) s.money += 3 * off_map;  // cities on Mars are paid when placed
    if (has(g, triggers().rover)) s.money += 2 * new_cities;
    if (has(g, triggers().immigrant)) s.money_prod += new_cities;
    if (has(g, triggers().pets)) g.counter[triggers().pets] += new_cities;
    if (has(g, triggers().herbivores))
        g.counter[triggers().herbivores] += std::popcount(s.greeneries) - greeneries;
}

int score(const Game& g) {
    int vp = final_vp(g.s) + g.card_vp;
    for (size_t i = g.played._Find_first(); i < kMaxCards; i = g.played._Find_next(i)) {
        const Card& c = cards()[i];
        if (!g.counter[i]) continue;
        if (c.counters_per_vp) vp += g.counter[i] / c.counters_per_vp;
        vp += c.counter_vp;
    }
    return vp;
}

std::array<int, 4> setup_cards(const Game& g) {
    std::array<int, 4> pick{-1, -1, -1, -1};
    const auto& costs = best_neutral_layout().costs;
    CardSet left = ~g.used;
    auto choose = [&](auto& self, int p) -> bool {
        if (p == 4) return true;
        for (bool usual : {true, false})  // the usual cost first
            for (size_t i = 0; i < cards().size(); ++i) {
                if (!left[i] || !setup_choices()[p][i] || (cards()[i].cost == costs[p]) != usual) continue;
                left.reset(i), pick[p] = static_cast<int>(i);
                if (self(self, p + 1)) return true;
                left.set(i);
            }
        return false;
    };
    if (!choose(choose, 0)) pick.fill(-1);
    return pick;
}

Payment payment(const Game& g, int move) {
    if (move < kPlay || move >= kMoves) return {};
    const Terms terms(g);
    State s = g.s;
    bool steel, titanium;
    if (move < kUse) {
        int id = (move - kPlay) % kMaxCards;
        if (move >= kPlayAlt && copies(id)) id = index_of("Robotic Workforce");
        const Card& c = cards()[id];
        steel = c.tags[Building], titanium = c.tags[Space_];
        pay(s, terms, price(terms, c), steel, titanium);
    } else {
        const Card& c = cards()[(move - kUse) / 2];
        if (c.actions.empty()) return {};
        const CardAction& a = c.actions[(move - kUse) % 2];
        steel = a.steel_ok, titanium = a.titanium_ok;
        pay(s, terms, a.spend[MC] + 3 * a.buy, steel, titanium);
    }
    return {g.s.money - s.money, g.s.steel - s.steel, g.s.titanium - s.titanium, g.s.heat - s.heat, (steel && g.s.steel) || (titanium && g.s.titanium)};
}

std::string move_name(int move) {
    if (move == kPass) return "pass";
    if (move == kBuy) return "buy";
    if (move < kPlay) return action_name(static_cast<Action>(move - kStandard));
    if (move >= kPlayAlt && move < kUse && copies(move - kPlayAlt))
        return std::string("[Robotic Workforce: ") + cards()[move - kPlayAlt].name + "]";
    if (move < kUse)
        return std::string("[") + cards()[(move - kPlay) % kMaxCards].name +
               (move >= kPlayAlt ? " (b)]" : "]");
    return std::string("use[") + cards()[(move - kUse) / 2].name + ((move - kUse) % 2 ? " (b)]" : "]");
}

}  // namespace mars
