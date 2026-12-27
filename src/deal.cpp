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

void deal_moves(const Deal& d, std::vector<int>& moves) {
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
    } else if (d.phase == Phase::Discard) {
        moves.push_back(kPass);
    } else {
        return;
    }
    for (size_t i = d.hand._Find_first(); i < kMaxCards; i = d.hand._Find_next(i))
        moves.push_back(kSell + static_cast<int>(i));
}

void deal_play(Deal& d, int move) {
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

int deal_vp(const Deal& d) {
    const Game& g = d.g;
    const State& s = g.s;
    int vp = score(g);  // TR, tiles, printed points, resources on cards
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

std::string deal_move_name(int move) {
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
