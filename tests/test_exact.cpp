// The pruned, dominance-thinned search against brute force on short endgames:
// can this position terraform within `left` more production phases?
// Usage: test_exact corp seed [seconds]
#include <random>
#include <unordered_set>

#include "../src/search/exact_search.hpp"

int main(int argc, char** argv) {
    Corp corp = Corp(std::atoi(argv[1]));
    std::mt19937_64 rng(std::atoi(argv[2]));
    double seconds = argc > 3 ? std::atof(argv[3]) : 25;
    auto begin = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(); };
    Need need(corp, false);
    need.build(3);
    Set seen;
    // Plain search over engine actions in any order, no rules of ours but one:
    // cards are sold at once.
    size_t budget = 0;
    std::unordered_set<uint64_t> visited;
    auto brute = [&](auto&& self, State s, int left) -> int {
        sell(s);
        if (s.terraformed()) return 1;
        if (!visited.insert(mix(full_hash(s), left)).second) return 0;
        if (++budget > 400000 || elapsed() > seconds) return -1;
        for (int a = 0; a < int(Action::SellCard); ++a) {
            int got = 0;
            results(s, Action(a), [&](const State& c, Move) { if (!got) got = self(self, c, left); });
            if (got) return got;
        }
        if (!left) return 0;
        produce(s);
        return self(self, s, left - 1);
    };
    int cases = 0, yes = 0, wrong = 0, given_up = 0, rejected = 0;
    while (elapsed() < seconds) {
        // A random position with few steps left, made by real play with free money.
        State s = new_game(corp);
        Paid paid;
        if (s.cities) { State e = s; e.cities = 0; paid.add(e, s); }
        int want = 1 + rng() % 6;
        while (!s.terraformed() && s.steps_left() > want) {
            s.money = 100;
            s.heat = 0;
            State before = s;
            Action a = Action(std::array{1, 1, 1, 2, 3, 3, 4}[rng() % 7]);
            if (a == Action::City && (rng() % 3 || std::popcount(s.cities) > 3)) continue;
            if (!apply(s, a, rng() % 5)) continue;
            paid.add(before, s);
        }
        if (s.terraformed()) continue;
        s.plants = rng() % 12;
        s.heat = rng() % (corp == Corp::Helion ? 40 : 12);  // heat is money for Helion
        s.energy = s.energy_prod = s.energy_prod + rng() % 3;
        s.money = rng() % (corp == Corp::Helion ? 30 : 60);
        if (corp == Corp::Helion && rng() % 2) s.temp = kTempSteps;  // heat still pays with the temperature full
        s.hand = 0;
        int left = rng() % 3;
        s.generation = uint8_t(14 - left);
        s.unmi_used = false;
        visited.clear();
        budget = 0;
        int truth = brute(brute, s, left);
        if (truth < 0) { ++given_up; continue; }
        // The real search, layer by layer without thinning across parents.
        Searcher search{need, left + s.generation, 0};
        if (need.slack(s, left, search.credit(s, paid)) < 0) ++rejected;
        search.budget = 2000000;  // reaching it counts as too big, not as an answer
        bool win = false, late = false;
        std::vector<Item> layer = {{s, paid, -1, 0}};
        for (int g = 0; g <= left && !win; ++g) {
            std::vector<Item> next;
            for (const Item& x : layer) {
                if (win || late) break;
                search.expand(x.s, x.paid, seen, nullptr,
                              [&](const State& n, const Paid& p) { next.push_back({n, p, 0, 0}); return late = elapsed() > seconds; },
                              [&](const State&) { return win = true; }),
                    late |= seen.n >= search.budget;
            }
            thin(next);
            layer = std::move(next);
        }
        if (late && !win) { ++given_up; continue; }
        ++cases;
        yes += truth;
        if (win != (truth == 1) && wrong++ < 3)
            std::printf("  WRONG: truth %d, search %d; left %d temp %d ox %d oc %d money %d plants %d heat %d power %d\n", truth, win,
                        left, s.temp, s.oxygen, s.oceans, s.money, s.plants, s.heat, s.energy_prod);
    }
    std::printf("%-20s seed %s: %d endgames, %d possible, %d wrong, %d rejected at once by the table, %d too big for brute force\n",
                corp_name(corp), argv[2], cases, yes, wrong, rejected, given_up);
    return wrong > 0;
}
