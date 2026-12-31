// Plays every tile-placing card from random positions and checks the space used
// against the rule on the card, and that exactly that tile was placed.
#include <bit>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <string>

#include "../src/game/cardgame.hpp"
using namespace mars;

static Mask around(int i) { return board()[i].neighbours; }
struct Rule { char kind; std::function<bool(const State&, int)> fits; };  // o ocean, g greenery, c city, s special

int main() {
    auto land = [](const State&, int i) { return !board()[i].ocean_area && !board()[i].noctis; };
    auto sea = [](const State&, int i) { return board()[i].ocean_area; };
    auto cities = [](const State& s) { return s.cities | s.neutral_cities; };
    auto all = [=](const State& s) { return cities(s) | s.greeneries | s.neutral_greeneries | s.ocean_tiles | s.special_tiles; };
    auto own = [](const State& s) { return s.cities | s.greeneries | s.special_tiles; };
    auto city = [=](const State& s, int i) { return land(s, i) && !(around(i) & cities(s)); };
    auto green = [=](const State& s, int i) {
        if (!land(s, i)) return false;
        if (around(i) & own(s)) return true;
        for (int j = 0; j < kSpaces; ++j)  // only if nothing next to an own tile is free
            if (land(s, j) && !(all(s) & bit(j)) && (around(j) & own(s))) return false;
        return true;
    };
    auto metal = [=](const State& s, int i) { return land(s, i) && (board()[i].steel || board()[i].titanium); };
    std::map<std::string, Rule> rules = {
        {"Artificial Lake", {'o', land}}, {"Capital", {'c', city}}, {"Commercial District", {'s', land}},
        {"Ecological Zone", {'s', [=](const State& s, int i) { return land(s, i) && (around(i) & (s.greeneries | s.neutral_greeneries)); }}},
        {"Industrial Center", {'s', [=](const State& s, int i) { return land(s, i) && (around(i) & cities(s)); }}},
        {"Lava Flows", {'s', [](const State&, int i) { return board()[i].volcanic; }}},
        {"Mangrove", {'g', sea}}, {"Protected Valley", {'g', sea}}, {"Mohole Area", {'s', sea}},
        {"Mining Rights", {'s', metal}},
        {"Mining Area", {'s', [=](const State& s, int i) { return metal(s, i) && (around(i) & own(s)); }}},
        {"Natural Preserve", {'s', [=](const State& s, int i) { return land(s, i) && !(around(i) & all(s)); }}},
        {"Research Outpost", {'c', [=](const State& s, int i) { return land(s, i) && !(around(i) & all(s)); }}},
        {"Noctis City", {'c', [](const State&, int i) { return board()[i].noctis; }}},
        {"Nuclear Zone", {'s', land}}, {"Restricted Area", {'s', land}},
        {"Urbanized Area", {'c', [=](const State& s, int i) { return land(s, i) && std::popcount(around(i) & cities(s)) >= 2; }}},
        {"Plantation", {'g', green}},
        {"Ganymede Colony", {'-', nullptr}}, {"Phobos Space Haven", {'-', nullptr}}};
    for (const char* name : {"Corporate Stronghold", "Cupola City", "Domed Crater", "Immigrant City", "Open City", "Underground City"})
        rules[name] = {'c', city};
    struct Tally { int played = 0, none = 0, wrong = 0, extra = 0, skipped = 0, oxygen = 0; };
    std::map<std::string, Tally> tally;
    std::string unlisted;
    for (size_t id = 0; id < cards().size(); ++id) {
        const Card& c = cards()[id];
        bool places = c.greenery || c.city || c.is_city || c.tile != TileOn::None;
        if (places && !rules.count(c.name)) unlisted += std::string(" ") + c.name;
    }
    for (unsigned seed = 0; seed < 400; ++seed) {
        std::mt19937 rng(seed);
        Game g = new_card_game(static_cast<Corp>(rng() % static_cast<int>(Corp::Count)));
        for (int step = 0; step < 1500 && !g.over; ++step) {
            if (!g.research) {
                g.s.money = std::max<int>(g.s.money, 60);
                if (g.s.energy_prod < 2) g.s.energy_prod = 2;
                if (!g.s.hand) g.s.hand = 3;
            }
            auto moves = legal_moves(g);
            for (int m : moves) {
                if (m < kPlay || m >= kPlayAlt) continue;
                const Card& c = cards()[m - kPlay];
                auto rule = rules.find(c.name);
                if (rule == rules.end() || rng() % 4) continue;
                Game after = g;
                play(after, m);
                const State &a = after.s, &b = g.s;
                std::pair<char, Mask> fresh[] = {{'o', a.ocean_tiles & ~b.ocean_tiles}, {'g', a.greeneries & ~b.greeneries},
                                                 {'c', a.cities & ~b.cities}, {'s', a.special_tiles & ~b.special_tiles}};
                Tally& t = tally[c.name];
                ++t.played;
                bool possible = false, placed = false;
                for (int i = 0; rule->second.fits && i < kSpaces; ++i) possible |= !(all(b) & bit(i)) && rule->second.fits(b, i);
                if (rule->second.kind == 'o' && b.oceans >= kMaxOceans) possible = false;
                for (auto [kind, mask] : fresh)
                    for (; mask; mask &= mask - 1) {
                        int i = std::countr_zero(mask);
                        if (kind != rule->second.kind) {
                            // Reaching 0 C or 8% oxygen may bring an ordinary ocean.
                            if (!(kind == 'o' && board()[i].ocean_area && a.temp > b.temp)) ++t.extra;
                        } else if (placed) ++t.extra;
                        else placed = true, t.wrong += (all(b) & bit(i)) || !rule->second.fits(b, i);
                    }
                t.none += !placed && rule->second.fits;
                t.skipped += possible && !placed;
                if (rule->second.kind == 'g' && placed && b.oxygen < kMaxOxygen) t.oxygen += a.oxygen != b.oxygen + 1;
            }
            int move = moves[rng() % moves.size()];
            if (move == kPass && moves.size() > 1 && rng() % 4) move = moves[1 + rng() % (moves.size() - 1)];
            play(g, move);
        }
    }
    int bad = 0;
    std::printf("%-22s %8s %9s %6s %6s %8s %7s\n", "card", "played", "no space", "wrong", "extra", "skipped", "oxygen");
    for (auto& [name, rule] : rules) {
        const Tally& t = tally[name];
        bool fail = t.wrong || t.extra || t.skipped || t.oxygen || !t.played;
        bad += fail;
        std::printf("%-22s %8d %9d %6d %6d %8d %7d %s\n", name.c_str(), t.played, t.none, t.wrong, t.extra, t.skipped, t.oxygen, fail ? "<-- CHECK" : "ok");
    }
    std::printf("tile cards without a rule here:%s\n", unlisted.empty() ? " none" : unlisted.c_str());
    return bad || !unlisted.empty();
}
