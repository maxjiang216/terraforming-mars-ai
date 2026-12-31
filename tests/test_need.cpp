// Any real game finished in generation T must have slack >= 0 for T at every
// step. Prints the bound per corporation as well.
// Usage: test_need corp [loose] [games] [layers]
#include <cstdio>
#include <cstdlib>
#include <random>

#include "../src/search/need.hpp"
using namespace mars;

int main(int argc, char** argv) {
    Corp corp = Corp(argc > 1 ? std::atoi(argv[1]) : 1);
    bool loose = argc > 2 && std::atoi(argv[2]);
    int games = argc > 3 ? std::atoi(argv[3]) : 2000, layers = argc > 4 ? std::atoi(argv[4]) : 24;
    // UNMI's table for a later target is also valid for games that end sooner.
    Need need(corp, loose, 0, 0, layers);
    need.build(layers - 1);
    State start = new_game(corp);
    Paid first;
    if (start.cities) {  // Tharsis has placed its city
        State empty = start;
        empty.cities = 0;
        first.add(empty, start);
    }
    auto credit = [&](const State& s, const Paid& p) {
        return need.credit(s, p.land_money, p.land_plants, p.ocean_money, p.ocean_plants);
    };
    int bound = 0;
    std::printf("%-26s %s slack at start:", corp_name(corp), loose ? "loose" : "tight");
    for (int t = 10; t <= std::min(17, layers); ++t) {
        int slack = need.slack(start, t - 1, credit(start, first));
        if (slack >= 0 && !bound) bound = t;
        std::printf(" T%d:%d", t, slack);
    }
    std::printf("  => bound gen %d\n", bound);

    std::mt19937_64 rng(7);
    int finished = 0, checks = 0, bad = 0, tightest = 1 << 30;
    double early = 0;
    for (int g = 0; g < games; ++g) {
        State s = start;
        Paid paid = first;
        std::vector<std::pair<State, Paid>> seen;
        // Each game has its own taste, so that the games differ in more than noise.
        double taste[int(Action::Count)];
        for (double& x : taste) x = double(rng() % 1000 + 1) / 1000;
        taste[int(Action::City)] *= 0.05;
        taste[int(Action::PowerPlant)] *= 0.1;
        double stop = 0.15 * double(rng() % 1000) / 1000;
        while (!s.terraformed() && s.generation <= layers) {
            seen.push_back({s, paid});
            State options[80];
            double weight[80], total = 0;
            int n = 0;
            for (int a = 0; a < int(Action::Count); ++a)
                for (int k = 0; k < (places_tile(Action(a)) ? 8 : 1); ++k) {
                    options[n] = s;
                    if (!apply(options[n], Action(a), k)) break;
                    weight[n] = taste[a] / (1 + k * k);
                    total += weight[n++];
                }
            if (!n || double(rng() % 100000) / 100000 < stop) {
                produce(s);
                continue;
            }
            double x = total * double(rng() % 1000000) / 1000000;
            int i = 0;
            while (i + 1 < n && (x -= weight[i]) >= 0) ++i;
            paid.add(s, options[i]);
            s = options[i];
        }
        if (!s.terraformed()) continue;
        ++finished;
        early += s.generation;
        for (auto& [at, p] : seen) {
            // Power plants bought this generation do not heat yet; the table is
            // generous about that, so every step can be checked.
            if (!need.covers(at)) continue;
            int slack = need.slack(at, s.generation - at.generation, credit(at, p));
            ++checks;
            tightest = std::min(tightest, slack);
            if (slack < 0 && bad++ < 3)
                std::printf("  BAD slack %d: game %d finishes gen %d, at gen %d temp %d ox %d oc %d money %d plants %d heat %d\n",
                            slack, g, s.generation, at.generation, at.temp, at.oxygen, at.oceans, at.money, at.plants, at.heat);
        }
    }
    std::printf("  %d of %d random games finished (mean gen %.1f), %d positions checked, %d bad, least slack %d\n", finished,
                games, finished ? early / finished : 0, checks, bad, tightest);
    return bad > 0;
}
