// Replays a line file through the engine and prints every step as JSON, for
// tools/check_line.py and the viewer. Reads lines with cards (lines/*.txt) and
// the cardless lines of build/solve (lines/cardless/*.txt).
#include <algorithm>
#include <bit>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "../src/game/cardgame.hpp"
using namespace mars;

static void print_tiles(const char* name, Mask m) {
    std::printf(",\"%s\":[", name);
    bool first = true;
    for (int i = 0; i < kSpaces; ++i)
        if (m & bit(i)) std::printf("%s%d", first ? "" : ",", i), first = false;
    std::printf("]");
}

static void print(const Game& g, const std::string& move) {
    const State& s = g.s;
    std::printf("{\"move\":\"%s\",\"gen\":%d,\"stock\":[%d,%d,%d,%d,%d,%d],\"prod\":[%d,%d,%d,%d,%d,%d],"
                "\"temp\":%d,\"oxygen\":%d,\"oceans\":%d,\"tr\":%d,\"hand\":%d,\"vp\":%d",
                move.c_str(), s.generation, s.money, s.steel, s.titanium, s.plants, s.energy, s.heat,
                s.money_prod, s.steel_prod, s.titanium_prod, s.plant_prod, s.energy_prod, s.heat_prod,
                s.temp, s.oxygen, s.oceans, s.tr, s.hand, g.over ? score(g) : 0);
    print_tiles("ocean", s.ocean_tiles);
    print_tiles("greenery", s.greeneries);
    print_tiles("city", s.cities);
    print_tiles("special", s.special_tiles);
    print_tiles("neutral_city", s.neutral_cities);
    print_tiles("neutral_greenery", s.neutral_greeneries);
    // Tags in TagId order, and resources on cards in play.
    std::printf(",\"tags\":[");
    for (int t = 0; t < kTags; ++t) std::printf("%s%d", t ? "," : "", g.tags[t]);
    std::printf("],\"counter\":{");
    bool first = true;
    for (size_t i = 0; i < cards().size(); ++i)
        if (g.played[i] && g.counter[i])
            std::printf("%s\"%s\":%d", first ? "" : ",", cards()[i].name, g.counter[i]), first = false;
    std::printf("}}\n");
}

static int trace_cardless(std::ifstream& in, const std::string& first) {
    std::istringstream words(first);
    int c;
    words >> c;
    Game g;
    g.s = new_game(static_cast<Corp>(c));
    const auto& costs = best_neutral_layout().costs;
    std::printf("{\"corp\":\"%s\",\"cardless\":true,\"neutral_costs\":[%d,%d,%d,%d]}\n",
                corp_name(static_cast<Corp>(c)), costs[0], costs[1], costs[2], costs[3]);
    print(g, "start");
    std::string line, word;
    while (std::getline(in, line)) {
        if (line.rfind("  gen", 0) != 0) continue;
        std::istringstream moves(line.substr(line.find(':') + 1));
        while (moves >> word) {
            // "+row,column" at the end: where the ocean at 0 C goes (build/exact writes it).
            int sea_row = 0, sea_column = 0;
            if (size_t plus = word.find('+'); plus != std::string::npos) {
                std::sscanf(word.c_str() + plus, "+%d,%d", &sea_row, &sea_column);
                word.resize(plus);
            }
            std::string name = word.substr(0, word.find('@'));
            int row = 0, column = 0, a = 0, spot = -1;
            const State before = g.s;
            if (name != word) std::sscanf(word.c_str() + name.size(), "@%d,%d", &row, &column);
            while (a < static_cast<int>(Action::All) && name != action_name(static_cast<Action>(a))) ++a;
            if (a == static_cast<int>(Action::All)) return 1;
            bool found = false;
            for (int k = 0; !found; ++k) {  // the choice that lands on the recorded space
                State next = g.s;
                if (!apply(next, static_cast<Action>(a), k, &spot)) break;
                const Space* at = spot >= 0 ? &board()[spot] : nullptr;
                found = !row || (at && at->row + 1 == row && at->x - std::abs(at->row - 4) + 1 == column);
                if (found) g.s = next;
            }
            if (!found) {
                std::fprintf(stderr, "illegal in engine: %s\n", word.c_str());
                return 1;
            }
            if (Mask sea = g.s.ocean_tiles & ~before.ocean_tiles; sea_row && sea) {
                State& s = g.s;
                auto pay = [&](int i, int sign) {
                    const Space& p = board()[i];
                    s.ocean_tiles ^= bit(i);
                    s.plants += sign * p.plants;
                    s.hand += sign * p.cards;
                    s.money += sign * 2 * std::popcount(p.neighbours & before.ocean_tiles);
                };
                pay(std::countr_zero(sea), -1);
                Mask legal = legal_spaces(s, Tile::Ocean);
                int to = -1;
                for (int i = 0; i < kSpaces; ++i)
                    if ((legal & bit(i)) && board()[i].row + 1 == sea_row &&
                        board()[i].x - std::abs(board()[i].row - 4) + 1 == sea_column) to = i;
                if (to < 0) {
                    std::fprintf(stderr, "ocean cannot go there: %s\n", word.c_str());
                    return 1;
                }
                pay(to, 1);
            }
            print(g, name);
        }
        g.over = g.s.terraformed();
        produce(g.s);
        print(g, "pass");
    }
    return 0;
}

