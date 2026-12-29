#include "duel.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <numeric>

#include "card_sets.hpp"

namespace mars::duel {
namespace {

int id_of(const char* name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (!std::strcmp(cards()[i].name, name)) return static_cast<int>(i);
    std::fprintf(stderr, "no card %s\n", name);
    std::abort();
}

// Lowering "any" production, and what events take from another player.
struct Attack { int8_t resource = -1, steps = 0; };
// Cards that put microbes or animals on other cards.
struct Gift { int8_t microbes = 0, animals = 0, any = 0, plants = 0; };  // plants: to take instead

struct Tables {
    const Card* card = cards().data();
    int guild = id_of("Inventors' Guild"), network = id_of("Business Network"), rails = id_of("Martian Rails");
    int infrastructure = id_of("Power Infrastructure"), search = id_of("Search For Life"), university = id_of("Mars University");
    int olympus = id_of("Olympus Conference"), physics = id_of("Physics Complex"), pets = id_of("Pets");
    int predators = id_of("Predators"), ants = id_of("Ants"), habitats = id_of("Protected Habitats");
    int algae = id_of("Arctic Algae"), rover = id_of("Rover Construction"), immigrant = id_of("Immigrant City");
    int herbivores = id_of("Herbivores"), decomposers = id_of("Decomposers"), zone = id_of("Ecological Zone");
    int viral = id_of("Viral Enhancers"), robotic = id_of("Robotic Workforce"), media = id_of("Media Group");
    int aerobraking = id_of("Optimal Aerobraking"), standard = id_of("Standard Technology"), toll = id_of("Toll Station");
    int virus = id_of("Virus"), sabotage = id_of("Sabotage"), raiders = id_of("Hired Raiders"), claim = id_of("Land Claim");
    int flooding = id_of("Flooding"), contacts = id_of("Business Contacts"), contest = id_of("Invention Contest");
    int capital = id_of("Capital"), commercial = id_of("Commercial District"), shuttles = id_of("Immigration Shuttles");
    int fungus = id_of("Symbiotic Fungus"), extreme = id_of("Extreme-Cold Fungus"), insulation = id_of("Insulation");
    std::array<int, 3> jovian_vp{id_of("Ganymede Colony"), id_of("Io Mining Industries"), id_of("Water Import From Europa")};
    std::array<int8_t, kMaxCards> holder, action;
    std::array<int16_t, kHolders> holder_at;
    std::array<int16_t, kActionCards> action_at;
    std::array<Attack, kMaxCards> attack{};
    std::array<Gift, kMaxCards> gift{};
    std::array<uint8_t, kMaxCards> takes_plants{};
    Bits base, all, discount, metal, slack, counted, animals, microbes;
    Mask land = 0, sea = 0, volcano = 0, mines = 0, titanium = 0;
    int noctis = 0;

