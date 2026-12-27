// Robinson Industries: which schedule of raises leaves the most slack for
// terraforming in generation T? The table (need.hpp) is generous, so if every
// schedule has negative slack, T is impossible.
//
// Schedules obey a rule no stricter than the real one. Steel, titanium and
// plant production rise only by the action, so they tell the lowest production:
//   plants from P needs steel and titanium at P: 2 P raises of 'd';
//   money raised M times, or heat and energy H times in all, needs plants, steel
//   and titanium at M or H / 2.
// Usage: raises T seconds workers [power cap] [city cap] [schedule...]
//   seconds 0 and no schedule: the best slack over all schedules, by one table
//   with schedules: prints their slack; without: local search from random ones.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>

#include "need.hpp"
using namespace mars;

static bool fits(const std::string& plan) {
    int p = 0, m = 0, h = 0, d = 0;
    for (char c : plan) {
        int low = std::min(p, d / 2);
        if (c == 'p' && p++ > d / 2) return false;
        if (c == 'm' && m++ > low) return false;
        if (c == 'h' && h++ >= 2 * (low + 1)) return false;
        if (c == 'd' && d++ >= 2 * (p + 1)) return false;
    }
    return true;
}

int main(int argc, char** argv) {
    auto arg = [&](int i, int d) { return argc > i ? std::atoi(argv[i]) : d; };
    const int T = arg(1, 14), seconds = arg(2, 50), workers = arg(3, 6), power = arg(4, 9), cities = arg(5, 3);
    auto begin = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(); };
    if (!seconds && argc <= 6) {
        Need need(Corp::RobinsonIndustries, false, power, cities, T);
        need.threads = workers;
        int slack = need.best_schedule_slack();
        std::printf("T%d: slack %d for the best schedule of all, caps %d power plants, %d cities, %.0f s\n", T, slack, power, cities, elapsed());
        return 0;
    }
    std::map<std::string, int> known;
    std::mutex lock;
    auto slack = [&](const std::string& plan) {
        {
            std::lock_guard hold(lock);
            if (auto it = known.find(plan); it != known.end()) return it->second;
        }
        Need need(Corp::RobinsonIndustries, false, power, cities, T);
        need.threads = 1;
        need.raises = plan;
        need.keep_layers = false;
        need.build(T - 1);
        int got = need.slack(new_game(Corp::RobinsonIndustries), T - 1, {});
        std::lock_guard hold(lock);
        known[plan] = got;
        return got;
    };
    std::atomic<int> at{6};
    std::vector<std::thread> crew;
    for (int w = 0; w < workers; ++w)
        crew.emplace_back([&, w] {
            if (argc > 6) {
                for (int i; (i = at++) < argc;) std::printf("%s %s slack %d\n", argv[i], fits(argv[i]) ? "" : "(breaks the rule)", slack(argv[i]));
                return;
            }
            std::mt19937 rng(w + 1);
            auto change = [&](std::string plan) {
                for (;;) {
                    std::string next = plan;
                    int i = rng() % (T - 1), j = rng() % (T - 1);
                    if (rng() % 2) std::swap(next[i], next[j]);
                    else next[i] = "pmhd-"[rng() % 5];
                    if (next != plan && fits(next)) return next;
                }
            };
            std::string best = "hhpmddhhpmddh";
            best.resize(T - 1, '-');
            for (int k = 0; k < 4 * w; ++k) best = change(best);  // a different start each
            int value = slack(best);
            while (elapsed() < seconds) {
                std::string next = change(best);
                if (int v = slack(next); v >= value) best = next, value = v;
            }
        });
    for (auto& t : crew) t.join();
    if (argc > 6) return 0;
    std::vector<std::pair<int, std::string>> order;
    for (auto& [plan, v] : known) order.push_back({v, plan});
    std::sort(order.rbegin(), order.rend());
    std::printf("T%d: %zu schedules in %.0f s\n", T, order.size(), elapsed());
    for (size_t i = 0; i < order.size() && i < 12; ++i) std::printf("  %4d %s\n", order[i].first, order[i].second.c_str());
}
