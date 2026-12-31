// Random games on real deals, with every move checked against a plain account of the cards.
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>

#include "../src/game/deal.hpp"

using namespace mars;

#define CHECK(x) do { if (!(x)) { std::printf("FAIL seed %d line %d: %s (after %s)\n", seed, __LINE__, #x, last.c_str()); std::exit(1); } } while (0)

int main(int argc, char** argv) {
    const int games = argc > 1 ? std::atoi(argv[1]) : 3000, first = argc > 2 ? std::atoi(argv[2]) : 0;
    long placed = 0;
    long moves_made = 0, reveals = 0, discards = 0, looks = 0, searches = 0, choices = 0;
    for (int seed = first; seed < first + games; ++seed) {
        std::string last = "start";
        std::mt19937 rng(seed);
        const Setup setup = shuffle_setup(seed);
        CHECK(setup.corps[0] != setup.corps[1]);
        CardSet all;
        for (uint8_t c : setup.deck) all.set(c);
        CHECK(all.all());
        Deal d = new_deal(setup, setup.corps[seed % 2]);
        CardSet gone;  // sold, played or passed over
        bool searching = false;
        std::vector<int> moves;
        while (d.phase != Phase::Over) {
            const State& s = d.g.s;
            CHECK(s.money >= 0 && s.steel >= 0 && s.titanium >= 0 && s.plants >= 0 && s.energy >= 0 && s.heat >= 0);
            CHECK(s.hand == d.hand.count());
            CHECK((d.hand & d.g.played).none() && (d.hand & gone).none() && (d.hand & d.offer).none());
            // Every card held or in play came off the deck.
            CardSet turned;
            for (int i = 4; i < d.top; ++i) turned.set(setup.deck[i]);
            CHECK(d.seen == turned);
            CHECK(((d.hand | d.g.played | d.offer | gone) == turned));
            if (rng() % 40 == 0) d.g.s.money += 60;
            if (d.phase == Phase::Reveal) {
                searching = d.search;
                const int due = d.draw + d.look + d.search, before = d.top;
                looks += d.look && d.look < 4;
                reveal(d, setup.deck);
                CHECK(d.top == before + due);
                if (searching) gone.set(setup.deck[before]), ++searches;
                ++reveals, last = "reveal";
            } else if (d.phase == Phase::Choose) {
                CardSet take;
                for (int i = 0, left = most_choices(d); i < kMaxCards; ++i)
                    if (d.offer[i] && left && rng() % 2) take.set(i), --left;
                gone |= d.offer & ~take;
                const int cost = d.price * static_cast<int>(take.count()), had = s.money + (s.corp == Corp::Helion ? s.heat : 0);
                const bool plain = d.first_actions == 0;
                choose(d, take);
                if (plain) CHECK(d.g.s.money + (s.corp == Corp::Helion ? d.g.s.heat : 0) == had - cost);
                last = "choose";
            } else {
                constexpr int kSpots[] = {0, 3, 4, 9};
                deal_moves(d, moves, kSpots[seed % 4]);  // with other spaces for tiles in most games
                CHECK(!moves.empty() && moves[0] == kPass);
                const int chosen = moves[rng() % 8 ? rng() % moves.size() : 0], space = space_of(chosen), m = without_space(chosen);
                const State was = s;
                discards += d.phase == Phase::Discard;
                const CardSet held = d.hand;
                const int gen = d.generation();
                last = deal_move_name(chosen);
                if (space >= 0) {
                    CHECK(deal_legal(d, chosen) && with_space(m, space) == chosen);
                    Deal plain = d;
                    deal_play(plain, m);
                    const State& p = plain.g.s;
                    CHECK(!((p.ocean_tiles | p.greeneries | p.cities | p.special_tiles) & ~(was.ocean_tiles | was.greeneries | was.cities | was.special_tiles) & bit(space)) ||
                          std::popcount(p.ocean_tiles) > std::popcount(was.ocean_tiles) + 1);
                }
                const bool act = d.phase == Phase::Act;
                deal_play(d, chosen);
                if (space >= 0) {
                    const Mask before = was.ocean_tiles | was.greeneries | was.cities | was.special_tiles | was.neutral_cities | was.neutral_greeneries;
                    CHECK(!(before & bit(space)));
                    CHECK((s.ocean_tiles | s.greeneries | s.cities | s.special_tiles) & bit(space));
                    CHECK(!placing.active);
                    ++placed;
                }
                gone |= held & ~d.hand & ~d.g.played;
                const bool chooses = m < kPass;
                choices += chooses;
                const bool uses_card = m >= kSell || (m >= kPlay && m < kUse) || (chooses && last.rfind("use", 0) != 0);
                CHECK(held.count() - d.hand.count() == uses_card);
                CHECK(d.generation() == gen + (act && m == kPass));
                CHECK((d.phase == Phase::Over) == (d.generation() == 15));
                ++moves_made;
            }
        }
    }
    {  // Points and extra microbes on hand-made positions.
        const int seed = -1;
        const std::string last = "hand-made";
        auto id = [](const char* name) { for (int i = 0; i < kMaxCards; ++i) if (std::string(cards()[i].name) == name) return i; std::abort(); };
        Deal d = new_deal(shuffle_setup(1), Corp::CrediCor);
        reveal(d, shuffle_setup(1).deck);
        choose(d, {});
        const int plain = deal_vp(d);
        CHECK(plain == 14);
        auto give = [&](const char* name) { d.hand.set(id(name)); d.g.used = ~d.hand; d.g.s.hand = d.hand.count(); d.g.s.money = 200; };
        give("Regolith Eaters"), deal_play(d, kPlay + id("Regolith Eaters"));
// Plays or uses the one move with this name.
        auto named = [&](const std::string& name) {
            std::vector<int> all;
            deal_moves(d, all);
            int found = 0, move = 0;
            for (int m : all) if (deal_move_name(m) == name) ++found, move = m;
            if (found != 1) { std::printf("FAIL: %d moves named %s\n", found, name.c_str()); std::exit(1); }
            deal_play(d, move);
        };
        give("Imported Nitrogen"), named("[Imported Nitrogen: 3 microbes on Regolith Eaters]");
        CHECK(d.g.counter[id("Regolith Eaters")] == 3 && deal_vp(d) == plain + 1);
        give("Io Mining Industries"), deal_play(d, kPlay + id("Io Mining Industries"));
        give("Water Import From Europa"), deal_play(d, kPlay + id("Water Import From Europa"));
        CHECK(deal_vp(d) == plain + 1 + 4);  // two cards, two Jovian tags
        give("Physics Complex"), deal_play(d, kPlay + id("Physics Complex"));
        d.g.counter[id("Physics Complex")] = 2;
        give("CEO's Favorite Project"), named("[CEO's Favorite Project: 1 resource on Regolith Eaters]");
        CHECK(d.g.counter[id("Regolith Eaters")] == 4);
        CHECK(deal_vp(d) == plain + 1 + 4 + 4);
        give("Immigration Shuttles"), deal_play(d, kPlay + id("Immigration Shuttles"));
        CHECK(deal_vp(d) == plain + 9);  // two neutral cities
        give("Ganymede Colony"), deal_play(d, kPlay + id("Ganymede Colony"));
        CHECK(deal_vp(d) == plain + 9 + 2 + 3 + 1);  // Jovian tags 3, third city
        const int plants = d.g.s.plants;
        const Deal at = d;
        give("Imported Hydrogen"), named("[Imported Hydrogen: 3 microbes on Regolith Eaters]");
        CHECK(d.g.counter[id("Regolith Eaters")] == 7);
        const int after = d.g.s.plants;  // the ocean may bring plants
        d = at;
        give("Imported Hydrogen"), named("[Imported Hydrogen]");
        CHECK(d.g.counter[id("Regolith Eaters")] == 4 && d.g.s.plants == after + 3 && after >= plants);
        {  // Hired Raiders: 2 steel or 3 M€, for 1 M€.
            give("Hired Raiders");
            const int raiders = id("Hired Raiders"), steel = d.g.s.steel, money = d.g.s.money;
            Deal other = d;
            CHECK(deal_legal(d, kPlay + raiders) && deal_legal(d, kPlayAlt + raiders));
            deal_play(d, kPlay + raiders), deal_play(other, kPlayAlt + raiders);
            CHECK(d.g.s.steel == steel + 2 && d.g.s.money == money - 1);
            CHECK(other.g.s.steel == steel && other.g.s.money == money + 2);
        }
    }
    std::printf("ok: %d games, %ld moves, %ld reveals, %ld small looks, %ld university choices, %ld searches, %ld choices of target, %ld of space\n", games, moves_made, reveals, looks, discards, searches, choices, placed);
}