    Tables() {
        holder.fill(-1), action.fill(-1), holder_at.fill(-1), action_at.fill(-1);
        int holders = 0, actions = 0;
        for (int i = 0; i < kMaxCards; ++i) {
            const Card& c = card[i];
            all.set(i), base.set(i);
            bool holds = c.counters_per_vp || i == physics || i == search || i == olympus;
            for (const CardAction& a : c.actions) holds |= a.need_counter > 0;
            if (holds) {
                if (holders == kHolders) std::abort();
                holder[i] = static_cast<int8_t>(holders), holder_at[holders++] = static_cast<int16_t>(i);
                if (c.tags[Animal]) animals.set(i);
                if (c.tags[Microbe]) microbes.set(i);
            }
            if (!c.actions.empty() || i == rails || i == infrastructure || i == fungus) {
                if (actions == kActionCards) std::abort();
                action[i] = static_cast<int8_t>(actions), action_at[actions++] = static_cast<int16_t>(i);
            }
            if (c.discount) discount.set(i);
            if (c.steel_value || c.titanium_value) metal.set(i);
            if (c.requirement_slack) slack.set(i);
        }
        for (const char* n : kCorporateEra) base.reset(id_of(n));
        auto lowers = [&](const char* n, int resource, int steps) { attack[id_of(n)] = {static_cast<int8_t>(resource), static_cast<int8_t>(steps)}; };
        lowers("Biomass Combustors", PL, 1), lowers("Birds", PL, 2), lowers("Fish", PL, 1), lowers("Small Animals", PL, 1);
        lowers("Herbivores", PL, 1), lowers("Cloud Seeding", HE, 1), lowers("Heat Trappers", HE, 2), lowers("Hackers", MC, 2);
        lowers("Asteroid Mining Consortium", TI, 1), lowers("Great Escarpment Consortium", ST, 1);
        lowers("Energy Tapping", EN, 1), lowers("Power Supply Consortium", EN, 1);
        for (auto [n, k] : {std::pair{"Asteroid", 3}, {"Big Asteroid", 4}, {"Comet", 3}, {"Deimos Down", 8}, {"Giant Ice Asteroid", 6}, {"Mining Expedition", 2}})
            takes_plants[id_of(n)] = static_cast<uint8_t>(k);
        gift[id_of("Imported Hydrogen")] = {3, 2, 0, 3}, gift[id_of("Large Convoy")] = {0, 4, 0, 5};
        gift[id_of("Local Heat Trapping")] = {0, 2, 0, 4}, gift[id_of("Imported Nitrogen")] = {3, 2, 0, 0};
        gift[id_of("Aerobraked Ammonia Asteroid")] = {2, 0, 0, 0}, gift[id_of("Eos Chasma National Park")] = {0, 1, 0, 0};
        gift[id_of("CEO's Favorite Project")] = {0, 0, 1, 0};
        for (int i = 0; i < kSpaces; ++i) {
            const Space& a = board()[i];
            if (a.noctis) noctis = i;
            else if (a.ocean_area) sea |= bit(i);
            else land |= bit(i);
            if (a.volcanic) volcano |= bit(i);
            if (!a.ocean_area && !a.noctis && (a.steel || a.titanium)) mines |= bit(i);
            if (a.titanium) titanium |= bit(i);
        }
    }
};
const Tables& tab() {
    static const Tables t;
    return t;
}

int stock_of(const Side& s, int r) { return s.stock[r]; }
bool has(const Side& s, int card) { return s.played[card]; }
uint8_t& counter(Side& s, int card) { return s.counter[tab().holder[card]]; }
int count(const Side& s, int card) { return s.counter[tab().holder[card]]; }
void add_counter(Side& s, int card, int n) {
    uint8_t& c = counter(s, card);
    c = static_cast<uint8_t>(std::clamp(c + n, 0, 255));
}
bool is(const Side& s, Corp c) { return s.corp == static_cast<int>(c); }
int money(const Side& s) { return s.stock[MC] + (is(s, Corp::Helion) ? s.stock[HE] : 0); }
int plants_needed(const Side& s) { return is(s, Corp::Ecoline) ? 7 : 8; }

// Metal first (without waste), then money, then Helion's heat, and only then metal with waste.
bool pay(Side& s, int cost, int steel, int titanium) {  // what a unit is worth, or 0
    int have = s.stock[MC], heat = s.stock[HE], st = s.stock[ST], ti = s.stock[TI];
    auto metal = [&](int& units, int value, bool waste) {
        if (!value) return;
        const int n = std::min(units, waste ? (cost + value - 1) / value : cost / value);
        units -= n, cost = std::max(0, cost - n * value);
    };
    metal(ti, titanium, false), metal(st, steel, false);
    const int from = std::min(have, cost);
    have -= from, cost -= from;
    if (cost && is(s, Corp::Helion)) {
        const int warm = std::min(heat, cost);
        heat -= warm, cost -= warm;
    }
    if (cost) metal(st, steel, true);
    if (cost) metal(ti, titanium, true);
    if (cost) return false;
    s.stock[MC] = static_cast<int16_t>(have), s.stock[HE] = static_cast<int16_t>(heat);
    s.stock[ST] = static_cast<int16_t>(st), s.stock[TI] = static_cast<int16_t>(ti);
    return true;
}
bool pay(Side& s, int cost) { return pay(s, cost, 0, 0); }
// The same with less metal than pay() would take (Move::save).
bool pay(Side& s, int cost, int steel, int titanium, uint8_t save) {
    if (!save) return pay(s, cost, steel, titanium);
    Side usual = s;
    if (!pay(usual, cost, steel, titanium)) return false;
    const auto most = [](int used, int less) { return less == kAllMetal ? 0 : std::max(0, used - less); };
    const int st = s.stock[ST], ti = s.stock[TI], a = most(st - usual.stock[ST], save & 15), b = most(ti - usual.stock[TI], save >> 4);
    s.stock[ST] = static_cast<int16_t>(a), s.stock[TI] = static_cast<int16_t>(b);
    const bool enough = pay(s, cost, steel, titanium);
    s.stock[ST] = static_cast<int16_t>(s.stock[ST] + st - a), s.stock[TI] = static_cast<int16_t>(s.stock[TI] + ti - b);
    return enough;
}

Mask taken(const Duel& d) {
    Mask m = d.ocean;
    for (const Side& s : d.sides()) m |= s.green | s.city | s.special;
    return m;
}
Mask all_green(const Duel& d) { Mask m = 0; for (const Side& s : d.sides()) m |= s.green; return m; }
Mask all_cities(const Duel& d) { Mask m = 0; for (const Side& s : d.sides()) m |= s.city; return m; }
// Whom a move hits: with two players always the other one.
int struck(const Duel& d, int me, const Move& m) { return m.target == kNoCard ? d.after(me) : m.target; }
Mask beside(Mask tiles) {
    Mask m = 0;
    for (; tiles; tiles &= tiles - 1) m |= board()[std::countr_zero(tiles)].neighbours;
    return m;
}

void queue(Duel& d, Spot spot) {
    for (uint8_t& at : d.spots)
        if (!at) {
            at = static_cast<uint8_t>(spot);
            return;
        }
    std::abort();
}
void gain_tr(Side& s, int n) { s.tr = static_cast<int16_t>(s.tr + n), s.tr_raised = 1; }
void warm(Duel& d, Side& s) {
    if (d.temp >= kTempSteps) return;
    ++d.temp;
    gain_tr(s, 1);
    if (d.temp == 3 || d.temp == 5) ++s.prod[HE];  // -24 and -20 C
    if (d.temp == 15) queue(d, Spot::Ocean);       // 0 C
}
void breathe(Duel& d, Side& s) {
    if (d.oxygen >= kMaxOxygen) return;
    ++d.oxygen;
    gain_tr(s, 1);
    if (d.oxygen == 8) warm(d, s);
}

void city_effects(Duel& d, int owner, bool on_mars) {
    const Tables& t = tab();
    for (int q = 0; q < d.n(); ++q) {
        Side& s = d.p[q];
        if (is(s, Corp::TharsisRepublic)) s.prod[MC] += on_mars, s.stock[MC] += q == owner ? 3 : 0;
        if (has(s, t.rover)) s.stock[MC] += 2;
        if (has(s, t.immigrant)) ++s.prod[MC];
        if (has(s, t.pets)) add_counter(s, t.pets, 1);
    }
}

void place(Duel& d, int player, Spot spot, int at, int target) {
    const Tables& t = tab();
    Side& s = d.p[player];
    const Space& space = board()[at];
    s.stock[PL] += static_cast<int16_t>(space.plants), s.stock[ST] += static_cast<int16_t>(space.steel);
    s.stock[TI] += static_cast<int16_t>(space.titanium), d.draw = static_cast<uint8_t>(d.draw + space.cards);
    s.stock[MC] += static_cast<int16_t>(2 * std::popcount(space.neighbours & d.ocean));
    if (is(s, Corp::MiningGuild) && (space.steel || space.titanium)) ++s.prod[ST];
    for (Side& q : d.sides()) q.claim &= ~bit(at);
    switch (spot) {
        case Spot::Ocean: case Spot::LandOcean: case Spot::FloodOcean:
            d.ocean |= bit(at), ++d.oceans;
            gain_tr(s, 1);
            for (Side& q : d.sides()) if (has(q, t.algae)) q.stock[PL] += 2;
            if (spot == Spot::FloodOcean) {
                Side& o = d.p[target];
                if (space.neighbours & (o.green | o.city | o.special)) o.stock[MC] = static_cast<int16_t>(std::max(0, o.stock[MC] - 4));
            }
            break;
        case Spot::Greenery: case Spot::SeaGreenery:
            s.green |= bit(at);
            if (has(s, t.herbivores)) add_counter(s, t.herbivores, 1);
            breathe(d, s);
            break;
        case Spot::City: case Spot::IsolatedCity: case Spot::Urbanized: case Spot::Capital:
            s.city |= bit(at);
            if (spot == Spot::Capital) s.capital = static_cast<int8_t>(at);
            city_effects(d, player, true);
            break;
        case Spot::MiningRights: case Spot::MiningArea: {
            const int r = t.titanium & bit(at) ? TI : ST;
            s.special |= bit(at);
            ++s.prod[r];
            s.mined[spot == Spot::MiningArea] = static_cast<uint8_t>(r + 1);
            break;
        }
        default:
            s.special |= bit(at);
            if (spot == Spot::Commercial) s.commercial = static_cast<int8_t>(at);
    }
}

void produce(Duel& d) {
    for (Side& s : d.sides()) {
        s.stock[HE] = static_cast<int16_t>(s.stock[HE] + s.stock[EN]), s.stock[EN] = 0;
        s.stock[MC] = static_cast<int16_t>(s.stock[MC] + s.tr);
        for (int r = 0; r < kResources; ++r) s.stock[r] = static_cast<int16_t>(std::clamp(s.stock[r] + s.prod[r], 0, 9999));
        s.acted = 0;
        s.tr_raised = s.corp_used = s.indentured = s.special_design = s.passed = 0;
    }
    ++d.generation;
}

// After the last production: plants become greeneries, first player first, where they score most.
void last_greeneries(Duel& d) {
    for (int k = 0, player = d.starter; k < d.n(); ++k, player = d.after(player)) {
        Side& s = d.p[player];
        while (s.stock[PL] >= plants_needed(s)) {
            int best = -1, top = -1000;
            for (Mask m = spaces(d, player, Spot::Greenery); m; m &= m - 1) {
                const int i = std::countr_zero(m);
                const Space& a = board()[i];
                const int net = 1 + std::popcount(a.neighbours & s.city) - std::popcount(a.neighbours & d.p[rival(d, player)].city);
                const int value = 16 * net + 3 * a.plants + a.steel + a.titanium + std::popcount(a.neighbours & d.ocean);
                if (net >= 0 && value > top) top = value, best = i;
            }
            if (best < 0) break;
            s.stock[PL] = static_cast<int16_t>(s.stock[PL] - plants_needed(s));
            const uint8_t oxygen = d.oxygen;
            place(d, player, Spot::Greenery, best, player);  // oxygen counts no more, but it is at its maximum unless the safety limit ended the game
            if (d.oxygen != oxygen) d.oxygen = oxygen, --s.tr;
            d.draw = 0, d.spots.fill(0);
        }
    }
}

void end_turn(Duel& d) {
    // The next one who has not passed; the same player again if all others have.
    int next = d.after(d.turn);
    while (next != d.turn && d.p[next].passed) next = d.after(next);
    d.turn = static_cast<uint8_t>(next), d.left = 2;
}

void end_generation(Duel& d) {
    const bool finished = d.terraformed();
    produce(d);
    if (finished || d.generation > kLastGeneration) {
        last_greeneries(d);
        d.over = 1;
        return;
    }
    d.starter = static_cast<uint8_t>(d.after(d.starter)), d.turn = d.starter, d.left = 2, d.to_buy = static_cast<uint8_t>((1 << d.n()) - 1);
}

void settle(Duel& d) {
    while (d.spots[0] && !spaces(d, d.turn, static_cast<Spot>(d.spots[0]))) {
        std::copy(d.spots.begin() + 1, d.spots.end(), d.spots.begin());
        d.spots.back() = 0;
    }
    if (d.spots[0]) return;
    if (d.university && !d.p[d.turn].hand.any()) d.university = 0;
    if (d.university || d.draw || d.look || d.search || d.offer.any() || d.left) return;
    end_turn(d);
}

std::array<int, kResources> production_box(const Duel& d, int player, int id, int option, bool copying) {
    const Side& s = d.p[player];
    const Card& c = tab().card[id];
    std::array<int, kResources> prod = c.prod;
    if (!c.alternatives.empty()) for (int r = 0; r < kResources; ++r) prod[r] += c.alternatives[option][r];
    if (c.tag_prod.per) {  // a card's own tags count, also before it is played
        const int own = copying || c.type == Type::Event ? 0 : c.tags[c.tag_prod.tag];
        prod[c.tag_prod.resource] += (s.tags[c.tag_prod.tag] + own) / c.tag_prod.per;
    }
    if (c.city_prod != std::array<int, kResources>{}) {
        const int n = cities_in_play(d, c.cities_on_mars);
        for (int r = 0; r < kResources; ++r) prod[r] += c.city_prod[r] * n;
    }
    if (id == tab().toll) for (int q = 0; q < d.n(); ++q) prod[MC] += q != player ? d.p[q].tags[Space_] : 0;
    if (id == tab().insulation) prod[HE] -= option, prod[MC] += option;
    if (c.special == Special::NitrogenRich) prod[PL] += s.tags[Plant] >= 3 ? 4 : 1;
    if (copying && c.special == Special::MiningRights && s.mined[0]) ++prod[s.mined[0] - 1];
    if (copying && c.special == Special::MiningArea && s.mined[1]) ++prod[s.mined[1] - 1];
    return prod;
}

bool can_lower(const Side& s, Attack a) { return s.prod[a.resource] - a.steps >= (a.resource == MC ? -5 : 0); }
// Whose production an attack lowers: the one aimed at, else another player's if possible, else our own; -1: nobody can.
int victim(const Duel& d, int player, Attack a, const std::array<int, kResources>& own, int target = kNoCard) {
    if (a.resource < 0) return player;
    if (target != kNoCard) return target;
    for (int q = d.after(player); q != player; q = d.after(q)) if (can_lower(d.p[q], a)) return q;
    const int least = a.resource == MC ? -5 : 0;
    const int have = d.p[player].prod[a.resource];
    return have - a.steps >= least && have - a.steps + own[a.resource] >= least ? player : -1;
}
bool productions_allow(const Duel& d, int player, int id, const std::array<int, kResources>& prod) {
    const Side& s = d.p[player];
    for (int r = 0; r < kResources; ++r) if (s.prod[r] + prod[r] < (r == MC ? -5 : 0)) return false;
    return victim(d, player, tab().attack[id], prod) >= 0;
}

bool pay_card(Side& s, int id, uint8_t save = 0) {
    const Card& c = tab().card[id];
    return pay(s, price(s, id), c.tags[Building] ? steel_value(s) : 0, c.tags[Space_] ? titanium_value(s) : 0, save);
}

// The tile a card must place, None if it has none or need not: oceans may be used up, and Noctis City has its own space.
Spot must_place(const Duel& d, int id) {
    const Tables& t = tab();
    const Card& c = t.card[id];
    if (c.greenery) return c.greenery_on == Where::OceanArea ? Spot::SeaGreenery : Spot::Greenery;
    if (c.city) return c.city_on == Where::Isolated ? Spot::IsolatedCity : Spot::City;
    switch (c.tile) {
        case TileOn::Land: return id == t.commercial ? Spot::Commercial : c.city_on == Where::Isolated ? Spot::Isolated : Spot::Land;
        case TileOn::Volcanic: return Spot::Volcano;
        case TileOn::Ocean: return Spot::Sea;
        case TileOn::City: return Spot::Capital;
        case TileOn::None: break;
    }
    switch (c.special) {
        case Special::ArtificialLake: return d.oceans < kMaxOceans ? Spot::LandOcean : Spot::None;
        case Special::MiningRights: return Spot::MiningRights;
        case Special::MiningArea: return Spot::MiningArea;
        case Special::UrbanizedArea: return Spot::Urbanized;
        case Special::EcologicalZone: return Spot::EcoZone;
        case Special::IndustrialCenter: return Spot::Industrial;
        default: return Spot::None;
    }
}

bool can_play(const Duel& d, int id, int option) {
    const Side& s = d.p[d.turn];
    const Card& c = tab().card[id];
    if (!requirements(d, d.turn, id, slack(s)) || !productions_allow(d, d.turn, id, production_box(d, d.turn, id, option, false))) return false;
    Side copy = s;
    if (!pay_card(copy, id)) return false;
    for (int r = 0; r < kResources; ++r) if (copy.stock[r] + c.stock[r] < 0) return false;
    const Spot spot = must_place(d, id);  // the phone app does not let a card be played whose tile fits nowhere
    return spot == Spot::None || spaces(d, d.turn, spot);
}

Bits holding(const Side& s, const Bits& kind) {
    Bits out;
    (s.played & kind).each([&](int i) { if (count(s, i)) out.set(i); });
    return out;
}

void add_gifts(const Side& s, const Move& m, const Gift& g, std::vector<Move>& out) {
    const Tables& t = tab();
    std::array<uint8_t, kHolders + 1> on, rest;
    int n = 0, k = 0;
    auto fill = [&](std::array<uint8_t, kHolders + 1>& to, int& at, const Bits& from) { from.each([&](int i) { if (i != m.id) to[at++] = static_cast<uint8_t>(i); }); };
    if (g.microbes) fill(on, n, s.played & t.microbes);
    if (g.animals) fill(rest, k, s.played & t.animals);
    if (g.any)
        for (int h = 0; h < kHolders; ++h) if (t.holder_at[h] >= 0 && s.counter[h] && s.played[t.holder_at[h]]) rest[k++] = static_cast<uint8_t>(t.holder_at[h]);
    if (g.plants) {  // one or the other
        out.push_back(m);
        for (int i = 0; i < n; ++i) out.push_back({m.kind, m.id, 1, on[i], kNoCard});
        for (int i = 0; i < k; ++i) out.push_back({m.kind, m.id, 1, kNoCard, rest[i]});
        return;
    }
    if (!n) on[n++] = kNoCard;
    if (!k) rest[k++] = kNoCard;
    for (int i = 0; i < n; ++i) for (int j = 0; j < k; ++j) out.push_back({m.kind, m.id, m.option, on[i], rest[j]});
}

// The number a move carries for the player it hits: none is needed with two players.
uint8_t aim_at(const Duel& d, int q) { return d.n() == 2 ? kNoCard : static_cast<uint8_t>(q); }

void untargeted_moves(const Duel& d, int id, std::vector<Move>& out) {
    const Tables& t = tab();
    const Side& s = d.p[d.turn];
    const Card& c = t.card[id];
    const Move m{Kind::Play, static_cast<uint8_t>(id)};
    if (id == t.robotic) {
        if (!can_play(d, id, 0)) return;
        s.played.each([&](int from) {
            const Card& b = t.card[from];
            if (!b.tags[Building]) return;
            for (int option = 0; option < std::max<int>(1, static_cast<int>(b.alternatives.size())); ++option) {
                const auto prod = production_box(d, d.turn, from, option, true);
                if (std::all_of(prod.begin(), prod.end(), [](int x) { return x <= 0; }) || !productions_allow(d, d.turn, from, prod)) continue;
                out.push_back({Kind::Play, m.id, static_cast<uint8_t>(option), static_cast<uint8_t>(from), kNoCard});
            }
        });
        return;
    }
    if (id == t.insulation) {
        for (int n = 1; n <= s.prod[HE]; ++n) if (can_play(d, id, n)) out.push_back({Kind::Play, m.id, static_cast<uint8_t>(n)});
        return;
    }
    if (!can_play(d, id, 0) && c.alternatives.empty()) return;
    if (!c.alternatives.empty()) {
        for (size_t k = 0; k < c.alternatives.size(); ++k) if (can_play(d, id, static_cast<int>(k))) out.push_back({Kind::Play, m.id, static_cast<uint8_t>(k)});
        return;
    }
    if (id == t.virus) {
        const size_t before = out.size();
        for (int q = d.after(d.turn); q != d.turn; q = d.after(q))
            if (!has(d.p[q], t.habitats)) holding(d.p[q], t.animals).each([&](int a) { if (a != t.pets) out.push_back({Kind::Play, m.id, 1, static_cast<uint8_t>(a), kNoCard, aim_at(d, q)}); });
        for (int q = d.after(d.turn); q != d.turn; q = d.after(q))
            if (!has(d.p[q], t.habitats) && d.p[q].stock[PL]) out.push_back({Kind::Play, m.id, 0, kNoCard, kNoCard, aim_at(d, q)});
        if (out.size() == before) out.push_back(m);
        return;
    }
    if (id == t.sabotage || id == t.raiders) {
        const std::array<int, 3> kinds = id == t.sabotage ? std::array{+TI, +ST, +MC} : std::array{+ST, +MC, -1};
        const size_t before = out.size();
        for (int q = d.after(d.turn); q != d.turn; q = d.after(q))
            for (int k = 0; k < 3; ++k) if (kinds[k] >= 0 && d.p[q].stock[kinds[k]]) out.push_back({Kind::Play, m.id, static_cast<uint8_t>(k), kNoCard, kNoCard, aim_at(d, q)});
        if (out.size() == before) out.push_back(m);
        return;
    }
    const Gift& g = t.gift[id];
    if (g.microbes || g.animals || g.any) return add_gifts(s, m, g, out);
    out.push_back(m);
}

// With three or more players a card that lowers production or removes plants has a move for each player it can hit.
void card_moves(const Duel& d, int id, std::vector<Move>& out) {
    const Tables& t = tab();
    const size_t from = out.size();
    untargeted_moves(d, id, out);
    if (d.n() == 2) return;
    for (size_t i = from, end = out.size(); i < end; ++i) {
        const Move m = out[i];
        const Attack a = t.attack[id == t.robotic ? m.a : id];
        bool first = true;
        for (int q = d.after(d.turn); q != d.turn; q = d.after(q)) {
            if (a.resource >= 0 ? !can_lower(d.p[q], a) : !t.takes_plants[id] || !d.p[q].stock[PL] || has(d.p[q], t.habitats)) continue;
            Move aimed = m;
            aimed.target = static_cast<uint8_t>(q);
            if (first) out[i] = aimed;
            else out.push_back(aimed);
            first = false;
        }
    }
}

// Metal may be worth more than what it pays here (Space Elevator, Miner): for each move that uses some, also the ones
// that use one or two less, or none. Between those little can differ, and every amount would be far more turns.
void add_savings(const Duel& d, size_t from, std::vector<Move>& out) {
    const Side& s = d.p[d.turn];
    if (!s.stock[ST] && !s.stock[TI]) return;
    for (size_t i = from, end = out.size(); i < end; ++i) {
        const Payment usual = payment(d, out[i]);
        if (!usual.steel && !usual.titanium) continue;
        const Card& c = tab().card[out[i].id];
        const auto less = [&](int used, int unit) {
            for (const int n : {1, 2, +kAllMetal}) {
                if (n != kAllMetal && n >= used) continue;
                Move m = out[i];
                m.save = static_cast<uint8_t>(n * unit);
                Side after = s;
                const bool play = m.kind == Kind::Play;
                const CardAction* a = play ? nullptr : &c.actions[m.option];
                if (!(play ? pay_card(after, m.id, m.save) : pay(after, a->spend[MC], a->steel_ok ? steel_value(s) : 0, a->titanium_ok ? titanium_value(s) : 0, m.save))) break;
                if (play && after.stock[MC] + c.stock[MC] < 0) break;
                out.push_back(m);
            }
        };
        if (usual.steel) less(usual.steel, 1);
        if (usual.titanium) less(usual.titanium, 16);
    }
}

bool can_use(const Duel& d, const Card& c, int id, const CardAction& a) {
    const Side& s = d.p[d.turn];
    if (a.need_counter && count(s, id) < a.need_counter) return false;
    for (int r = 0; r < kResources; ++r) if (s.prod[r] + a.prod[r] < (r == MC ? -5 : 0)) return false;
    // Raising a full parameter does nothing; a card that also gives metal is still worth it.
    if (a.temperature && d.temp >= kTempSteps) return false;
    if (a.oxygen && d.oxygen >= kMaxOxygen && !a.stock[ST] && !a.stock[TI]) return false;
    if (a.ocean && d.oceans >= kMaxOceans) return false;
    (void)c;
    Side copy = s;
    if (!pay(copy, a.spend[MC], a.steel_ok ? steel_value(s) : 0, a.titanium_ok ? titanium_value(s) : 0)) return false;
    for (int r = ST; r < kResources; ++r) if (copy.stock[r] < a.spend[r]) return false;
    return true;
}

void action_moves(const Duel& d, int id, std::vector<Move>& out) {
    const Tables& t = tab();
    const Side& s = d.p[d.turn];
    const Card& c = t.card[id];
    const Move m{Kind::Use, static_cast<uint8_t>(id)};
    if (id == t.rails || id == t.infrastructure) {
        if (s.stock[EN]) out.push_back(m);
    } else if (id == t.search) {
        if (money(s) >= 1 && !count(s, id)) out.push_back(m);  // one find is enough
    } else if (id == t.guild || id == t.network) {
        out.push_back(m);
    } else if (id == t.fungus) {
        add_gifts(s, m, {1, 0, 0, 0}, out);
        if (out.back() == m) out.pop_back();  // nowhere to put it
    } else if (id == t.extreme) {
        out.push_back(m);
        const size_t before = out.size();
        add_gifts(s, {Kind::Use, m.id, 1}, {2, 0, 0, 0}, out);
        if (out.size() == before + 1 && out.back().a == kNoCard) out.pop_back();
    } else if (id == t.predators || id == t.ants) {
        const Bits& kind = id == t.ants ? t.microbes : t.animals;
        for (int k = 0, q = d.after(d.turn); k < d.n(); ++k, q = d.after(q)) {  // our own cards last
            const bool own = q == d.turn;
            if (!own && has(d.p[q], t.habitats)) continue;
            holding(d.p[q], kind).each([&](int from) {
                if (from != t.pets && !(own && from == id)) out.push_back({Kind::Use, m.id, static_cast<uint8_t>(own), static_cast<uint8_t>(from), kNoCard, own ? kNoCard : aim_at(d, q)});
            });
        }
    } else {
        for (size_t k = 0; k < c.actions.size(); ++k)
            if (can_use(d, c, id, c.actions[k])) out.push_back({Kind::Use, m.id, static_cast<uint8_t>(k)});
    }
}

void play_card(Duel& d, const Move& m) {
    const Tables& t = tab();
    const int me = d.turn, id = m.id;
    Side &s = d.p[me], &o = d.p[struck(d, me, m)];
    const Card& c = t.card[id];
    const bool event = c.type == Type::Event;
    pay_card(s, id, m.save);
    if (is(s, Corp::CrediCor) && c.cost >= 20) s.stock[MC] += 4;
    s.indentured = s.special_design = 0;
    // Before the card's own tags count.
    const bool robotic = id == t.robotic;
    const int box = robotic ? m.a : id;
    const auto prod = production_box(d, me, box, robotic ? m.option : id == t.virus || id == t.sabotage || id == t.raiders || t.gift[id].plants ? 0 : m.option, robotic);
    const int hit = victim(d, me, t.attack[box], prod, m.target);
    const int cities = cities_in_play(d, c.cities_on_mars);
    s.hand.reset(id);
    if (event) {
        s.events.set(id);
    } else {
        s.played.set(id);
        for (int k = 0; k < kTags; ++k) s.tags[k] = static_cast<uint8_t>(s.tags[k] + c.tags[k]);
    }
    s.card_vp = static_cast<int16_t>(s.card_vp + c.vp);
    if (t.holder[id] >= 0) counter(s, id) = static_cast<uint8_t>(c.counter);

    if (t.attack[box].resource >= 0) d.p[hit].prod[t.attack[box].resource] = static_cast<int16_t>(d.p[hit].prod[t.attack[box].resource] - t.attack[box].steps);
    for (int r = 0; r < kResources; ++r) {
        s.prod[r] = static_cast<int16_t>(s.prod[r] + prod[r]);
        if (id != t.raiders) s.stock[r] = static_cast<int16_t>(s.stock[r] + c.stock[r] + c.city_stock[r] * cities);
    }

    // What it takes from another player.
    const bool safe = has(o, t.habitats);
    auto take = [&](int r, int n) {
        const int got = std::min<int>(n, o.stock[r]);
        o.stock[r] = static_cast<int16_t>(o.stock[r] - got);
        return got;
    };
    if (t.takes_plants[id] && !safe) take(PL, t.takes_plants[id]);
    if (id == t.virus && !safe) {
        if (m.option) add_counter(o, m.a, -std::min(2, count(o, m.a)));
        else take(PL, 5);
    }
    if (id == t.sabotage) m.option == 0 ? take(TI, 3) : m.option == 1 ? take(ST, 4) : take(MC, 7);
    if (id == t.raiders) {
        const int r = m.option ? MC : ST, got = take(r, m.option ? 3 : 2);
        s.stock[r] = static_cast<int16_t>(s.stock[r] + got);
    }
    // Microbes and animals for other cards.
    if (const Gift& g = t.gift[id]; g.microbes || g.animals || g.any) {
        if (g.plants && m.option) s.stock[PL] = static_cast<int16_t>(s.stock[PL] - g.plants);
        if (m.a != kNoCard) add_counter(s, m.a, g.microbes);
        if (m.b != kNoCard) add_counter(s, m.b, g.animals + g.any);
    }

    for (int k = 0; k < c.temperature; ++k) warm(d, s);
    for (int k = 0; k < c.oxygen; ++k) breathe(d, s);
    if (c.tr) gain_tr(s, c.tr);
    for (int k = 0; k < c.oceans; ++k) queue(d, id == t.flooding ? Spot::FloodOcean : Spot::Ocean);
    if (c.greenery) queue(d, c.greenery_on == Where::OceanArea ? Spot::SeaGreenery : Spot::Greenery);
    if (c.city) queue(d, c.city_on == Where::Isolated ? Spot::IsolatedCity : Spot::City);
    else if (c.is_city) ++s.off_cities, city_effects(d, me, false);
    switch (c.tile) {
        case TileOn::Land: queue(d, id == t.commercial ? Spot::Commercial : c.city_on == Where::Isolated ? Spot::Isolated : Spot::Land); break;
        case TileOn::Volcanic: queue(d, Spot::Volcano); break;
        case TileOn::Ocean: queue(d, Spot::Sea); break;
        case TileOn::City: queue(d, Spot::Capital); break;
        case TileOn::None: break;
    }
    switch (c.special) {
        case Special::ArtificialLake: queue(d, Spot::LandOcean); break;
        case Special::IndenturedWorkers: s.indentured = 1; break;
        case Special::SpecialDesign: s.special_design = 1; break;
        case Special::MiningRights: queue(d, Spot::MiningRights); break;
        case Special::MiningArea: queue(d, Spot::MiningArea); break;
        case Special::NoctisCity: if (!(taken(d) & bit(t.noctis))) place(d, me, Spot::City, t.noctis, me); break;
        case Special::TerraformingGanymede: gain_tr(s, s.tags[Jovian]); break;
        case Special::UrbanizedArea: queue(d, Spot::Urbanized); break;
        case Special::EcologicalZone: queue(d, Spot::EcoZone); break;
        case Special::IndustrialCenter: queue(d, Spot::Industrial); break;
        case Special::MediaArchives: s.stock[MC] = static_cast<int16_t>(s.stock[MC] + std::accumulate(d.sides().begin(), d.sides().end(), 0, [](int n, const Side& q) { return n + q.n_events(); })); break;
        default: break;
    }
    if (id == t.claim) queue(d, Spot::Claim);
    if (id == t.contacts) d.look = 4, d.keep = 2, d.price = 0;
    else if (id == t.contest) d.look = 3, d.keep = 1, d.price = 0;
    else d.draw = static_cast<uint8_t>(d.draw + c.draw);

    // Effects on tags, which count the card's own.
    const int life = c.tags[Plant] + c.tags[Microbe] + c.tags[Animal];
    if (has(s, t.decomposers)) add_counter(s, t.decomposers, life);
    if (has(s, t.zone)) add_counter(s, t.zone, c.tags[Plant] + c.tags[Animal]);
    if (life && has(s, t.viral)) {  // a resource where it counts for most, else plants
        bool feeds = !event && t.holder[id] >= 0 && c.counters_per_vp == 1;
        if (!event) for (const CardAction& a : c.actions) feeds |= a.need_counter > 0;
        if (feeds) add_counter(s, id, life);
        else s.stock[PL] = static_cast<int16_t>(s.stock[PL] + life);
    }
    if (has(s, t.olympus))
        for (int k = 0; k < c.tags[Science]; ++k) {
            uint8_t& n = counter(s, t.olympus);
            if (n) --n, ++d.draw;
            else ++n;
        }
    if (has(s, t.university)) d.university = static_cast<uint8_t>(d.university + c.tags[Science]);
    for (Side& q : d.sides()) if (is(q, Corp::SaturnSystems)) q.prod[MC] = static_cast<int16_t>(q.prod[MC] + (event ? 0 : c.tags[Jovian]));  // "any Jovian tag"
    if (event) {
        if (is(s, Corp::InterplanetaryCinematics)) s.stock[MC] += 2;
        if (has(s, t.media)) s.stock[MC] += 3;
        if (c.tags[Space_] && has(s, t.aerobraking)) s.stock[MC] += 3, s.stock[HE] += 3;
    }
}

void use_card(Duel& d, const Move& m) {
    const Tables& t = tab();
    Side &s = d.p[d.turn], &o = d.p[struck(d, d.turn, m)];
    const int id = m.id;
    const Card& c = t.card[id];
    s.acted |= uint64_t{1} << t.action[id];
    if (id == t.rails) {
        --s.stock[EN], s.stock[MC] = static_cast<int16_t>(s.stock[MC] + cities_in_play(d, true));
    } else if (id == t.infrastructure) {
        // option: energy kept, which moves() never lists
        s.stock[MC] = static_cast<int16_t>(s.stock[MC] + s.stock[EN] - m.option), s.stock[EN] = m.option;
    } else if (id == t.search) {
        pay(s, 1), d.search = 1;
    } else if (id == t.guild || id == t.network) {
        d.look = 1, d.keep = 1, d.price = 3;
    } else if (id == t.fungus) {
        add_counter(s, m.a, 1);
    } else if (id == t.extreme) {
        if (m.option) add_counter(s, m.a, 2);
        else ++s.stock[PL];
    } else if (id == t.predators || id == t.ants) {
        add_counter(m.option ? s : o, m.a, -1), add_counter(s, id, 1);
    } else {
        const CardAction& a = c.actions[m.option];
        pay(s, a.spend[MC], a.steel_ok ? steel_value(s) : 0, a.titanium_ok ? titanium_value(s) : 0, m.save);
        for (int r = 0; r < kResources; ++r) {
            s.stock[r] = static_cast<int16_t>(s.stock[r] - (r == MC ? 0 : a.spend[r]) + a.stock[r]);
            s.prod[r] = static_cast<int16_t>(s.prod[r] + a.prod[r]);
        }
        if (a.add_counter || a.need_counter) add_counter(s, id, a.add_counter - a.need_counter);
        if (a.temperature) warm(d, s);
        if (a.oxygen) breathe(d, s);
        if (a.ocean) queue(d, Spot::Ocean);
        if (a.tr) gain_tr(s, a.tr);
        d.draw = static_cast<uint8_t>(d.draw + a.draw);
    }
}

constexpr int kProjectCost[] = {11, 14, 18, 23, 25};
int project_cost(const Side& s, int which) { return kProjectCost[which] - (which == PowerPlantProject && is(s, Corp::ThorGate) ? 3 : 0); }
constexpr int kAwardCost[] = {8, 14, 20};

}  // namespace

int holder_slot(int card) { return tab().holder[card]; }
int holder_card(int slot) { return tab().holder_at[slot]; }
int action_slot(int card) { return tab().action[card]; }
int action_card(int slot) { return tab().action_at[slot]; }
const Bits& base_cards() { return tab().base; }
const Bits& all_cards() { return tab().all; }
int plants_removed(int card) { return card == tab().virus ? 5 : tab().takes_plants[card]; }

uint64_t hash_of(const Duel& d) {
    static_assert(sizeof(Duel) % 8 == 0);
    std::array<uint64_t, sizeof(Duel) / 8> w;
    std::memcpy(w.data(), &d, sizeof d);
    // Both halves of a 128-bit product: with the low half alone, differences in high bits stay in
    // high bits, and positions that differed in two such places got the same hash.
    auto mix = [](uint64_t a, uint64_t b) {
        const unsigned __int128 m = static_cast<unsigned __int128>(a) * b;
        return static_cast<uint64_t>(m) ^ static_cast<uint64_t>(m >> 64);
    };
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (size_t k = 0; k + 1 < w.size(); k += 2) h = mix(w[k] ^ 0xA0761D6478BD642Full ^ h, w[k + 1] ^ 0xE7037ED1A0B428DBull ^ std::rotl(h, 32));
    if (w.size() % 2) h = mix(w.back() ^ 0xA0761D6478BD642Full, h ^ 0x8EBC6AF09C88C6E3ull);
    return mix(h, 0x589965CC75374CC3ull);
}

int steel_value(const Side& s) {
    int v = 2;
    (s.played & tab().metal).each([&](int i) { v += tab().card[i].steel_value; });
    return v;
}
int titanium_value(const Side& s) {
    int v = 3 + is(s, Corp::PhoboLog);
    (s.played & tab().metal).each([&](int i) { v += tab().card[i].titanium_value; });
    return v;
}
int slack(const Side& s) {
    int v = 2 * is(s, Corp::Inventrix) + 2 * s.special_design;
    (s.played & tab().slack).each([&](int i) { v += tab().card[i].requirement_slack; });
    return v;
}
int price(const Side& s, int id) {
    const Card& c = tab().card[id];
    int cost = c.cost - (s.indentured ? 8 : 0);
    (s.played & tab().discount).each([&](int i) {
        const Card& e = tab().card[i];
        if (e.discount_tag < 0 || c.tags[e.discount_tag]) cost -= e.discount;
    });
    if (is(s, Corp::ThorGate) && c.tags[Power]) cost -= 3;
    if (is(s, Corp::Teractor) && c.tags[Earth]) cost -= 3;
    return std::max(cost, 0);
}

bool requirements(const Duel& d, int player, int id, int slack) {
    const Side& s = d.p[player];
    const Card& c = tab().card[id];
    if (d.temp < c.min_temp - slack || d.temp > c.max_temp + slack || d.oxygen < c.min_oxygen - slack || d.oxygen > c.max_oxygen + slack ||
        d.oceans < c.min_oceans - slack || d.oceans > c.max_oceans + slack)
        return false;
    for (int t = 0; t < kTags; ++t) if (s.tags[t] < c.req_tags[t]) return false;
    return std::popcount(s.green) >= c.req_greeneries && (!c.req_cities || cities_in_play(d, false) >= c.req_cities) &&
           (!c.req_steel_prod || s.prod[ST] > 0) && (!c.req_titanium_prod || s.prod[TI] > 0);
}

int cities_in_play(const Duel& d, bool on_mars) {
    int n = std::popcount(all_cities(d));
    if (!on_mars) for (const Side& s : d.sides()) n += s.off_cities;
    return n;
}

Mask spaces(const Duel& d, int player, Spot spot) {
    const Tables& t = tab();
    const Side& s = d.p[player];
    Mask claims = 0;
    for (int q = 0; q < d.n(); ++q) if (q != player) claims |= d.p[q].claim;
    const Mask tiles = taken(d), free = ~(tiles | claims), land = t.land & free, cities = all_cities(d), own = s.green | s.city | s.special;
    auto two = [&] {
        Mask m = 0;
        for (Mask l = land; l; l &= l - 1) if (std::popcount(board()[std::countr_zero(l)].neighbours & cities) >= 2) m |= l & -l;
        return m;
    };
    switch (spot) {
        case Spot::None: return 0;
        case Spot::Ocean: case Spot::FloodOcean: return d.oceans < kMaxOceans ? t.sea & free : 0;
        case Spot::LandOcean: return d.oceans < kMaxOceans ? land : 0;
        case Spot::Greenery: { const Mask by = land & beside(own); return by ? by : land; }
        case Spot::City: case Spot::Capital: return land & ~beside(cities);
        case Spot::SeaGreenery: case Spot::Sea: return t.sea & free;
        case Spot::IsolatedCity: case Spot::Isolated: return land & ~beside(tiles);
        case Spot::Urbanized: return two();
        case Spot::Land: case Spot::Commercial: return land;
        case Spot::Volcano: return t.volcano & free;
        case Spot::EcoZone: return land & beside(all_green(d));
        case Spot::Industrial: return land & beside(cities);
        case Spot::MiningRights: return t.mines & free;
        case Spot::MiningArea: return t.mines & free & beside(own);
        case Spot::Claim: return land & ~s.claim;
    }
    return 0;
}

int milestone_goal(int which) { return std::array{35, 3, 3, 8, 16}[which]; }
int milestone_progress(const Duel& d, int player, int which) {
    const Side& s = d.p[player];
    switch (which) {
        case Terraformer: return s.tr;
        case Mayor: return s.n_cities();
        case Gardener: return std::popcount(s.green);
        case Builder: return s.tags[Building];
        default: return s.hand.count();
    }
}
int award_standing(const Duel& d, int player, int which) {
    const Side& s = d.p[player];
    switch (which) {
        case Landlord: return std::popcount(s.green | s.city | s.special) + s.off_cities;
        case Banker: return s.prod[MC];
        case Scientist: return s.tags[Science];
        case Thermalist: return s.stock[HE];
        default: return s.stock[ST] + s.stock[TI];
    }
}
int award_points(const Duel& d, int player, int which) {
    const int mine = award_standing(d, player, which);
    int ahead = 0;
    for (int q = 0; q < d.n(); ++q) ahead += award_standing(d, q, which) > mine;
    return !ahead ? 5 : ahead == 1 && d.n() > 2 ? 2 : 0;  // one ahead: the only first, so there is a second place
}
int claimed(const Duel& d) { return static_cast<int>(std::count_if(d.milestone.begin(), d.milestone.end(), [](int x) { return x > 0; })); }
int funded(const Duel& d) { return static_cast<int>(std::count_if(d.award.begin(), d.award.end(), [](int x) { return x > 0; })); }

int points(const Duel& d, int player) {
    const Tables& t = tab();
    const Side& s = d.p[player];
    const Mask green = all_green(d);
    int vp = s.tr + s.card_vp + std::popcount(s.green);
    for (Mask m = s.city; m; m &= m - 1) vp += std::popcount(board()[std::countr_zero(m)].neighbours & green);
    for (int h = 0; h < kHolders; ++h) {
        const int id = t.holder_at[h];
        if (id < 0 || !s.counter[h]) continue;
        const Card& c = t.card[id];
        if (c.counters_per_vp) vp += s.counter[h] / c.counters_per_vp;
        vp += c.counter_vp + (id == t.physics ? 2 * s.counter[h] : 0);
    }
    for (int id : t.jovian_vp) vp += has(s, id) ? s.tags[Jovian] : 0;
    if (has(s, t.shuttles)) vp += cities_in_play(d, false) / 3;
    if (s.capital >= 0) vp += std::popcount(board()[s.capital].neighbours & d.ocean);
    if (s.commercial >= 0) vp += std::popcount(board()[s.commercial].neighbours & all_cities(d));
    for (int k = 0; k < 5; ++k) {
        if (d.milestone[k] == player + 1) vp += 5;
        if (d.award[k]) vp += award_points(d, player, k);
    }
    return vp;
}
std::array<int, 6> point_parts(const Duel& d, int player) {
    const Side& s = d.p[player];
    const Mask green = all_green(d);
    std::array<int, 6> v{s.tr, std::popcount(s.green), 0, 0, 0, 0};
    for (Mask m = s.city; m; m &= m - 1) v[2] += std::popcount(board()[std::countr_zero(m)].neighbours & green);
    for (int k = 0; k < 5; ++k) {
        v[4] += 5 * (d.milestone[k] == player + 1);
        v[5] += d.award[k] ? award_points(d, player, k) : 0;
    }
    v[3] = points(d, player) - v[0] - v[1] - v[2] - v[4] - v[5];
    return v;
}
int rival(const Duel& d, int player) {
    if (d.n() == 2) return d.after(player);
    std::array<int, kSeats> scores;
    return rival(d, player, scores);
}
int rival(const Duel& d, int player, std::array<int, kSeats>& scores) {
    int best = d.after(player);
    auto standing = [&](int q) {
        scores[q] = points(d, q);
        return std::pair(scores[q], d.p[q].stock[MC]);
    };
    auto top = standing(best);
    for (int q = d.after(best); q != player; q = d.after(q)) if (const auto s = standing(q); s > top) top = s, best = q;
    return best;
}
int margin(const Duel& d, int player) { return points(d, player) - points(d, rival(d, player)); }
double result(const Duel& d, int player) {
    const std::pair mine{points(d, player), stock_of(d.p[player], MC)};
    int level = 0;
    for (int q = 0; q < d.n(); ++q) {
        const std::pair other{points(d, q), stock_of(d.p[q], MC)};
        if (other > mine) return 0;
        level += other == mine;
    }
    return 1. / level;
}

Phase phase(const Duel& d) {
    if (d.over) return Phase::Over;
    if (d.to_buy >> d.turn & 1) return Phase::Research;
    if (d.spots[0]) return Phase::Place;
    if (d.university) return Phase::Discard;
    if (d.draw || d.look || d.search) return Phase::Reveal;
    if (d.offer.any()) return Phase::Choose;
    return Phase::Act;
}

void moves(const Duel& d, std::vector<Move>& out) {
    out.clear();
    const Phase at = phase(d);
    const Side& s = d.p[d.turn];
    if (at == Phase::Place) {
        const bool flood = static_cast<Spot>(d.spots[0]) == Spot::FloodOcean && d.n() > 2;
        for (Mask m = spaces(d, d.turn, static_cast<Spot>(d.spots[0])); m; m &= m - 1) {
            const Move to{Kind::Place, static_cast<uint8_t>(std::countr_zero(m))};
            const size_t before = out.size();
            if (flood)  // whose 4 M€ it takes
                for (int q = d.after(d.turn); q != d.turn; q = d.after(q))
                    if (d.p[q].stock[MC] && board()[to.id].neighbours & (d.p[q].green | d.p[q].city | d.p[q].special)) out.push_back(to), out.back().target = static_cast<uint8_t>(q);
            if (out.size() == before) out.push_back(to);
        }
        return;
    }
    if (at == Phase::Discard) {
        out.push_back({Kind::Discard, kNoCard});
        s.hand.each([&](int i) { out.push_back({Kind::Discard, static_cast<uint8_t>(i)}); });
        return;
    }
    if (at != Phase::Act) return;
    if (s.first_action) {
        out.push_back({Kind::First});
        return;
    }
    out.push_back({d.left == 2 ? Kind::Pass : Kind::EndTurn});
    const int have = money(s);
    for (uint8_t k = 0; k < 5; ++k) {
        if (have < project_cost(s, k)) continue;
        if (k == AsteroidProject && d.temp >= kTempSteps) continue;
        const Spot spot = k == AquiferProject ? Spot::Ocean : k == GreeneryProject ? Spot::Greenery : k == CityProject ? Spot::City : Spot::None;
        if (spot == Spot::None || spaces(d, d.turn, spot)) out.push_back({Kind::Project, k});
    }
    if (s.stock[PL] >= plants_needed(s) && spaces(d, d.turn, Spot::Greenery)) out.push_back({Kind::Plants});
    if (s.stock[HE] >= 8 && d.temp < kTempSteps) out.push_back({Kind::Heat});
    if (is(s, Corp::Unmi) && s.tr_raised && !s.corp_used && have >= 3) out.push_back({Kind::Unmi});
    if (have >= 8 && claimed(d) < 3)
        for (uint8_t k = 0; k < 5; ++k) if (!d.milestone[k] && milestone_progress(d, d.turn, k) >= milestone_goal(k)) out.push_back({Kind::Claim, k});
    if (const int n = funded(d); n < 3 && have >= kAwardCost[n])
        for (uint8_t k = 0; k < 5; ++k) if (!d.award[k]) out.push_back({Kind::Fund, k});
    const size_t from = out.size();
    s.played.each([&](int id) {
        if (const int slot = tab().action[id]; slot >= 0 && !(s.acted >> slot & 1)) action_moves(d, id, out);
    });
    s.hand.each([&](int id) { card_moves(d, id, out); });
    add_savings(d, from, out);
    s.hand.each([&](int id) { out.push_back({Kind::Sell, static_cast<uint8_t>(id)}); });
}

void play(Duel& d, const Move& m) {
    Side& s = d.p[d.turn];
    if (m.kind == Kind::Place) {
        const Spot spot = static_cast<Spot>(d.spots[0]);
        std::copy(d.spots.begin() + 1, d.spots.end(), d.spots.begin());
        d.spots.back() = 0;
        if (spot == Spot::Claim) s.claim |= bit(m.id);
        else place(d, d.turn, spot, m.id, struck(d, d.turn, m));
        return settle(d);
    }
    if (m.kind == Kind::Discard) {
        if (m.id == kNoCard) d.university = 0;
        else s.hand.reset(m.id), d.gone[d.turn].set(m.id), --d.university, ++d.draw;
        return settle(d);
    }
    if (m.kind == Kind::Pass) {
        s.passed = 1;
        if (d.others_passed(d.turn)) end_generation(d);
        else end_turn(d);
        return;
    }
    if (m.kind == Kind::EndTurn) return end_turn(d);
    if (m.kind == Kind::Sell) {  // option 1: more cards are sold with the same action
        s.hand.reset(m.id), d.gone[d.turn].set(m.id), ++s.stock[MC];
        if (m.option) return;
        --d.left;
        return settle(d);
    }
    --d.left;
    switch (m.kind) {
        case Kind::First:
            s.first_action = 0;
            if (is(s, Corp::Inventrix)) d.draw = 3;
            else queue(d, Spot::City);
            break;
        case Kind::Project:
            pay(s, project_cost(s, m.id));
            if (is(s, Corp::CrediCor) && kProjectCost[m.id] >= 20) s.stock[MC] += 4;
            if (has(s, tab().standard)) s.stock[MC] += 3;
            if (m.id == PowerPlantProject) ++s.prod[EN];
            if (m.id == AsteroidProject) warm(d, s);
            if (m.id == AquiferProject) queue(d, Spot::Ocean);
            if (m.id == GreeneryProject) queue(d, Spot::Greenery);
            if (m.id == CityProject) ++s.prod[MC], queue(d, Spot::City);
            break;
        case Kind::Plants: s.stock[PL] = static_cast<int16_t>(s.stock[PL] - plants_needed(s)), queue(d, Spot::Greenery); break;
        case Kind::Heat: s.stock[HE] -= 8, warm(d, s); break;
        case Kind::Unmi: pay(s, 3), s.corp_used = 1, gain_tr(s, 1); break;
        case Kind::Claim: pay(s, 8), d.milestone[m.id] = static_cast<uint8_t>(d.turn + 1); break;
        case Kind::Fund: pay(s, kAwardCost[funded(d)]), d.award[m.id] = static_cast<uint8_t>(d.turn + 1); break;
        case Kind::Play: play_card(d, m); break;
        case Kind::Use: use_card(d, m); break;
        default: std::abort();
    }
    settle(d);
}

int most_choices(const Duel& d) {
    int n = std::min<int>(d.keep, d.offer.count());
    return d.price ? std::min(n, money(d.p[d.turn]) / d.price) : n;
}
void choose(Duel& d, const Bits& take) {
    Side& s = d.p[d.turn];
    pay(s, d.price * take.count());
    s.hand = s.hand | take;
    d.gone[d.turn] = d.gone[d.turn] | d.offer.minus(take);
    d.offer = {}, d.keep = d.price = 0;
    settle(d);
}

Table::Table(uint64_t seed, bool corporate) : rng(seed * 0x9E3779B97F4A7C15ull + 7) {
    (corporate ? all_cards() : base_cards()).each([&](int i) { deck.push_back(static_cast<uint8_t>(i)); });
    for (size_t i = deck.size() - 1; i > 0; --i) std::swap(deck[i], deck[rng() % (i + 1)]);  // not std::shuffle: differs by library
    std::vector<uint8_t> c(corporate ? 12 : 10);
    std::iota(c.begin(), c.end(), 0);
    for (size_t i = c.size() - 1; i > 0; --i) std::swap(c[i], c[rng() % (i + 1)]);
    for (int q = 0; q < kSeats; ++q) corps[q] = {c[2 * q], c[2 * q + 1]};
}
int Table::next(Duel& d) {
    if (deck.empty()) {
        if (discard.empty()) return -1;
        deck.swap(discard);
        std::sort(deck.begin(), deck.end());
        for (size_t i = deck.size() - 1; i > 0; --i) std::swap(deck[i], deck[rng() % (i + 1)]);
        d.gone = {};
        ++shuffles;
    }
    const int c = deck.back();
    deck.pop_back();
    return c;
}

Duel new_duel(bool corporate, int players) {
    if (players < 2 || players > kSeats) std::fprintf(stderr, "built for up to %d players\n", kSeats), std::exit(1);
    Duel d;
    d.corporate = corporate, d.players = static_cast<uint8_t>(players), d.to_buy = static_cast<uint8_t>((1 << players) - 1);
    if (!corporate) for (Side& s : d.sides()) s.prod.fill(1);
    return d;
}
void take_corporation(Duel& d, int player, int corp) {
    Side& s = d.p[player];
    s.corp = static_cast<uint8_t>(corp);
    auto tag = [&](TagId t) { ++s.tags[t]; };
    switch (static_cast<Corp>(corp)) {
        case Corp::CrediCor: s.stock[MC] = 57; break;
        case Corp::Ecoline: s.stock[MC] = 36, s.stock[PL] = 3, s.prod[PL] += 2, tag(Plant); break;
        case Corp::Helion: s.stock[MC] = 42, s.prod[HE] += 3, tag(Space_); break;
        case Corp::InterplanetaryCinematics: s.stock[MC] = 30, s.stock[ST] = 20, tag(Building); break;
        case Corp::Inventrix: s.stock[MC] = 45, s.first_action = 1, tag(Science); break;
        case Corp::MiningGuild: s.stock[MC] = 30, s.stock[ST] = 5, ++s.prod[ST], tag(Building), tag(Building); break;
        case Corp::PhoboLog: s.stock[MC] = 23, s.stock[TI] = 10, tag(Space_); break;
        case Corp::TharsisRepublic: s.stock[MC] = 40, s.first_action = 1, tag(Building); break;
        case Corp::ThorGate: s.stock[MC] = 48, ++s.prod[EN], tag(Power); break;
        case Corp::Unmi: s.stock[MC] = 40, tag(Earth); break;
        case Corp::SaturnSystems: s.stock[MC] = 42, ++s.prod[TI], ++s.prod[MC], tag(Jovian); break;
        case Corp::Teractor: s.stock[MC] = 60, tag(Earth); break;
        default: std::abort();
    }
}
int most_bought(const Duel& d, int player) { return money(d.p[player]) / 3; }
void buy(Duel& d, int player, const Bits& offered, const Bits& take) {
    Side& s = d.p[player];
    pay(s, 3 * take.count());
    s.hand = s.hand | take;
    d.gone[player] = d.gone[player] | offered.minus(take);
    d.to_buy &= static_cast<uint8_t>(~(1 << player));
}

void reveal(Duel& d, Table& t) {
    Side& s = d.p[d.turn];
    if (d.search) {
        d.search = 0;
        if (const int c = t.next(d); c >= 0) {
            if (tab().card[c].tags[Microbe]) counter(s, tab().search) = 1;
            t.discard.push_back(static_cast<uint8_t>(c));
            for (int q = 0; q < d.n(); ++q) d.gone[q].set(c);
        }
    }
    for (; d.draw; --d.draw)
        if (const int c = t.next(d); c >= 0) s.hand.set(c);
    for (; d.look; --d.look)
        if (const int c = t.next(d); c >= 0) d.offer.set(c);
    settle(d);
}

void check(const Duel& d) {
    auto fail = [&](const char* what) {
        std::fprintf(stderr, "impossible position (generation %d): %s\n", d.generation, what);
        std::abort();
    };
    Bits seen;
    int tiles = std::popcount(d.ocean);
    Mask all = d.ocean;
    for (const Side& s : d.p) {
        for (const Bits& b : {s.hand, s.played, s.events}) {
            if ((seen & b).any()) fail("a card in two places");
            seen = seen | b;
        }
        for (int r = 0; r < kResources; ++r) {
            if (s.stock[r] < 0) fail("negative stock");
            if (s.prod[r] < (r == MC ? -5 : 0)) fail("negative production");
        }
        tiles += std::popcount(s.green) + std::popcount(s.city) + std::popcount(s.special);
        all |= s.green | s.city | s.special;
        for (int h = 0; h < kHolders; ++h) if (s.counter[h] && !s.played[tab().holder_at[h]]) fail("resources on a card not in play");
    }
    if (std::popcount(all) != tiles) fail("two tiles on a space");
    if (std::popcount(d.ocean) != d.oceans || d.oceans > kMaxOceans || d.temp > kTempSteps || d.oxygen > kMaxOxygen) fail("parameters");
    if (claimed(d) > 3 || funded(d) > 3) fail("milestones or awards");
}

std::string name(const Move& m) {
    static const char* projects[] = {"power plant", "asteroid", "aquifer", "greenery", "city"};
    static const char* milestones[] = {"Terraformer", "Mayor", "Gardener", "Builder", "Planner"};
    static const char* awards[] = {"Landlord", "Banker", "Scientist", "Thermalist", "Miner"};
    auto card = [](int i) { return std::string(cards()[i].name); };
    std::string on;
    const auto saved = [&](int n, const char* metal) { if (n) on += " keeping " + (n == kAllMetal ? "all" : std::to_string(n)) + metal; };
    saved(m.save & 15, " steel"), saved(m.save >> 4, " titanium");
    if (m.a != kNoCard) on += " > " + card(m.a);
    if (m.b != kNoCard) on += " > " + card(m.b);
    if (m.option) on += " (" + std::to_string(m.option) + ")";
    if (m.target != kNoCard) on += " on player " + std::to_string(m.target + 1);
    switch (m.kind) {
        case Kind::Pass: return "pass";
        case Kind::EndTurn: return "end turn";
        case Kind::Project: return std::string("project ") + projects[m.id];
        case Kind::Plants: return "plants to greenery";
        case Kind::Heat: return "heat to temperature";
        case Kind::Unmi: return "UNMI raises TR";
        case Kind::Sell: return "sell " + card(m.id);
        case Kind::Claim: return std::string("claim ") + milestones[m.id];
        case Kind::Fund: return std::string("fund ") + awards[m.id];
        case Kind::Play: return "play " + card(m.id) + on;
        case Kind::Use: return "use " + card(m.id) + on;
        case Kind::Place: return "@" + std::to_string(m.id) + on;
        case Kind::Discard: return m.id == kNoCard ? "keep hand" : "discard " + card(m.id);
        case Kind::First: return "first action";
    }
    return "?";
}

Payment payment(const Duel& d, const Move& m) {
    const Side& s = d.p[d.turn];
    Side after = s;
    switch (m.kind) {
        case Kind::Project: pay(after, project_cost(s, m.id)); break;
        case Kind::Unmi: pay(after, 3); break;
        case Kind::Claim: pay(after, 8); break;
        case Kind::Fund: pay(after, kAwardCost[funded(d)]); break;
        case Kind::Play: pay_card(after, m.id, m.save); break;
        case Kind::Use:
            if (m.id == tab().search) pay(after, 1);
            else if (const auto& all = tab().card[m.id].actions; m.option < all.size()) {
                const CardAction& a = all[m.option];
                pay(after, a.spend[MC], a.steel_ok ? steel_value(s) : 0, a.titanium_ok ? titanium_value(s) : 0, m.save);
            }
            break;
        default: break;
    }
    return {s.stock[MC] - after.stock[MC], s.stock[ST] - after.stock[ST], s.stock[TI] - after.stock[TI], s.stock[HE] - after.stock[HE]};
}

std::string note(const Duel& d, const Move& m) {
    static const char* names[] = {"M€", "steel", "titanium", "plants", "energy", "heat"};
    const Tables& t = tab();
    const Side &s = d.p[d.turn], &o = d.p[struck(d, d.turn, m)];
    std::string out;
    auto add = [&](const std::string& text) { out += (out.empty() ? "" : ", ") + text; };
    auto amounts = [&](const auto& of, const std::string& before, const std::string& after) {
        for (int r = 0; r < kResources; ++r) if (of[r]) add(before + std::to_string(of[r]) + " " + names[r] + after);
    };
    auto taken = [&](const char* verb, int r, int most) { add(verb + std::to_string(std::min<int>(most, o.stock[r])) + " " + names[r]); };
    bool metal = false;  // may be paid with metal that is there
    if (m.kind == Kind::Play) {
        const Card& c = t.card[m.id];
        metal = (c.tags[Building] && s.stock[ST]) || (c.tags[Space_] && s.stock[TI]);
        const Card& box = m.id == t.robotic ? t.card[m.a] : c;
        if (box.alternatives.size() > 1) amounts(box.alternatives[m.option], "+", " production");
        if (m.id == t.insulation) add("turn " + std::to_string(m.option) + " heat production into M€ production");
        if (m.id == t.virus) m.option ? add("remove 2 of its animals") : taken("remove ", PL, 5);
        if (m.id == t.sabotage) m.option == 0 ? taken("remove ", TI, 3) : m.option == 1 ? taken("remove ", ST, 4) : taken("remove ", MC, 7);
        if (m.id == t.raiders) m.option ? taken("steal ", MC, 3) : taken("steal ", ST, 2);
        if (t.gift[m.id].plants && !m.option) add("take the plants");
        if (const int life = c.tags[Plant] + c.tags[Microbe] + c.tags[Animal]; life && has(s, t.viral)) {
            Duel with = d, without = d;
            without.p[d.turn].played.reset(t.viral);
            play(with, m), play(without, m);
            const bool on = t.holder[m.id] >= 0 && with.p[d.turn].counter[t.holder[m.id]] > without.p[d.turn].counter[t.holder[m.id]];
            add("Viral Enhancers: " + std::to_string(life) + (on ? " on this card" : life > 1 ? " plants" : " plant"));
        }
        // Each science tag, the card's own too: take a science off to draw if there is one, else add one, as play() does.
        if (const int tags = c.tags[Science]; tags && (m.id == t.olympus || has(s, t.olympus))) {
            const int there = m.id == t.olympus ? 0 : count(s, t.olympus);
            std::string what;
            for (int k = 0, n = there; k < tags; ++k) {
                what += k ? ", then " : "";
                what += n ? "remove 1 science to draw a card" : "add 1 science";
                n += n ? -1 : 1;
            }
            add("Olympus Conference: " + what);
        }
    } else if (m.kind == Kind::Use) {
        const Card& c = t.card[m.id];
        if (m.id == t.extreme) add(m.option ? "add 2 microbes" : "take 1 plant");
        else if (m.id == t.predators || m.id == t.ants) add(m.option ? "from your own card" : d.n() > 2 ? "from another player's card" : "from the other player's card");
        else if (m.option < c.actions.size()) {
            const CardAction& a = c.actions[m.option];
            metal = (a.steel_ok && s.stock[ST]) || (a.titanium_ok && s.stock[TI]);
            if (c.actions.size() > 1) {
                const std::string kind = c.tags[Animal] ? " animal" : c.tags[Microbe] ? " microbe" : " resource";
                auto some = [&](const char* verb, int n) { if (n) add(verb + std::to_string(n) + kind + (n > 1 ? "s" : "")); };
                amounts(a.spend, "spend ", ""), some("remove ", a.need_counter), amounts(a.stock, "take ", ""), some("add ", a.add_counter);
                if (a.oxygen) add("oxygen +" + std::to_string(a.oxygen));
                if (a.temperature) add("temperature +" + std::to_string(a.temperature) + " step");
                if (a.tr) add("TR +" + std::to_string(a.tr));
            }
        }
    }
    const Payment p = payment(d, m);
    if ((p.money || p.steel || p.titanium || p.heat) && (metal || (is(s, Corp::Helion) && s.stock[HE]))) {
        std::string with;
        auto part = [&](int n, const char* what) { if (n) with += (with.empty() ? "" : " + ") + std::to_string(n) + " " + what; };
        part(p.titanium, "titanium"), part(p.steel, "steel"), part(p.money, "M€"), part(p.heat, "heat");
        out += (out.empty() ? "pay " : "; pay ") + with;
    }
    return out;
}

}  // namespace mars::duel
