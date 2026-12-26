// Replays saved cardless games: for the generation they finish in, the slack
// must be >= 0 after every move. Prints the slack at the start of each generation.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "../src/exact_search.hpp"
using namespace mars;

int main(int argc, char** argv) {
    int bad = 0;
    for (int f = 1; f < argc; ++f) {
        std::ifstream in(argv[f]);
        std::string line, word;
        std::getline(in, line);
        Corp corp = Corp(std::atoi(line.c_str()));
        int T = std::atoi(line.c_str() + line.find(" gen ") + 5);
        if (corp == Corp::Helion || corp == Corp::Unmi) continue;
        Need need(corp, false);
        need.build(T - 1);
        State s = new_game(corp);
        Paid paid;
        if (s.cities) { State e = s; e.cities = 0; paid.add(e, s); }
        std::printf("%-26s T%d slack by gen:", corp_name(corp), T);
        auto slack = [&] {
            return need.slack(s, T - s.generation, need.credit(s, paid.land_money, paid.land_plants, paid.ocean_money, paid.ocean_plants));
        };
        while (std::getline(in, line)) {
            if (line.rfind("  gen", 0) != 0) continue;
            std::printf(" %d", slack());
            std::istringstream moves(line.substr(line.find(':') + 1));
            while (moves >> word) {
                // name[@row,column][+row,column of the ocean at 0 C]
                std::string name = word.substr(0, word.find_first_of("@+"));
                auto spot_at = [&](char mark) {
                    int row, column;
                    size_t i = word.find(mark);
                    if (i == std::string::npos || std::sscanf(word.c_str() + i + 1, "%d,%d", &row, &column) != 2) return -1;
                    for (int j = 0; j < kSpaces; ++j)
                        if (board()[j].row + 1 == row && board()[j].x - std::abs(board()[j].row - 4) + 1 == column) return j;
                    return -1;
                };
                int a = 0, spot = spot_at('@'), sea = spot_at('+');
                while (a < int(Action::Count) && name != action_name(Action(a))) ++a;
                State next = s;
                bool found = false;
                if (a < int(Action::Count) && sea < 0) {  // the engine's own choice for a bonus ocean
                    for (int k = 0, at = -1; !found && apply(next = s, Action(a), k, &at); ++k) found = spot < 0 || at == spot;
                } else if (a < int(Action::Count)) {
                    results(s, Action(a), [&](const State& c, Move m) { if (m.spot == spot && m.sea == sea) next = c, found = true; });
                }
                if (!found) { std::printf(" ILLEGAL %s\n", word.c_str()); return 1; }
                paid.add(s, next);
                s = next;
                bad += slack() < 0;
            }
            if (!s.terraformed()) produce(s);
        }
        std::printf("  %s\n", s.terraformed() ? "finished" : "NOT FINISHED");
    }
    std::printf("%d moves with negative slack\n", bad);
    return bad > 0;
}
