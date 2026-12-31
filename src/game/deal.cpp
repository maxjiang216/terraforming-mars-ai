#include "deal.hpp"

#include <algorithm>
#include <bit>
#include <numeric>

namespace mars {
namespace {

int id_of(const char* name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (std::string(cards()[i].name) == name) return static_cast<int>(i);
    std::abort();
}

struct Ids {
    int contacts = id_of("Business Contacts"), contest = id_of("Invention Contest");
    int guild = id_of("Inventors' Guild"), network = id_of("Business Network");
    int robotic = id_of("Robotic Workforce");
    int university = id_of("Mars University"), search = id_of("Search For Life");
    int fungus = id_of("Symbiotic Fungus"), extreme = id_of("Extreme-Cold Fungus");
    int capital = id_of("Capital"), commercial = id_of("Commercial District"), physics = id_of("Physics Complex");
    int shuttles = id_of("Immigration Shuttles");
    int jovian_vp[3] = {id_of("Ganymede Colony"), id_of("Io Mining Industries"), id_of("Water Import From Europa")};
};
const Ids& ids() {
    static const Ids i;
    return i;
}

// What the engine must see: only cards in hand are unused.
void sync(Deal& d) {
    d.g.used = ~d.hand;
    d.g.s.hand = static_cast<uint8_t>(d.hand.count());
    d.g.drawn = 0;  // the engine's limit on draws is not needed: a game never empties the deck
}

void settle(Deal& d) {
    if (d.look || d.draw || d.search) {
        d.phase = Phase::Reveal;
    } else if (d.offer.any()) {  // cards drawn while an offer was open (a corrected tile): back to it
        d.phase = Phase::Choose;
    } else if (d.university && d.hand.any()) {
        d.phase = Phase::Discard;
    } else {
        d.university = 0;
        d.phase = Phase::Act;
    }
}

// Cards that put microbes or animals on other cards leave a choice: which card, and for some
// plants instead. Each choice is a move of its own, a negative number (deal.hpp).
struct Chooser {
    int card;
    int microbes, animals, any;  // to add; any: a resource of the kind the card already holds
    int plants;                  // to take instead, or 0
    int use;                     // -1: when the card is played; else this action of the card
};
const std::vector<Chooser>& choosers() {
    static const std::vector<Chooser> list = {
        {id_of("Imported Hydrogen"), 3, 2, 0, 3, -1},     {id_of("Large Convoy"), 0, 4, 0, 5, -1},
        {id_of("Local Heat Trapping"), 0, 2, 0, 4, -1},   {id_of("Imported Nitrogen"), 3, 2, 0, 0, -1},
        {id_of("Aerobraked Ammonia Asteroid"), 2, 0, 0, 0, -1}, {id_of("Eos Chasma National Park"), 0, 1, 0, 0, -1},
        {id_of("CEO's Favorite Project"), 0, 0, 1, 0, -1}, {id_of("Symbiotic Fungus"), 1, 0, 0, 0, 0},
        {id_of("Extreme-Cold Fungus"), 2, 0, 0, 0, 1},
    };
    return list;
}
// The chooser of an engine move, or -1.
int chooser_of(int move) {
    if (move < kPlay || move >= kSell) return -1;
    static const auto table = [] {
        std::vector<int8_t> t(kMoves, -1);
        for (size_t i = 0; i < choosers().size(); ++i) {
            const Chooser& c = choosers()[i];
            t[c.use < 0 ? kPlay + c.card : kUse + 2 * c.card + c.use] = static_cast<int8_t>(i);
        }
        return t;
    }();
    return table[move];
}

// A choice: which chooser, the card that gets the microbes and the one that gets the rest (-1: none).
struct Choice { int chooser, microbes_on, rest_on; };
constexpr int kNone = kMaxCards;
int encode(const Choice& c) {
    auto at = [](int card) { return card < 0 ? kNone : card; };
    return -2 - ((c.chooser * (kMaxCards + 1) + at(c.microbes_on)) * (kMaxCards + 1) + at(c.rest_on));
}
Choice decode(int move) {
    const int code = -2 - move, rest = code % (kMaxCards + 1), on = code / (kMaxCards + 1) % (kMaxCards + 1);
    return {code / (kMaxCards + 1) / (kMaxCards + 1), on == kNone ? -1 : on, rest == kNone ? -1 : rest};
}

// Cards in play that can hold the resource and are worth it, for terraforming or for points.
CardSet holders(const Deal& d, int tag) {
    static const auto useful = [] {
        CardSet s;
        for (int i = 0; i < kMaxCards; ++i) {
            const Card& c = cards()[i];
            s[i] = c.counters_per_vp || i == ids().physics;
            for (const CardAction& a : c.actions) s[i] = s[i] || a.need_counter;
        }
        return s;
    }();
    CardSet out = d.g.played & useful;
    for (size_t i = out._Find_first(); i < kMaxCards; i = out._Find_next(i))
        if (tag >= 0 ? !cards()[i].tags[tag] : !d.g.counter[i]) out.reset(i);
    return out;
}
void expand(const Deal& d, int chooser, std::vector<int>& moves) {
    const Chooser& c = choosers()[chooser];
    std::vector<int> microbes, rest;
    auto fill = [&](std::vector<int>& to, int tag) {
        const CardSet on = holders(d, tag);
        for (size_t i = on._Find_first(); i < kMaxCards; i = on._Find_next(i))
            if (static_cast<int>(i) != c.card) to.push_back(static_cast<int>(i));
    };
    if (c.microbes) fill(microbes, Microbe);
    if (c.animals) fill(rest, Animal);
    if (c.any) fill(rest, -1);
    if (c.plants) {  // one or the other; the plants are the engine's own move
        for (int i : microbes) moves.push_back(encode({chooser, i, -1}));
        for (int i : rest) moves.push_back(encode({chooser, -1, i}));
        return;
    }
    if (microbes.empty()) microbes.push_back(-1);
    if (rest.empty()) rest.push_back(-1);
    for (int a : microbes)
        for (int b : rest)
            if (a >= 0 || b >= 0) moves.push_back(encode({chooser, a, b}));
}

// Can the move put a tile on the map? Raising the temperature to 0 C places an ocean.
bool may_place(const Deal& d, int move) {
    if (move == kPass || is_sale(move)) return false;
    struct Kind { bool tile = false, raises = false; };
    static const auto table = [] {
        std::vector<Kind> t(kDealMoves);
        for (Action a : {Action::Aquifer, Action::Greenery, Action::City, Action::ConvertPlants}) t[kStandard + static_cast<int>(a)].tile = true;
        for (Action a : {Action::Asteroid, Action::ConvertHeat}) t[kStandard + static_cast<int>(a)].raises = true;
        for (int i = 0; i < kMaxCards; ++i) {
            const Card& c = cards()[i];
            Kind k;
            k.tile = c.oceans || c.greenery || c.city || c.tile != TileOn::None || c.special == Special::ArtificialLake ||
                     c.special == Special::MiningRights || c.special == Special::MiningArea || c.special == Special::UrbanizedArea ||
                     c.special == Special::EcologicalZone || c.special == Special::IndustrialCenter;
            k.raises = c.temperature || c.oxygen;
            t[kPlay + i] = t[kPlayAlt + i] = k;
            for (size_t a = 0; a < c.actions.size() && a < 2; ++a)
                t[kUse + 2 * i + a] = {c.actions[a].ocean > 0, c.actions[a].temperature || c.actions[a].oxygen};
        }
        return t;
    }();
    if (move < 0) {
        const Chooser& c = choosers()[decode(move).chooser];
        if (c.use >= 0) return false;
        move = kPlay + c.card;
    }
    constexpr int kThaw = 15;  // 0 C in steps
    return table[move].tile || (table[move].raises && d.g.s.temp < kThaw && d.g.s.temp + 4 >= kThaw);
}

// Where the first tile of a move may go, and where the engine puts it (allowed 0: no tile).
Placing try_out(const Deal& d, int move, Deal& after) {
    after = d;
    placing = {.active = true};
    deal_play(after, move);
    const Placing p = placing;
    placing = {};
    return p;
}

// Other spaces for the tile, each the best in one respect.
void add_spaces(const Deal& d, int move, int spots, std::vector<int>& moves) {
    Deal after;
    const Placing p = try_out(d, move, after);
    if (!p.allowed) return;
    const State& s = d.g.s;
    const Mask spot = bit(p.used), taken = s.ocean_tiles | s.greeneries | s.cities | s.neutral_greeneries | s.neutral_cities | s.special_tiles;
    static const Mask land = [] {
        Mask m = 0;
        for (int i = 0; i < kSpaces; ++i) if (!board()[i].ocean_area && !board()[i].noctis) m |= bit(i);
        return m;
    }();
    // Tiles that a neighbour of this kind makes worth points.
    const Mask good = after.g.s.cities & spot ? s.greeneries | s.neutral_greeneries
                      : after.g.s.ocean_tiles & spot ? (d.capital >= 0 ? bit(d.capital) : 0)
                      : after.g.s.greeneries & spot ? s.cities : s.cities | s.neutral_cities;
    if (spots >= 9) {
        for (Mask m = p.allowed & ~spot; m; m &= m - 1) moves.push_back(with_space(move, std::countr_zero(m)));
        return;
    }
    if (spots >= 4) {  // of each kind of bonus the space with most of it, and the one with most points
        enum { Nothing, Plants, Steel, Titanium, Cards, Sea, kKinds };
        std::array<std::array<int, 2>, kKinds> best, top;
        for (auto& b : best) b.fill(-1);
        for (auto& b : top) b.fill(-1);
        for (Mask m = p.allowed; m; m &= m - 1) {
            const int i = std::countr_zero(m);
            const Space& a = board()[i];
            const int points = std::popcount(a.neighbours & good), room = std::popcount(a.neighbours & land & ~taken);
            const int sea = std::popcount(a.neighbours & s.ocean_tiles);
            const std::array<int, kKinds> gives{!a.plants && !a.steel && !a.titanium && !a.cards && !sea, a.plants, a.steel, a.titanium, a.cards, sea};
            for (int k = 0; k < kKinds; ++k) {
                if (!gives[k]) continue;
                const std::array<int, 2> value{gives[k] * 4096 + points * 256 + room * 16 + sea, points * 4096 + gives[k] * 256 + room * 16 + sea};
                for (int v = 0; v < 2; ++v) if (value[v] > top[k][v]) top[k][v] = value[v], best[k][v] = i;
            }
        }
        Mask out = 0;
        for (const auto& b : best) for (int i : b) if (i >= 0) out |= bit(i);
        for (Mask m = out & ~spot; m; m &= m - 1) moves.push_back(with_space(move, std::countr_zero(m)));
        return;
    }
    std::array<int, 3> best{-1, -1, -1}, top{-1, -1, -1};
    for (Mask m = p.allowed; m; m &= m - 1) {
        const int i = std::countr_zero(m);
        const Space& a = board()[i];
        const int points = std::popcount(a.neighbours & good), room = std::popcount(a.neighbours & land & ~taken);
        const int bonus = 2 * a.plants + 2 * a.steel + 3 * a.titanium + 3 * a.cards + 2 * std::popcount(a.neighbours & s.ocean_tiles);
        const std::array<int, 3> value{points * 1024 + bonus * 8 + room, room * 1024 + points * 128 + bonus, bonus * 1024 + points * 8 + room};
        for (int k = 0; k < 3; ++k) if (value[k] > top[k]) top[k] = value[k], best[k] = i;
    }
    for (int k = 0; k < std::min(spots, 3); ++k)
        if (best[k] != p.used && std::find(best.begin(), best.begin() + k, best[k]) == best.begin() + k) moves.push_back(with_space(move, best[k]));
}

void offer(Deal& d, int look, int keep, int price) {
    d.look = look, d.keep = keep, d.price = price;
}

}  // namespace

Setup shuffle_setup(uint64_t seed) {
    std::mt19937_64 rng(seed * 0x9E3779B97F4A7C15ull + 1);
    // Not std::shuffle, whose result depends on the library.
    auto below = [&](uint64_t n) { return rng() % n; };
    Setup s;
    std::iota(s.deck.begin(), s.deck.end(), 0);
    for (int i = kMaxCards - 1; i > 0; --i) std::swap(s.deck[i], s.deck[below(i + 1)]);
    const int n = static_cast<int>(Corp::Count);
    int a = below(n), b = below(n - 1);
    b += b >= a;
    s.corps = {static_cast<Corp>(a), static_cast<Corp>(b)};
    return s;
}

Deal new_deal(const Setup& setup, Corp corp) {
    Deal d;
    d.g = new_card_game(corp);
    d.g.dealt = true;
    std::array<int, 4> costs;
    for (int i = 0; i < 4; ++i) costs[i] = cards()[setup.deck[i]].cost;
    const NeutralLayout layout = place_neutrals(costs);
    State& s = d.g.s;
    if (corp == Corp::TharsisRepublic) {  // undo the city of new_game(), placed on another map
        s = State{};
        s.corp = corp;
        s.money = 40, s.money_prod = 2;
        d.first_actions = 1;
    }
    if (corp == Corp::Inventrix) d.first_actions = 1;
    s.neutral_cities = layout.cities;
    s.neutral_greeneries = layout.greeneries;
    offer(d, 10, 10, 3);
    d.phase = Phase::Reveal;
    d.g.research = false;
    sync(d);
    return d;
}

void reveal(Deal& d, const std::array<uint8_t, kMaxCards>& deck) {
    auto next = [&] { d.seen.set(deck[d.top]); return deck[d.top++]; };
    if (d.search) {
        d.search = false;
        if (d.top < kMaxCards && cards()[next()].tags[Microbe]) d.g.counter[ids().search] = 1;
    }
    for (; d.draw && d.top < kMaxCards; --d.draw) d.hand.set(next());
    d.draw = 0;
    if (d.look) {
        d.offer.reset();
        for (; d.look && d.top < kMaxCards; --d.look) d.offer.set(next());
        d.look = 0;
        sync(d);
        d.phase = Phase::Choose;
        return;
    }
    sync(d);
    settle(d);
}

void reveal_blank(Deal& d) {
    d.search = false;
    d.g.s.money += d.draw + (d.price ? 0 : std::min(d.look, d.keep));
    d.draw = d.look = d.keep = d.price = 0;
    d.offer.reset();
    sync(d);
    settle(d);
}

int most_choices(const Deal& d) {
    int n = std::min<int>(d.keep, static_cast<int>(d.offer.count()));
    if (d.price) {
        int money = d.g.s.money + (d.g.s.corp == Corp::Helion ? d.g.s.heat : 0);
        n = std::min(n, money / d.price);
    }
    return n;
}

void choose(Deal& d, const CardSet& take) {
    State& s = d.g.s;
    int cost = d.price * static_cast<int>(take.count());
    int from_money = std::min<int>(s.money, cost);
    s.money -= from_money, s.heat -= cost - from_money;
    d.hand |= take;
    d.offer.reset();
    d.keep = d.price = 0;
    if (d.first_actions) {
        d.first_actions = 0;
        if (s.corp == Corp::Inventrix) d.draw += 3;
        if (s.corp == Corp::TharsisRepublic) {
            s.hand = 0;
            place(s, Tile::City);
            d.draw += s.hand;  // placement bonus
        }
    }
    sync(d);
    settle(d);
}

bool deal_legal(const Deal& d, int move) {
    std::vector<int> legal;
    deal_moves(d, legal);
    const int space = space_of(move), plain = without_space(move);
    if (std::find(legal.begin(), legal.end(), plain) == legal.end()) return false;
    if (space < 0) return true;
    if (space >= kSpaces || !may_place(d, plain)) return false;
    Deal after;
    return try_out(d, plain, after).allowed >> space & 1;
}

Mask tile_spaces(const Deal& d, int move) {
    if (!may_place(d, move)) return 0;
    Deal after;
    return try_out(d, move, after).allowed;
}

void deal_moves(const Deal& d, std::vector<int>& moves, int spots) {
    moves.clear();
    if (d.phase == Phase::Act) {
        legal_moves(d.g, moves);
        std::erase_if(moves, [](int m) {
            return m == kStandard + static_cast<int>(Action::SellCard) ||
                   (m >= kUse && (m - kUse) / 2 == ids().search);
        });
        const Game& g = d.g;
        const int search = ids().search, fungus = ids().fungus;
        if (g.played[search] && !g.acted[search] && !g.counter[search] && g.s.money + (g.s.corp == Corp::Helion ? g.s.heat : 0) > 0) moves.push_back(kUse + 2 * search);
        const size_t plain = moves.size();
        for (size_t i = 0; i < plain; ++i)
            if (const int c = chooser_of(moves[i]); c >= 0 && choosers()[c].use < 0) {
                const size_t before = moves.size();
                expand(d, c, moves);
                // Without a choice of plants the bare move only wastes the resources.
                if (!choosers()[c].plants && moves.size() > before) moves[i] = kPass;
            }
        std::erase(moves, kPass);
        moves.insert(moves.begin(), kPass);
        std::erase(moves, kUse + 2 * ids().extreme + 1);  // the engine's own idea of it
        for (int card : {fungus, ids().extreme})
            if (g.played[card] && !g.acted[card]) expand(d, chooser_of(kUse + 2 * card + (card == ids().extreme)), moves);
        if (spots > 0)
            for (size_t i = 0, n = moves.size(); i < n; ++i)
                if (may_place(d, moves[i])) add_spaces(d, moves[i], spots, moves);
    } else if (d.phase == Phase::Discard) {
        moves.push_back(kPass);
    } else {
        return;
    }
    for (size_t i = d.hand._Find_first(); i < kMaxCards; i = d.hand._Find_next(i))
        moves.push_back(kSell + static_cast<int>(i));
}

Mask deal_spaces(const Deal& d, int move, int* engines) {
    if (d.phase != Phase::Act || !may_place(d, move)) return 0;
    Deal after;
    const Placing p = try_out(d, move, after);
    if (engines) *engines = p.used;
    return p.allowed;
}

void deal_play(Deal& d, int move) {
    if (const int space = space_of(move); space >= 0) {
        placing = {.active = true, .want = space};
        deal_play(d, without_space(move));
        placing = {};
        return;
    }
    Game& g = d.g;
    if (d.phase == Phase::Discard) {
        if (move == kPass) {
            d.university = 0;
        } else {
            d.hand.reset(move - kSell);
            --d.university;
            ++d.draw;
        }
        sync(d);
        settle(d);
        return;
    }
    if (move < kPass) {
        const Choice choice = decode(move);
        const Chooser c = choosers()[choice.chooser];
        if (c.use >= 0) g.acted.set(c.card);
        else deal_play(d, kPlay + c.card);  // with the plants, if any
        auto add = [&](int card, int n) {
            if (card >= 0) g.counter[card] = static_cast<uint8_t>(std::min(255, g.counter[card] + n));
        };
        add(choice.microbes_on, c.microbes);
        add(choice.rest_on, c.animals + c.any);
        g.s.plants -= c.plants;
        return;
    }
    if (move >= kSell) {
        d.hand.reset(move - kSell);
        ++g.s.money;
        sync(d);
        return;
    }
    if (move == kPass) {
        play(g, kPass);
        g.over = g.research = false;
        g.bought = 0;
        if (g.s.generation > kLastGeneration) {
            d.phase = Phase::Over;
            return;
        }
        offer(d, 4, 4, 3);
        sync(d);
        d.phase = Phase::Reveal;
        return;
    }
    if (move >= kUse) {
        int id = (move - kUse) / 2;
        if (id == ids().guild || id == ids().network) {  // look first, then buy or not
            g.acted.set(id);
            offer(d, 1, 1, 3);
            d.phase = Phase::Reveal;
            return;
        }
    }
    if (move == kUse + 2 * ids().search) {
        g.acted.set(ids().search);
        --(g.s.money > 0 ? g.s.money : g.s.heat);  // heat: Helion
        d.search = true;
        d.phase = Phase::Reveal;
        return;
    }
    const Mask cities = g.s.cities, specials = g.s.special_tiles;
    int before = g.s.hand, card = -1;
    if (move >= kPlay && move < kUse) {
        card = (move - kPlay) % kMaxCards;
        if (move >= kPlayAlt && copies(card)) card = ids().robotic;
        --before;
    }
    play(g, move);
    int drawn = g.s.hand - before;
    if (card >= 0) {
        d.hand.reset(card);
        if (card == ids().capital && g.s.cities != cities) d.capital = std::countr_zero(g.s.cities ^ cities);
        if (card == ids().commercial && g.s.special_tiles != specials) d.commercial = std::countr_zero(g.s.special_tiles ^ specials);
        if (card == ids().contacts || card == ids().contest) {
            // The engine drew what is kept; a draw by another effect stays a plain draw.
            int kept = cards()[card].draw;
            drawn -= kept;
            offer(d, card == ids().contacts ? 4 : 3, kept, 0);
        }
        if (ids().university >= 0 && g.played[ids().university]) d.university += cards()[card].tags[Science];
    }
    d.draw += drawn;
    sync(d);
    settle(d);
}

namespace {
// The last greeneries go by the engine's rule, which prefers plants to points, or each beside the
// most cities, whichever scores more. Herbivores gain from them too.
Game with_last_greeneries(const Game& g) {
    const int per = g.s.corp == Corp::Ecoline ? 7 : 8;
    if (g.s.plants < per) return g;
    static const int herbivores = id_of("Herbivores");
    auto fed = [&](Game& to) {
        if (g.played[herbivores]) to.counter[herbivores] += std::popcount(to.s.greeneries) - std::popcount(g.s.greeneries);
    };
    Game plain = g, other = g;
    place_last_greeneries(plain.s);
    State& s = other.s;
    while (s.plants >= per) {
        int best = -1, top = -1;
        for (Mask m = legal_spaces(s, Tile::Greenery); m; m &= m - 1) {
            const int i = std::countr_zero(m), value = 8 * std::popcount(board()[i].neighbours & s.cities) + board()[i].plants;
            if (value > top) top = value, best = i;
        }
        if (best < 0) break;
        s.plants += board()[best].plants - per;
        s.greeneries |= bit(best);
    }
    s.plants = std::min<int16_t>(s.plants, per - 1);
    fed(plain), fed(other);
    return score(other) > score(plain) ? other : plain;
}
}  // namespace

Mask last_greeneries(const Deal& d) { return with_last_greeneries(d.g).s.greeneries & ~d.g.s.greeneries; }

int deal_vp(const Deal& d) {
    const Game& g = d.g;
    const State& s = g.s;
    int vp = score(with_last_greeneries(g));  // TR, tiles, printed points, resources on cards
    for (int id : ids().jovian_vp) vp += g.played[id] ? g.tags[Jovian] : 0;
    vp += 2 * g.counter[ids().physics];
    if (g.played[ids().shuttles]) {
        int cities = std::popcount(s.cities | s.neutral_cities);
        for (size_t i = g.played._Find_first(); i < kMaxCards; i = g.played._Find_next(i))
            cities += cards()[i].is_city && !cards()[i].city;  // off the map
        vp += cities / 3;
    }
    if (d.capital >= 0) vp += std::popcount(board()[d.capital].neighbours & s.ocean_tiles);
    if (d.commercial >= 0) vp += std::popcount(board()[d.commercial].neighbours & (s.cities | s.neutral_cities));
    return vp;
}

std::pair<int, Mask> best_last_greeneries(const Deal& d) {
    const int per = d.g.s.corp == Corp::Ecoline ? 7 : 8;
    const int herbivores = id_of("Herbivores");
    std::pair<int, Mask> best{deal_vp(d), last_greeneries(d)};
    auto place = [&](auto& self, const Deal& at, int left) -> void {
        if (at.g.s.plants < per) {
            if (const int vp = deal_vp(at); vp > best.first) best = {vp, at.g.s.greeneries & ~d.g.s.greeneries};
            return;
        }
        if (!left) return;
        for (Mask m = legal_spaces(at.g.s, Tile::Greenery); m; m &= m - 1) {
            const int i = std::countr_zero(m);
            Deal next = at;
            next.g.s.plants += board()[i].plants - per;
            next.g.s.greeneries |= bit(i);
            if (next.g.played[herbivores]) ++next.g.counter[herbivores];
            self(self, next, left - 1);
        }
    };
    if (d.g.s.plants >= per && d.g.s.plants < 4 * per) place(place, d, 3);
    return best;
}

Payment deal_payment(const Deal& d, int move) {
    move = without_space(move);
    if (d.phase != Phase::Act || move >= kSell) return {};
    if (move < kPass) {
        const Chooser& c = choosers()[decode(move).chooser];
        move = c.use < 0 ? kPlay + c.card : kUse + 2 * c.card + c.use;
    }
    return payment(d.g, move);
}

std::string deal_move_name(int move) {
    if (const int space = space_of(move); space >= 0) {
        int first = space;  // of its row
        while (first && board()[first - 1].row == board()[space].row) --first;
        return deal_move_name(without_space(move)) + " @ row " + std::to_string(board()[space].row + 1) + ", space " + std::to_string(space - first + 1);
    }
    if (move < kPass) {
        const Choice choice = decode(move);
        const Chooser& c = choosers()[choice.chooser];
        std::string on;
        auto add = [&](int card, int n, const char* what) {
            if (card >= 0) on += (on.empty() ? "" : ", ") + std::to_string(n) + " " + what + (n > 1 ? "s" : "") + " on " + cards()[card].name;
        };
        add(choice.microbes_on, c.microbes, "microbe");
        add(choice.rest_on, c.animals + c.any, c.animals ? "animal" : "resource");
        const std::string name = cards()[c.card].name;
        return (c.use < 0 ? "[" + name : "use[" + name) + ": " + on + "]";
    }
    return move >= kSell ? std::string("sell[") + cards()[move - kSell].name + "]" : move_name(move);
}

}  // namespace mars
