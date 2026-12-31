// Finds the best order of the same moves within each generation of a line.
// Usage: polish in.txt out.txt
//
// Exact over orders up to a cap: for every sub-multiset of a generation's moves
// it keeps the positions no other one beats (at_least), at most kFront of them.
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "../src/game/cardgame.hpp"
using namespace mars;

constexpr size_t kFront = 6;
struct Node { Game g; std::vector<int> moves; };

static double worth(const Game& g) {
    const State& s = g.s;
    return s.money + 2 * s.steel + 3 * s.titanium + 2.5 * s.plants + 1.5 * (s.heat + s.energy) + 3 * s.hand +
           5 * (s.tr + s.money_prod) + 12 * s.plant_prod + 7 * s.heat_prod;
}
static void add(std::vector<Node>& front, Node n) {
    for (const Node& f : front)
        if (at_least(f.g, n.g)) return;
    std::erase_if(front, [&](const Node& f) { return at_least(n.g, f.g); });
    front.push_back(std::move(n));
    if (front.size() > kFront)
        front.erase(std::min_element(front.begin(), front.end(),
                                     [](const Node& a, const Node& b) { return worth(a.g) < worth(b.g); }));
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    std::ifstream in(argv[1]);
    std::string line, corp;
    std::getline(in, line);
    corp = line.substr(line.find(": ") + 2);
    int c = 0;
    while (c < static_cast<int>(Corp::Count) && corp != corp_name(static_cast<Corp>(c))) ++c;
    if (c == static_cast<int>(Corp::Count)) return 1;
    std::map<std::string, int> ids;
    for (int m = kMoves - 1; m >= 0; --m) {
        int id = m < kPlay ? 0 : m < kUse ? (m - kPlay) % kMaxCards : (m - kUse) / 2;
        // Older lines do not mark second options of actions; they then replay wrongly and are rejected.
        if (id < static_cast<int>(cards().size())) ids[move_name(m)] = m;
    }
    std::vector<std::vector<int>> gens;
    while (std::getline(in, line)) {
        if (line.rfind("gen ", 0) != 0) continue;
        gens.emplace_back();
        size_t at = line.find(':') + 1, end;
        while ((end = line.find(',', at)) != std::string::npos) {
            gens.back().push_back(ids.at(line.substr(at + 1, end - at - 1)));
            at = end + 1;
        }
    }
    Game old = new_card_game(static_cast<Corp>(c));
    for (auto& gen : gens)
        for (int m : gen) {
            if (!is_legal(old, m)) { std::printf("%s: does not replay\n", argv[1]); return 1; }
            play(old, m);
        }
    std::vector<Node> front = {{new_card_game(static_cast<Corp>(c)), {}}};
    for (auto& gen : gens) {
        size_t research = std::find(gen.begin(), gen.end(), kPass) - gen.begin() + 1;
        std::map<int, int> count;
        for (size_t i = research; i + 1 < gen.size(); ++i) ++count[gen[i]];
        std::vector<std::pair<int, int>> kinds(count.begin(), count.end());
        std::vector<Node> begin;
        for (Node n : front) {
            bool ok = true;
            for (size_t i = 0; ok && i < research; ++i)
                if ((ok = is_legal(n.g, gen[i]))) play(n.g, gen[i]), n.moves.push_back(gen[i]);
            if (ok) add(begin, std::move(n));
        }
        std::map<std::vector<int>, std::vector<Node>> layer;
        layer[std::vector<int>(kinds.size(), 0)] = std::move(begin);
        for (size_t step = research; step + 1 < gen.size(); ++step) {
            std::map<std::vector<int>, std::vector<Node>> next;
            for (auto& [done, nodes] : layer)
                for (const Node& n : nodes)
                    for (size_t k = 0; k < kinds.size(); ++k) {
                        if (done[k] == kinds[k].second || !is_legal(n.g, kinds[k].first)) continue;
                        Node child = n;
                        play(child.g, kinds[k].first);
                        child.moves.push_back(kinds[k].first);
                        auto key = done;
                        ++key[k];
                        add(next[key], std::move(child));
                    }
            layer = std::move(next);
        }
        front.clear();
        for (auto& [done, nodes] : layer)
            for (Node& n : nodes) {
                play(n.g, kPass);
                n.moves.push_back(kPass);
                add(front, std::move(n));
            }
    }
    const Node* best = nullptr;
    for (const Node& n : front)
        if (n.g.won() && (!best || std::pair(score(n.g), n.g.s.money) > std::pair(score(best->g), best->g.s.money)))
            best = &n;
    if (!best || std::pair(score(best->g), best->g.s.money) < std::pair(score(old), old.s.money)) {
        std::printf("%s: no better order found\n", argv[1]);
        return 1;
    }
    std::ofstream out(argv[2]);
    out << "corporation: " << corp << "\ngen 1:";
    Game g = new_card_game(static_cast<Corp>(c));
    for (int m : best->moves) {
        bool ends = m == kPass && !g.research;
        out << " " << move_name(m) << ",";
        play(g, m);
        if (ends && !g.over) out << "\ngen " << int(g.s.generation) << ":";
    }
    out << "\nterraformed in generation " << g.s.generation - 1 << ", VP " << score(g) << "\n";
    std::printf("%-32s gen %d  VP %d -> %d  money after last production %d -> %d  %s\n", corp.c_str(),
                g.s.generation - 1, score(old), score(g), old.s.money, g.s.money, argv[1]);
}
