// Tests of the two-player engine: random games with every position checked, all cards accounted
// for, points counted a second way, cards compared with the solo engine, and rules one by one.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

#include "../src/duel.hpp"

using namespace mars;
using namespace mars::duel;

#define CHECK(x) do { if (!(x)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

namespace {
int card(const char* n) {
    for (int i = 0; i < kMaxCards; ++i) if (std::string(cards()[i].name) == n) return i;
    std::printf("no card %s\n", n);
    std::exit(1);
}
uint8_t c8(const char* n) { return static_cast<uint8_t>(card(n)); }

// Points, written apart from the engine.
int slow_points(const Duel& d, int me) {
    const Side& s = d.p[me];
    Mask greens = 0, all_cities = 0;
    int off = 0;
    for (int q = 0; q < d.n(); ++q) greens |= d.p[q].green, all_cities |= d.p[q].city, off += d.p[q].played[card("Ganymede Colony")] + d.p[q].played[card("Phobos Space Haven")];
    std::map<int, char> tile;  // G, C, or other
    for (int i = 0; i < kSpaces; ++i) {
        if (greens >> i & 1) tile[i] = 'G';
        if (all_cities >> i & 1) tile[i] = 'C';
        if (d.ocean >> i & 1) tile[i] = 'O';
    }
    auto near = [&](int at, char kind) { int n = 0; for (int j : board()[at].around) n += j >= 0 && tile.count(j) && tile[j] == kind; return n; };
    int vp = s.tr;
    for (int i = 0; i < kSpaces; ++i) {
        if (s.green >> i & 1) ++vp;
        if (s.city >> i & 1) vp += near(i, 'G');
    }
    const int cities = std::popcount(all_cities) + off;
    int jovian = s.corp == static_cast<int>(Corp::SaturnSystems);
    s.played.each([&](int i) { jovian += cards()[i].tags[Jovian]; });
    (s.played | s.events).each([&](int i) {
        const std::string n = cards()[i].name;
        vp += cards()[i].vp;
        const int held = holder_slot(i) >= 0 ? s.counter[holder_slot(i)] : 0;
        if (n == "Birds" || n == "Fish" || n == "Livestock" || n == "Predators" || n == "Security Fleet") vp += held;
        if (n == "Ants" || n == "Small Animals" || n == "Herbivores" || n == "Pets" || n == "Ecological Zone") vp += held / 2;
        if (n == "Decomposers") vp += held / 3;
        if (n == "Tardigrades") vp += held / 4;
        if (n == "Physics Complex") vp += 2 * held;
        if (n == "Search For Life") vp += held ? 3 : 0;
        if (n == "Ganymede Colony" || n == "Io Mining Industries" || n == "Water Import From Europa") vp += jovian;
        if (n == "Immigration Shuttles") vp += cities / 3;
        if (n == "Capital" && s.capital >= 0) vp += near(s.capital, 'O');
        if (n == "Commercial District" && s.commercial >= 0) vp += near(s.commercial, 'C');
    });
    for (int k = 0; k < 5; ++k) {
        vp += d.milestone[k] == me + 1 ? 5 : 0;
        if (!d.award[k]) continue;
        std::vector<int> all;
        for (int q = 0; q < d.n(); ++q) all.push_back(award_standing(d, q, k));
        std::sort(all.rbegin(), all.rend());
        const int mine = award_standing(d, me, k);
        vp += mine == all[0] ? 5 : d.n() > 2 && all[1] < all[0] && mine == all[1] ? 2 : 0;
    }
    return vp;
}

// The table's discard pile: what left the hands and offers without being played.
void collect(Table& t, const Duel& before, const Duel& after) {
    for (int q = 0; q < before.n(); ++q) {
        Bits had = before.p[q].hand, has = after.p[q].hand | after.p[q].played | after.p[q].events;
        if (q == before.turn) had = had | before.offer, has = has | after.offer;
        had.minus(has).each([&](int i) { t.discard.push_back(static_cast<uint8_t>(i)); });
    }
}
void all_there(const Duel& d, const Table& t) {
    std::multiset<int> seen(t.deck.begin(), t.deck.end());
    seen.insert(t.discard.begin(), t.discard.end());
    for (const Side& s : d.p) for (const Bits& b : {s.hand, s.played, s.events}) b.each([&](int i) { seen.insert(i); });
    d.offer.each([&](int i) { seen.insert(i); });
    const Bits& used = d.corporate ? all_cards() : base_cards();
    CHECK(static_cast<int>(seen.size()) == used.count());
    used.each([&](int i) { CHECK(seen.count(i) == 1); });
}

Bits deal(Duel& d, Table& t, int n) {
    Bits b;
    for (int k = 0; k < n; ++k) if (const int c = t.next(d); c >= 0) b.set(c);
    return b;
}
Bits some(const Bits& from, int most, std::mt19937_64& rng, int chance) {
    Bits b;
    from.each([&](int i) { if (b.count() < most && int(rng() % 100) < chance) b.set(i); });
    return b;
}

struct Totals { long steps = 0, generations = 0, games = 0, shuffles = 0, capped = 0, points = 0, players = 0; std::set<int> played, used; std::set<int> kinds; int milestones = 0, awards = 0; } totals;

void random_game(uint64_t seed, bool corporate, int players) {
    std::mt19937_64 rng(seed);
    Table t(seed, corporate);
    Duel d = new_duel(corporate, players);
    for (int p = 0; p < players; ++p) {
        const Bits o = deal(d, t, 10);
        take_corporation(d, p, t.corps[p][rng() % 2]);
        const Bits b = some(o, most_bought(d, p), rng, 60);
        buy(d, p, o, b);
        o.minus(b).each([&](int i) { t.discard.push_back(static_cast<uint8_t>(i)); });
    }
    std::vector<Move> list;
    while (phase(d) != Phase::Over) {
        CHECK(++totals.steps < 100000000);
        check(d);
        all_there(d, t);
        for (int q = 0; q < players; ++q) {
            CHECK(points(d, q) == slow_points(d, q));
            int building = 0;
            d.p[q].played.each([&](int i) { building += cards()[i].tags[Building]; });
            const Corp c = static_cast<Corp>(d.p[q].corp);
            building += c == Corp::MiningGuild ? 2 : c == Corp::InterplanetaryCinematics || c == Corp::TharsisRepublic;
            CHECK(building == d.p[q].tags[Building]);
        }
        const Duel before = d;
        switch (phase(d)) {
            case Phase::Research: {
                CHECK(d.to_buy == (1 << players) - 1);
                for (int p = 0; p < players; ++p) {
                    const Bits o = deal(d, t, 4), b = some(o, most_bought(d, p), rng, 40);
                    buy(d, p, o, b);
                    o.minus(b).each([&](int i) { t.discard.push_back(static_cast<uint8_t>(i)); });
                }
                break;
            }
            case Phase::Reveal: reveal(d, t); break;
            case Phase::Choose: {
                const Bits b = some(d.offer, most_choices(d), rng, 60);
                choose(d, b);
                collect(t, before, d);
                break;
            }
            default: {
                moves(d, list);
                CHECK(!list.empty());
                size_t k = rng() % list.size();
                if (list[k].kind == Kind::Pass && rng() % 4) k = rng() % list.size();  // longer generations
                if (list[k].kind == Kind::Sell && rng() % 3) k = rng() % list.size();
                const Move m = list[k];
                totals.kinds.insert(static_cast<int>(m.kind));
                if (m.kind == Kind::Play) totals.played.insert(m.id);
                if (m.kind == Kind::Use) totals.used.insert(m.id);
                duel::play(d, m);
                CHECK(hash_of(d) != hash_of(before));
                collect(t, before, d);
                // The other player's hand is never touched, and never looked at.
                for (int q = 0; q < players; ++q) CHECK(q == before.turn || d.p[q].hand == before.p[q].hand);
                // A move that aims at somebody takes from nobody else.
                if (players > 2) for (int q = 0; q < players; ++q)
                    if (q != before.turn && q != m.target && d.generation == before.generation) for (int r = 0; r < kResources; ++r) CHECK(d.p[q].stock[r] >= before.p[q].stock[r] && d.p[q].prod[r] >= before.p[q].prod[r]);
            }
        }
    }
    totals.generations += d.generation - 1, ++totals.games, totals.shuffles += t.shuffles, totals.capped += d.generation > duel::kLastGeneration && !d.terraformed();
    for (int q = 0; q < players; ++q) totals.points += points(d, q);
    totals.players += players, totals.milestones += claimed(d), totals.awards += funded(d);
    double sum = 0;
    for (int q = 0; q < players; ++q) {
        sum += result(d, q);
        CHECK((result(d, q) > 0) == (margin(d, q) > 0 || (margin(d, q) == 0 && d.p[q].stock[MC] >= d.p[rival(d, q)].stock[MC])));
    }
    CHECK(std::abs(sum - 1) < 1e-9);
}

// A position in the action phase, both players with a corporation without effects here.
Duel plain(bool corporate = true) {
    Duel d = new_duel(corporate);
    take_corporation(d, 0, static_cast<int>(Corp::CrediCor)), take_corporation(d, 1, static_cast<int>(Corp::CrediCor));
    for (Side& s : d.p) s.prod.fill(2), s.stock.fill(100);
    d.to_buy = 0;
    return d;
}
std::vector<Move> list_for(const Duel& d, const char* n, bool savings = false) {
    std::vector<Move> all, out;
    moves(d, all);
    for (const Move& m : all) if ((m.kind == Kind::Play || m.kind == Kind::Use) && m.id == card(n) && (savings || !m.save)) out.push_back(m);
    return out;
}
void give(Duel& d, int p, const char* n) { d.p[p].hand.set(card(n)); }
void in_play(Duel& d, int p, const char* n, int held = 0) {
    d.p[p].played.set(card(n));
    for (int t = 0; t < kTags; ++t) d.p[p].tags[t] += static_cast<uint8_t>(cards()[card(n)].tags[t]);
    if (held) d.p[p].counter[holder_slot(card(n))] = static_cast<uint8_t>(held);
}
int held(const Duel& d, int p, const char* n) { return d.p[p].counter[holder_slot(card(n))]; }

void rules() {
    {   // Turns: one or two actions, then the other player; after a pass the other goes on alone.
        Duel d = plain();
        duel::play(d, {Kind::Project, PowerPlantProject});
        CHECK(d.turn == 0 && d.left == 1);
        duel::play(d, {Kind::EndTurn});
        CHECK(d.turn == 1 && d.left == 2);
        duel::play(d, {Kind::Pass});
        CHECK(d.turn == 0 && d.left == 2);
        duel::play(d, {Kind::Project, PowerPlantProject}), duel::play(d, {Kind::Project, PowerPlantProject});
        CHECK(d.turn == 0 && d.left == 2);
        CHECK(d.p[0].prod[EN] == 5);
        duel::play(d, {Kind::Pass});
        CHECK(d.generation == 2 && d.starter == 1 && d.turn == 1 && phase(d) == Phase::Research);
        CHECK(d.p[1].stock[MC] == 122 && d.p[1].stock[EN] == 2 && d.p[1].stock[HE] == 202);
    }
    {   // Asteroids take plants from the other player only; Protected Habitats stop that.
        Duel d = plain();
        give(d, 0, "Deimos Down");
        d.p[1].stock[PL] = 5;
        Duel e = d;
        duel::play(d, {Kind::Play, c8("Deimos Down")});
        CHECK(d.p[1].stock[PL] == 0 && d.p[0].stock[PL] == 100 && d.temp == 3 && d.p[0].tr == 23 && d.p[0].prod[HE] == 3);
        in_play(e, 1, "Protected Habitats");
        duel::play(e, {Kind::Play, c8("Deimos Down")});
        CHECK(e.p[1].stock[PL] == 5);
    }
    {   // "Any" production: the other player's if they have it, else our own, else the card cannot be played.
        Duel d = plain();
        d.temp = 19;
        give(d, 0, "Fish");
        Duel own = d, none = d;
        duel::play(d, {Kind::Play, c8("Fish")});
        CHECK(d.p[1].prod[PL] == 1 && d.p[0].prod[PL] == 2);
        own.p[1].prod[PL] = 0;
        duel::play(own, {Kind::Play, c8("Fish")});
        CHECK(own.p[1].prod[PL] == 0 && own.p[0].prod[PL] == 1);
        none.p[0].prod[PL] = none.p[1].prod[PL] = 0;
        CHECK(list_for(none, "Fish").empty());
    }
    {   // Hackers may take M€ production down to -5, no further.
        Duel d = plain();
        give(d, 0, "Hackers");
        d.p[1].prod[MC] = -3;
        duel::play(d, {Kind::Play, c8("Hackers")});
        CHECK(d.p[1].prod[MC] == -5 && d.p[0].prod[MC] == 4 && d.p[0].prod[EN] == 1);
        d = plain(), give(d, 0, "Hackers"), d.p[1].prod[MC] = -4;
        duel::play(d, {Kind::Play, c8("Hackers")});
        CHECK(d.p[1].prod[MC] == -4 && d.p[0].prod[MC] == 2);
    }
    {   // Sabotage, Hired Raiders, Virus.
        Duel d = plain();
        d.p[0].stock[MC] = 10, d.p[1].stock = {5, 1, 0, 3, 0, 0};
        for (const char* n : {"Sabotage", "Hired Raiders", "Virus"}) give(d, 0, n);
        in_play(d, 1, "Birds", 3), in_play(d, 1, "Pets", 4);
        CHECK(list_for(d, "Sabotage").size() == 2);  // no titanium there
        CHECK(list_for(d, "Virus").size() == 2);     // Birds or plants, not Pets
        Duel e = d;
        duel::play(e, {Kind::Play, c8("Sabotage"), 2});
        CHECK(e.p[1].stock[MC] == 0 && e.p[0].stock[MC] == 9);
        e = d;
        duel::play(e, {Kind::Play, c8("Hired Raiders"), 0});
        CHECK(e.p[1].stock[ST] == 0 && e.p[0].stock[ST] == 101 && e.p[0].stock[MC] == 9);
        duel::play(e, {Kind::Play, c8("Virus"), 1, c8("Birds")});
        CHECK(held(e, 1, "Birds") == 1);
        e = d;
        duel::play(e, {Kind::Play, c8("Hired Raiders"), 1});
        CHECK(e.p[1].stock[MC] == 2 && e.p[0].stock[MC] == 12);
    }
    {   // A card whose tile fits nowhere cannot be played (as in the phone app), but one whose oceans are used up can.
        Duel d = plain();
        d.oxygen = 14, d.temp = 15;
        for (const char* n : {"Lava Flows", "Artificial Lake", "Mohole Area"}) give(d, 0, n);
        CHECK(list_for(d, "Lava Flows").size() == 1 && list_for(d, "Artificial Lake").size() == 1 && list_for(d, "Mohole Area").size() == 1);
        Duel e = d;
        e.p[1].green |= spaces(d, 0, Spot::Volcano);
        CHECK(list_for(e, "Lava Flows").empty() && list_for(e, "Mohole Area").size() == 1);
        e = d;
        e.p[1].green |= spaces(d, 0, Spot::Land);
        CHECK(list_for(e, "Artificial Lake").empty());
        e.oceans = kMaxOceans;
        CHECK(list_for(e, "Artificial Lake").size() == 1);
    }
    {   // Metal may be kept: all but one or two units, or all, as far as the M€ go.
        const auto left = [](const Duel& d, const char* n) {
            std::vector<std::array<int, 3>> out;
            for (const Move& m : list_for(d, n, true)) {
                Duel e = d;
                duel::play(e, m);
                const duel::Payment p = payment(d, m);
                CHECK(p.money == d.p[0].stock[MC] - e.p[0].stock[MC] && p.steel == d.p[0].stock[ST] - e.p[0].stock[ST] && p.titanium == d.p[0].stock[TI] - e.p[0].stock[TI]);
                out.push_back({p.money, p.steel, p.titanium});
            }
            return out;
        };
        using All = std::vector<std::array<int, 3>>;
        Duel d = plain();
        give(d, 0, "Titanium Mine");  // 7 M€, building
        CHECK((left(d, "Titanium Mine") == All{{1, 3, 0}, {3, 2, 0}, {5, 1, 0}, {7, 0, 0}}));
        d.p[0].stock[MC] = 4;
        CHECK((left(d, "Titanium Mine") == All{{1, 3, 0}, {3, 2, 0}}));
        d.p[0].stock[ST] = 0, d.p[0].stock[MC] = 100;
        CHECK((left(d, "Titanium Mine") == All{{7, 0, 0}}));
        in_play(d, 0, "Water Import From Europa");  // 12 M€, titanium may be used
        CHECK((left(d, "Water Import From Europa") == All{{0, 0, 4}, {3, 0, 3}, {6, 0, 2}, {12, 0, 0}}));
    }
    {   // Olympus Conference: the note says what play() does, for each science tag in turn.
        const std::string adds = "add 1 science", draws = "remove 1 science to draw a card", olympus = "Olympus Conference: ";
        for (int there : {0, 1}) {
            Duel d = plain();
            in_play(d, 0, "Olympus Conference", there), give(d, 0, "Research"), give(d, 0, "Physics Complex"), give(d, 0, "Pets");
            const Move two{Kind::Play, c8("Research")}, one{Kind::Play, c8("Physics Complex")};
            CHECK(note(d, two).find(olympus + (there ? draws + ", then " + adds : adds + ", then " + draws)) != std::string::npos);
            CHECK(note(d, one).find(olympus + (there ? draws : adds)) != std::string::npos);
            CHECK(note(d, {Kind::Play, c8("Pets")}).find(olympus) == std::string::npos);
            Duel e = d;
            duel::play(e, two);
            CHECK(held(e, 0, "Olympus Conference") == there && e.draw == 3);  // two of its own
            e = d;
            duel::play(e, one);
            CHECK(held(e, 0, "Olympus Conference") == 1 - there && e.draw == there);
        }
        Duel d = plain();
        give(d, 0, "Olympus Conference");
        const Move own{Kind::Play, c8("Olympus Conference")};
        CHECK(note(d, own).find(olympus + adds) != std::string::npos);
        duel::play(d, own);
        CHECK(held(d, 0, "Olympus Conference") == 1 && !d.draw);
    }
    {   // Predators and Ants take from any card, but not from Pets or protected cards.
        Duel d = plain();
        in_play(d, 0, "Predators"), in_play(d, 0, "Small Animals", 2), in_play(d, 1, "Fish", 1), in_play(d, 1, "Pets", 3);
        CHECK(list_for(d, "Predators").size() == 2);
        Duel e = d;
        duel::play(e, {Kind::Use, c8("Predators"), 0, c8("Fish")});
        CHECK(held(e, 1, "Fish") == 0 && held(e, 0, "Predators") == 1 && list_for(e, "Predators").empty());
        in_play(d, 1, "Protected Habitats");
        CHECK(list_for(d, "Predators").size() == 1);
    }
    {   // Effects on both sides: cities and oceans. A greenery counts for a neighbour's city too.
        Duel d = plain();
        in_play(d, 1, "Rover Construction"), in_play(d, 1, "Immigrant City"), in_play(d, 1, "Pets", 1), in_play(d, 1, "Arctic Algae");
        d.p[1].corp = static_cast<uint8_t>(Corp::TharsisRepublic);
        duel::play(d, {Kind::Project, CityProject});
        CHECK(phase(d) == Phase::Place);
        duel::play(d, {Kind::Place, 21});
        CHECK(d.p[1].stock[MC] == 102 && d.p[1].prod[MC] == 4 && held(d, 1, "Pets") == 2);
        CHECK(d.p[0].stock[MC] == 100 - 25 + 4 && d.p[0].prod[MC] == 3);
        duel::play(d, {Kind::Project, AquiferProject});
        std::vector<Move> l;
        moves(d, l);
        CHECK(l.size() == 12);
        duel::play(d, l[0]);
        CHECK(d.p[1].stock[PL] == 102 && d.p[0].stock[PL] >= 100 && d.turn == 1);
        const int before = points(d, 0);
        const int near = board()[21].around[0];
        d.p[1].green |= bit(near);
        CHECK(points(d, 0) == before + 1);
        // No city beside a city; a greenery beside own tiles if possible.
        CHECK(!(spaces(d, 1, Spot::City) & board()[21].neighbours));
        CHECK(!(spaces(d, 1, Spot::Greenery) & ~board()[near].neighbours));
    }
    {   // Land Claim keeps the other player off, and only them.
        Duel d = plain();
        give(d, 0, "Land Claim");
        duel::play(d, {Kind::Play, c8("Land Claim")});
        duel::play(d, {Kind::Place, 20});
        CHECK((spaces(d, 0, Spot::City) >> 20 & 1) && !(spaces(d, 1, Spot::City) >> 20 & 1));
    }
    {   // Flooding: 4 M€ from a neighbour.
        Duel d = plain();
        give(d, 0, "Flooding");
        int at = -1, sea = -1;
        for (int i = 0; i < kSpaces && at < 0; ++i) if (board()[i].ocean_area) for (int j : board()[i].around) if (j >= 0 && !board()[j].ocean_area && !board()[j].noctis) at = j, sea = i;
        d.p[1].city = bit(at), d.p[1].stock[MC] = 3;
        duel::play(d, {Kind::Play, c8("Flooding")}), duel::play(d, {Kind::Place, static_cast<uint8_t>(sea)});
        CHECK(d.p[1].stock[MC] == 0 && d.p[0].tr == 21 && d.p[0].card_vp == -1);
    }
    {   // Milestones: 8 M€, three in all, first come first served. Awards: 8, 14, 20 M€.
        Duel d = plain();
        std::vector<Move> l;
        auto claims = [&] { moves(d, l); return std::count_if(l.begin(), l.end(), [](const Move& m) { return m.kind == Kind::Claim; }); };
        CHECK(claims() == 0);
        d.p[0].tr = 35, d.p[0].green = bit(20) | bit(21) | bit(22), d.p[0].tags[Building] = 8, d.p[0].off_cities = 3;
        CHECK(claims() == 4);
        duel::play(d, {Kind::Claim, Terraformer});
        CHECK(d.p[0].stock[MC] == 92 && claims() == 3);
        duel::play(d, {Kind::Claim, Mayor});
        d.p[1].tags[Building] = 8, d.p[1].tr = 40;
        CHECK(d.turn == 1 && claims() == 1);
        duel::play(d, {Kind::Claim, Builder});
        d.p[1].green = bit(30) | bit(31) | bit(32);
        CHECK(claims() == 0);
        d.p[1].green = 0;
        duel::play(d, {Kind::Fund, Banker});
        CHECK(d.p[1].stock[MC] == 84 && d.turn == 0);
        duel::play(d, {Kind::Fund, Miner}), duel::play(d, {Kind::Fund, Thermalist});
        CHECK(d.p[0].stock[MC] == 100 - 16 - 34 && funded(d) == 3);
        const int a = points(d, 0), b = points(d, 1);  // ties: both get the points
        ++d.p[0].prod[MC];
        CHECK(points(d, 0) == a && points(d, 1) == b - 5);
    }
    {   // Oxygen 8 raises the temperature, 0 C gives an ocean, all with TR.
        Duel d = plain();
        d.oxygen = 7, d.temp = 14;
        duel::play(d, {Kind::Project, GreeneryProject});
        duel::play(d, {Kind::Place, 21});
        CHECK(d.oxygen == 8 && d.temp == 15 && phase(d) == Phase::Place && d.p[0].tr == 22);
        std::vector<Move> l;
        moves(d, l);
        duel::play(d, l[0]);
        CHECK(d.oceans == 1 && d.p[0].tr == 23 && d.left == 1);
    }
    {   // The end: after the generation in which Mars is done, with production and last greeneries.
        Duel d = plain();
        d.temp = kTempSteps, d.oxygen = kMaxOxygen, d.oceans = kMaxOceans;
        for (int i = 0, n = 0; i < kSpaces && n < 9; ++i) if (board()[i].ocean_area && !board()[i].noctis) d.ocean |= bit(i), ++n;
        d.p[0].stock[PL] = 14, d.p[1].stock[PL] = 0;
        duel::play(d, {Kind::Pass});
        CHECK(phase(d) == Phase::Act);
        duel::play(d, {Kind::Pass});
        CHECK(phase(d) == Phase::Over && std::popcount(d.p[0].green) >= 2 && !d.p[1].green && d.p[0].tr == 20 && d.p[1].stock[MC] == 122);
        CHECK(result(d, 0) == 1);
    }
    {   // Martian Rails, Toll Station, Media Archives count what both players have.
        Duel d = plain();
        in_play(d, 0, "Martian Rails"), give(d, 0, "Toll Station"), give(d, 0, "Media Archives");
        d.p[1].city = bit(21), d.p[0].city = bit(20), d.p[1].tags[Space_] = 3, d.p[0].tags[Space_] = 5;
        d.p[1].events.set(card("Asteroid")), d.p[0].events.set(card("Comet"));
        duel::play(d, {Kind::Use, c8("Martian Rails")});
        CHECK(d.p[0].stock[MC] == 102 && d.p[0].stock[EN] == 99);
        d.left = 2, d.p[0].stock = {100, 0, 0, 0, 0, 0};
        duel::play(d, {Kind::Play, c8("Toll Station")});
        CHECK(d.p[0].prod[MC] == 5 && d.p[0].stock[MC] == 88);
        duel::play(d, {Kind::Play, c8("Media Archives")});
        CHECK(d.p[0].stock[MC] == 82);
    }
    {   // Robotic Workforce repeats an attack on production too.
        Duel d = plain();
        d.oxygen = 6;
        give(d, 0, "Robotic Workforce"), in_play(d, 0, "Biomass Combustors");
        const auto l = list_for(d, "Robotic Workforce");
        CHECK(l.size() == 1);
        duel::play(d, l[0]);
        CHECK(d.p[1].prod[PL] == 1 && d.p[0].prod[EN] == 4);
    }
    {   // Selling several cards is one action.
        Duel d = plain();
        for (const char* n : {"Comet", "Fish", "Birds"}) give(d, 0, n);
        duel::play(d, {Kind::Sell, c8("Comet"), 1}), duel::play(d, {Kind::Sell, c8("Fish"), 1}), duel::play(d, {Kind::Sell, c8("Birds")});
        CHECK(d.left == 1 && d.p[0].stock[MC] == 103 && !d.p[0].hand.any() && d.gone[0].count() == 3 && !d.gone[1].any());
    }
}

// Three or more players.
void table_rules() {
    auto many = [](int n) {
        Duel d = new_duel(true, n);
        for (int q = 0; q < n; ++q) take_corporation(d, q, static_cast<int>(Corp::CrediCor)), d.p[q].prod.fill(2), d.p[q].stock.fill(100);
        d.to_buy = 0;
        return d;
    };
    {   // Round the table, past those who have passed; the first player moves on by one seat.
        Duel d = many(4);
        duel::play(d, {Kind::Pass});
        CHECK(d.turn == 1);
        duel::play(d, {Kind::Project, PowerPlantProject}), duel::play(d, {Kind::EndTurn});
        CHECK(d.turn == 2);
        duel::play(d, {Kind::Pass});
        CHECK(d.turn == 3);
        duel::play(d, {Kind::Project, PowerPlantProject}), duel::play(d, {Kind::EndTurn});
        CHECK(d.turn == 1);  // not 0, who has passed
        duel::play(d, {Kind::Pass});
        CHECK(d.turn == 3 && d.generation == 1);
        duel::play(d, {Kind::Pass});
        CHECK(d.generation == 2 && d.starter == 1 && d.turn == 1 && d.to_buy == 15 && !d.p[0].passed);
    }
    {   // Plants: one player is chosen, among those who have any and are not protected.
        Duel d = many(5);
        give(d, 0, "Comet"), d.p[2].stock[PL] = 0, in_play(d, 3, "Protected Habitats");
        const auto l = list_for(d, "Comet");
        CHECK(l.size() == 2 && l[0].target == 1 && l[1].target == 4);
        duel::play(d, l[1]);
        CHECK(d.p[4].stock[PL] == 97 && d.p[1].stock[PL] == 100 && d.p[3].stock[PL] == 100);
        d = many(3), give(d, 0, "Comet"), d.p[1].stock[PL] = d.p[2].stock[PL] = 0;
        CHECK(list_for(d, "Comet").size() == 1);  // may still be played
    }
    {   // Production: whoever has it; our own only if nobody else does.
        Duel d = many(3);
        d.temp = 19, give(d, 0, "Fish"), d.p[1].prod[PL] = 0;
        auto l = list_for(d, "Fish");
        CHECK(l.size() == 1 && l[0].target == 2);
        Duel e = d;
        duel::play(e, l[0]);
        CHECK(e.p[2].prod[PL] == 1 && e.p[0].prod[PL] == 2);
        d.p[2].prod[PL] = 0, l = list_for(d, "Fish");
        CHECK(l.size() == 1);
        duel::play(d, l[0]);
        CHECK(d.p[0].prod[PL] == 1);
    }
    {   // Sabotage, Hired Raiders, Virus, Predators, each with every player it can hit; Robotic Workforce too.
        Duel d = many(3);
        for (const char* n : {"Sabotage", "Hired Raiders", "Virus", "Robotic Workforce"}) give(d, 0, n);
        d.p[1].stock[TI] = 0, in_play(d, 2, "Birds", 3), in_play(d, 1, "Fish", 2), in_play(d, 0, "Predators"), in_play(d, 0, "Biomass Combustors");
        CHECK(list_for(d, "Sabotage").size() == 5 && list_for(d, "Hired Raiders").size() == 4 && list_for(d, "Virus").size() == 4 && list_for(d, "Predators").size() == 2);
        CHECK(list_for(d, "Robotic Workforce").size() == 2);
        Duel e = d;
        duel::play(e, {Kind::Play, c8("Hired Raiders"), 1, kNoCard, kNoCard, 2});
        CHECK(e.p[2].stock[MC] == 97 && e.p[1].stock[MC] == 100 && e.p[0].stock[MC] == 102);
        for (const Move& m : list_for(d, "Virus")) if (m.option && m.a == c8("Birds")) { e = d, duel::play(e, m); CHECK(held(e, 2, "Birds") == 1 && held(e, 1, "Fish") == 2); }
        for (const Move& m : list_for(d, "Predators")) if (m.a == c8("Fish")) { e = d, duel::play(e, m); CHECK(held(e, 1, "Fish") == 1 && held(e, 0, "Predators") == 1); }
    }
    {   // Flooding: 4 M€ from one of the neighbours.
        Duel d = many(4);
        give(d, 0, "Flooding");
        int sea = -1;
        std::vector<int> land;
        for (int i = 0; i < kSpaces && land.size() < 2; ++i) {
            if (!board()[i].ocean_area) continue;
            land.clear(), sea = i;
            for (int j : board()[i].around) if (j >= 0 && !board()[j].ocean_area && !board()[j].noctis) land.push_back(j);
        }
        d.p[1].city = bit(land[0]), d.p[3].green = bit(land[1]);
        duel::play(d, {Kind::Play, c8("Flooding")});
        std::vector<Move> l;
        moves(d, l);
        std::erase_if(l, [&](const Move& m) { return m.id != sea; });
        CHECK(l.size() == 2 && l[0].target == 1 && l[1].target == 3);
        duel::play(d, l[1]);
        CHECK(d.p[3].stock[MC] == 96 && d.p[1].stock[MC] == 100);
    }
    {   // Awards: 5 and 2, ties are friendly, no second place after a tie for the first.
        Duel d = many(4);
        d.award[Banker] = 3;
        auto parts = [&](int a, int b, int c, int e) { d.p[0].prod[MC] = static_cast<int16_t>(a), d.p[1].prod[MC] = static_cast<int16_t>(b), d.p[2].prod[MC] = static_cast<int16_t>(c), d.p[3].prod[MC] = static_cast<int16_t>(e);
            return std::array{point_parts(d, 0)[5], point_parts(d, 1)[5], point_parts(d, 2)[5], point_parts(d, 3)[5]}; };
        CHECK((parts(9, 5, 4, 1) == std::array{5, 2, 0, 0}) && (parts(9, 9, 4, 1) == std::array{5, 5, 0, 0}) && (parts(9, 5, 5, 1) == std::array{5, 2, 2, 0}));
    }
    {   // Toll Station and Media Archives count all the others; every Saturn Systems sees a Jovian tag.
        Duel d = many(4);
        give(d, 0, "Toll Station"), give(d, 0, "Media Archives");
        for (int q = 1; q < 4; ++q) d.p[q].tags[Space_] = static_cast<uint8_t>(q);
        d.p[3].events.set(card("Asteroid")), d.p[2].events.set(card("Comet"));
        duel::play(d, list_for(d, "Toll Station")[0]);
        CHECK(d.p[0].prod[MC] == 8);
        const int had = d.p[0].stock[MC];
        duel::play(d, list_for(d, "Media Archives")[0]);
        CHECK(d.p[0].stock[MC] == had - 8 + 2);
    }
    {   // The first place counts, money breaks ties, the margin is to the best of the others.
        Duel d = many(3);
        d.p[0].tr = 30, d.p[1].tr = 40, d.p[2].tr = 40, d.p[2].stock[MC] = 101;
        CHECK(result(d, 0) == 0 && result(d, 1) == 0 && result(d, 2) == 1 && margin(d, 0) == -10 && margin(d, 1) == 0 && rival(d, 0) == 2 && rival(d, 2) == 1);
        d.p[1].stock[MC] = 101;
        CHECK(result(d, 1) == 0.5 && result(d, 2) == 0.5);
    }
}

// Every card that takes nothing and places nothing gives the same as in the solo engine.
void against_solo() {
    int same = 0;
    for (int id = 0; id < kMaxCards; ++id) {
        const Card& c = cards()[id];
        const std::string n = c.name;
        for (int option = 0; option < 2; ++option) {
            Duel d = plain();
            Game g = new_card_game(Corp::CrediCor);
            g.dealt = true, g.research = false;
            g.s.neutral_cities = g.s.neutral_greeneries = 0;
            for (int16_t* x : {&g.s.money, &g.s.steel, &g.s.titanium, &g.s.plants, &g.s.energy, &g.s.heat}) *x = 100;
            for (int16_t* x : {&g.s.money_prod, &g.s.steel_prod, &g.s.titanium_prod, &g.s.plant_prod, &g.s.energy_prod, &g.s.heat_prod}) *x = 6;
            for (Side& s : d.p) s.prod.fill(6);
            g.tags.fill(7), d.p[0].tags.fill(7);
            g.s.tr = 20, g.s.hand = 1, g.used.set(), g.used.reset(id);
            const bool hot = c.min_temp > 0 || c.min_oxygen > 0 || c.min_oceans > 0;
            g.s.temp = d.temp = hot ? std::max(c.min_temp, 0) : 0, g.s.oxygen = d.oxygen = std::max(c.min_oxygen, 0), g.s.oceans = d.oceans = std::max(c.min_oceans, 0);
            give(d, 0, c.name);
            const int move = (option ? kPlayAlt : kPlay) + id;
            if (n == "Robotic Workforce" || n == "Insulation" || !is_legal(g, move)) continue;
            // Tiles, other players and choices are where the two engines differ on purpose.
            const std::set<std::string> differ = {"Virus", "Sabotage", "Hired Raiders", "Land Claim", "Flooding", "Toll Station", "Imported Hydrogen", "Large Convoy", "Local Heat Trapping"};
            if (differ.count(n) || c.city || c.greenery || c.oceans || c.tile != TileOn::None || c.special == Special::ArtificialLake || c.special == Special::MiningArea ||
                c.special == Special::MiningRights || c.special == Special::UrbanizedArea || c.special == Special::EcologicalZone || c.special == Special::IndustrialCenter || c.special == Special::NoctisCity || c.req_greeneries || c.req_cities)
                continue;
            const auto l = list_for(d, c.name);
            CHECK(!l.empty());
            Move m = l[0];
            m.option = static_cast<uint8_t>(option);
            duel::play(d, m);
            mars::play(g, move);
            const State& s = g.s;
            const Side& p = d.p[0];
            const std::array<int, 12> want{s.money, s.steel, s.titanium, s.plants, s.energy, s.heat, s.money_prod, s.steel_prod, s.titanium_prod, s.plant_prod, s.energy_prod, s.heat_prod};
            for (int r = 0; r < 12; ++r) {
                const int have = r < 6 ? p.stock[r] : p.prod[r - 6];
                if (have != want[r]) { std::printf("%s: number %d is %d, solo %d\n", c.name, r, have, want[r]); std::exit(1); }
            }
            CHECK(p.tr == s.tr && d.temp == s.temp && d.oxygen == s.oxygen && p.card_vp == g.card_vp);
            for (int t = 0; t < kTags; ++t) CHECK(p.tags[t] == g.tags[t]);
            ++same;
        }
    }
    std::printf("same as solo: %d cards\n", same);
    CHECK(same > 130);
}
}  // namespace

int main(int argc, char** argv) {
    const int games = argc > 1 ? std::atoi(argv[1]) : 300, first = argc > 2 ? std::atoi(argv[2]) : 1000, players = argc > 3 ? std::atoi(argv[3]) : 2;  // parts can run side by side
    rules();
    if constexpr (kSeats > 2) table_rules();
    against_solo();
    for (int g = 0; g < games; ++g) random_game(first + g, g % 2, players);
    std::printf("%ld random games, %ld steps, %.1f generations, %.1f points a player, %ld shuffles, %ld stopped at the limit\n", totals.games, totals.steps,
                double(totals.generations) / totals.games, double(totals.points) / totals.players, totals.shuffles, totals.capped);
    std::printf("cards played %zu of 208, actions of %zu cards, kinds of moves %zu of 14, milestones %.1f, awards %.1f a game\n", totals.played.size(), totals.used.size(), totals.kinds.size(),
                double(totals.milestones) / totals.games, double(totals.awards) / totals.games);
    std::string never;
    for (int i = 0; i < kMaxCards; ++i) if (!totals.played.count(i)) never += std::string(never.empty() ? "" : ", ") + cards()[i].name;
    std::printf("never played: %s\n", never.c_str());
    std::puts("ok");
}