// Plays the moves of a saved game. False if the engine finds one illegal.
static bool run(std::ifstream& in, Game& g, bool show) {
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("gen ", 0) != 0) continue;
        size_t at = line.find(':') + 1;
        while (at < line.size()) {
            size_t end = line.find(',', at);
            if (end == std::string::npos) break;
            std::string name = line.substr(at + 1, end - at - 1);
            at = end + 1;
            auto legal = legal_moves(g);
            auto it = std::find_if(legal.begin(), legal.end(), [&](int m) { return move_name(m) == name; });
            if (it == legal.end() && name.rfind("use[", 0) == 0) {  // older lines do not mark second options
                std::string second = name.substr(0, name.size() - 1) + " (b)]";
                it = std::find_if(legal.begin(), legal.end(), [&](int m) { return move_name(m) == second; });
                if (it != legal.end()) name = second;
            }
            if (it == legal.end()) {
                std::fprintf(stderr, "illegal in engine: %s\n", name.c_str());
                return false;
            }
            play(g, *it);
            if (show) print(g, name);
        }
    }
    return true;
}

int main(int argc, char** argv) {
    std::ifstream in(argc > 1 ? argv[1] : "");
    std::string line;
    if (!std::getline(in, line)) return 1;
    if (line.rfind("corporation: ", 0) != 0) return trace_cardless(in, line);
    std::string corp = line.substr(line.find(": ") + 2);
    int c = 0;
    while (c < static_cast<int>(Corp::Count) && corp != corp_name(static_cast<Corp>(c))) ++c;
    if (c == static_cast<int>(Corp::Count)) return 1;
    // The setup cards are four that the whole game leaves unused, so it is played once unseen.
    Game g = new_card_game(static_cast<Corp>(c));
    if (!run(in, g, false)) return 1;
    std::array<int, 4> costs{}, setup = setup_cards(g);
    if (setup[0] < 0) return std::fprintf(stderr, "no four cards left for the setup\n"), 1;
    for (int p = 0; p < 4; ++p) costs[p] = cards()[setup[p]].cost;
    std::printf("{\"corp\":\"%s\",\"cardless\":false,\"neutral_costs\":[%d,%d,%d,%d],\"setup\":[\"%s\",\"%s\",\"%s\",\"%s\"],\"actions\":[",
                corp.c_str(), costs[0], costs[1], costs[2], costs[3], cards()[setup[0]].name, cards()[setup[1]].name,
                cards()[setup[2]].name, cards()[setup[3]].name);
    bool first = true;
    for (const Card& card : cards())
        if (!card.actions.empty() || card.special == Special::PowerInfrastructure)
            std::printf("%s\"%s\"", first ? "" : ",", card.name), first = false;
    std::printf("]}\n");
    g = new_card_game(static_cast<Corp>(c));
    print(g, "start");
    in.clear();
    in.seekg(0);
    return !run(in, g, true);
}
