#pragma once
// Forward search for a cardless game that terraforms in generation T, pruned by
// the backward DP (need.hpp) and by dominance. All spaces are tried, also for
// the ocean at 0 C. If no layer is cut to the width, finding nothing is a proof
// (with "all layouts", for every neutral setup).
// Usage: exact corp T [width] [threads] [alpha] [seconds] [layouts] [out file] [spaces]
//   layouts: 0 the usual one, 1 every one, 2 a board without neutral tiles that
//   allows whatever some setup allows (a proof covers all; a win may not be real)
//   alpha: how much of the uncollected tile credit counts against a position
//   when a layer must be cut (0 = rank by slack alone).
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>

#include "need.hpp"
using namespace mars;

namespace {

struct Item {
    State s;
    Paid paid;
    int parent = -1;
    float rank = 0;
};
struct Move { int action, spot, sea; };

uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ULL;
    return h ^ (h >> 31);
}
uint64_t board_hash(const State& s) {
    return mix(mix(mix(mix(mix(mix(1, s.ocean_tiles), s.greeneries), s.cities), s.neutral_cities), s.neutral_greeneries), s.temp);
}
uint64_t full_hash(const State& s) {
    return mix(mix(board_hash(s), uint64_t(uint16_t(s.money)) | uint64_t(uint16_t(s.plants)) << 16 |
                                      uint64_t(uint16_t(s.heat)) << 32 | uint64_t(s.energy_prod) << 48),
               uint64_t(uint16_t(s.energy)) | uint64_t(s.tr) << 16 | uint64_t(s.tr_raised) << 24 | uint64_t(s.unmi_used) << 25);
}

struct Set {  // of hashes; a clash (about 1 in 1e19 per pair) is ignored
    std::vector<uint64_t> t = std::vector<uint64_t>(1 << 12);
    size_t n = 0;
    void clear() {
        if (t.size() > 1 << 16) t.assign(1 << 12, 0);
        else std::fill(t.begin(), t.end(), 0);
        n = 0;
    }
    bool insert(uint64_t h) {
        h |= !h;
        if (2 * n >= t.size()) {
            std::vector<uint64_t> old(t.size() * 4);
            old.swap(t);
            n = 0;
            for (uint64_t x : old) if (x) insert(x);
        }
        size_t i = h & (t.size() - 1);
        for (; t[i]; i = (i + 1) & (t.size() - 1)) if (t[i] == h) return false;
        t[i] = h;
        ++n;
        return true;
    }
};

void sell(State& s) { s.money += s.hand; s.hand = 0; }

// Set for searches on a board without neutral tiles that must cover every
// neutral setup: a greenery may also go anywhere if four neutral tiles could
// have blocked all spaces beside our own tiles.
inline bool g_any_layout = false;

// If not 0, only this many ranked spaces are tried per tile, and no greenery is
// bought once oxygen is full: for finding wins, not for proofs.
inline int g_spaces = 0;

template <class F>
void results_here(const State& s, Action a, F&& f);

// All results of one action, with every choice of spaces.
template <class F>
void results(const State& s, Action a, F&& f) {
    results_here(s, a, f);
    if (!g_any_layout || (a != Action::Greenery && a != Action::ConvertPlants)) return;
    Mask own = s.greeneries | s.cities, near = legal_spaces(s, Tile::Greenery);
    if (!own || std::popcount(near) > 4) return;
    State free = s;  // our tiles pass as neutral, so nothing is "beside our own"
    free.greeneries = free.cities = 0;
    free.neutral_greeneries |= s.greeneries;
    free.neutral_cities |= s.cities;
    results_here(free, a, [&](State c, Move m) {
        if (near & c.greeneries) return;  // already tried
        c.greeneries |= s.greeneries;
        c.cities = s.cities;
        c.neutral_greeneries = s.neutral_greeneries;
        c.neutral_cities = s.neutral_cities;
        f(c, m);
    });
}

template <class F>
void results_here(const State& s, Action a, F&& f) {
    int count = 1;
    if (places_tile(a))
        count = std::popcount(legal_spaces(s, a == Action::Aquifer ? Tile::Ocean : a == Action::City ? Tile::City : Tile::Greenery));
    if (g_spaces) {
        count = std::min(count, g_spaces);
        if (a == Action::Greenery && s.oxygen == kMaxOxygen) return;
    }
    for (int k = 0; k < count; ++k) {
        State c = s;
        int spot = -1;
        if (!apply(c, a, k, &spot)) return;
        Mask sea = a == Action::Aquifer ? 0 : c.ocean_tiles & ~s.ocean_tiles;
        if (!sea) {
            f(c, Move{int(a), spot, -1});
            continue;
        }
        // The ocean at 0 C: take it back and try each space.
        State bare = c;
        const Space& p = board()[std::countr_zero(sea)];
        bare.ocean_tiles &= ~sea;
        bare.plants -= p.plants;
        bare.money -= 2 * std::popcount(p.neighbours & s.ocean_tiles);
        bare.hand -= p.cards;
        int tried = 0;
        for (Mask m = legal_spaces(bare, Tile::Ocean); m; m &= m - 1) {
            if (g_spaces && tried == g_spaces) break;
            int i = g_spaces ? ranked_space(bare, Tile::Ocean, tried++) : std::countr_zero(m);
            State d = bare;
            d.ocean_tiles |= bit(i);
            d.plants += board()[i].plants;
            d.money += 2 * std::popcount(board()[i].neighbours & s.ocean_tiles);
            d.hand += board()[i].cards;
            f(d, Move{int(a), spot, i});
        }
    }
}

// Every different neutral setup that four real cards can give.
std::vector<NeutralLayout> layouts() {
    // Cards at each cost, as in board.cpp.
    constexpr int cards[] = {1, 8, 3, 7, 11, 7, 16, 8, 13, 13, 13, 16, 16, 14, 5, 7, 7, 3, 8, 0, 3, 2, 0, 6, 3, 3, 2, 2, 1, 0, 1, 3, 1, 1, 0, 1, 2, 0, 0, 0, 0, 1};
    constexpr int n = sizeof cards / sizeof *cards;
    std::vector<NeutralLayout> out;
    Set seen;
    std::array<int, 4> c{};
    for (c[0] = 0; c[0] < n; ++c[0]) for (c[1] = 0; c[1] < n; ++c[1])
    for (c[2] = 0; c[2] < n; ++c[2]) for (c[3] = 0; c[3] < n; ++c[3]) {
        bool ok = true;
        for (int x : c) ok &= std::count(c.begin(), c.end(), x) <= cards[x];
        if (!ok) continue;
        NeutralLayout l = place_neutrals(c);
        if (seen.insert(mix(mix(1, l.cities), l.greeneries))) out.push_back(l);
    }
    return out;
}

struct Searcher {
    const Need& need;
    int T;
    double alpha;
    bool prune = true;
    int early = 0;  // for ranking only
    // Quick mode: rank below which a position would be cut from the layer anyway.
    const std::atomic<float>* floor = nullptr;
    size_t budget = 0;  // quick mode: most positions looked at per expansion, 0 for all

    Credit credit(const State& s, const Paid& p) const {
        return need.credit(s, p.land_money, p.land_plants, p.ocean_money, p.ocean_plants);
    }
    float rank(const State& s, const Paid& p) const {
        Credit c = credit(s, p);
        if (!need.covers(s)) return -1e6f;  // no table entry, so its slack means nothing
        int left = T - s.generation;
        // Slack for finishing `early` generations sooner: slack for the target
        // itself also grows by hoarding money that comes too late to help.
        return float(need.slack(s, std::max(left - early, 0), c) - alpha * (c.money + 2.5 * c.plants));
    }
    // Every position worth keeping at the end of this generation; f(state after
    // production, paid) and win(state) are called, moves on `path` lead there.
    template <class F, class W>
    void expand(const State& root, const Paid& paid, Set& seen, std::vector<Move>* path, F&& f, W&& win) const {
        seen.clear();
        State s = root;
        sell(s);
        visit(s, paid, false, seen, path, f, win);
    }
    template <class F, class W>
    bool visit(const State& s, const Paid& paid, bool power, Set& seen, std::vector<Move>* path, F&& f, W&& win) const {
        if (budget && seen.n >= budget) return false;
        if (!seen.insert(full_hash(s) + power)) return false;
        if (s.terraformed()) return win(s);
        int left = T - s.generation;
        if (left == 0) {  // only a win counts now: try the most slack first
            struct Child { int slack; State s; Paid paid; Move move; };
            std::vector<Child> next;
            // Converting heat costs nothing useful, unless heat is money.
            const bool warm = s.heat >= 8 && s.temp < kTempSteps, only = warm && s.corp != Corp::Helion;
            for (Action a : {Action::ConvertHeat, Action::UnmiRaiseTr, Action::ConvertPlants, Action::Aquifer,
                             Action::Greenery, Action::Asteroid, Action::City}) {
                if (a == Action::ConvertHeat ? !warm : only) continue;
                results(s, a, [&](State c, Move m) {
                    Paid p = paid;
                    p.add(s, c);
                    sell(c);
                    int slack = need.slack(c, 0, credit(c, p));
                    if (!prune || slack >= 0) next.push_back({slack, c, p, m});
                });
            }
            std::stable_sort(next.begin(), next.end(), [](const Child& a, const Child& b) { return a.slack > b.slack; });
            for (const Child& c : next) {
                if (path) path->push_back(c.move);
                if (visit(c.s, c.paid, false, seen, path, f, win)) return true;
                if (path) path->pop_back();
            }
            return false;
        }
        auto step = [&](Action a) {
            bool done = false;
            results(s, a, [&](State c, Move m) {
                if (done) return;
                Paid p = paid;
                p.add(s, c);
                sell(c);
                if (prune && need.slack(c, left, credit(c, p)) < 0) return;
                if (floor && left && rank(c, p) < *floor - 2) return;
                if (path) path->push_back(m);
                if (visit(c, p, a == Action::PowerPlant, seen, path, f, win)) done = true;
                else if (path) path->pop_back();
            });
            return done;
        };
        if (!power) {  // power plants pay nothing this generation, so they come last
            if (s.heat >= 8 && s.temp < kTempSteps) {
                // Never hurts, except that Helion may pay with heat and UNMI may
                // keep it to raise TR (and then use its action) next generation.
                if (s.corp != Corp::Helion && s.corp != Corp::Unmi) return step(Action::ConvertHeat);
                if (step(Action::ConvertHeat)) return true;
            }
            for (Action a : {Action::UnmiRaiseTr, Action::ConvertPlants, Action::Aquifer, Action::Greenery, Action::Asteroid, Action::City})
                if (step(a)) return true;
        }
        if (s.temp < kTempSteps && step(Action::PowerPlant)) return true;
        State next = s;
        produce(next);
        if (next.temp == kTempSteps && next.corp != Corp::Helion) next.heat = 0;
        if (prune && need.slack(next, left - 1, credit(next, paid)) < 0) return false;
        return f(next, paid);
    }
};

// Keeps the undominated positions; the same tiles and temperature are compared.
inline void thin(std::vector<Item>& v) {
    std::unordered_map<uint64_t, std::vector<int>> groups;
    for (size_t i = 0; i < v.size(); ++i) groups[board_hash(v[i].s)].push_back(int(i));
    std::vector<char> dead(v.size());
    for (auto& [h, list] : groups) {
        std::sort(list.begin(), list.end(), [&](int a, int b) { return v[a].s.money > v[b].s.money; });
        for (size_t i = 1; i < list.size(); ++i)
            for (size_t j = 0; j < i && !dead[list[i]]; ++j) {
                const State &a = v[list[j]].s, &b = v[list[i]].s;
                if (!dead[list[j]] && a.plants >= b.plants && a.heat >= b.heat && a.energy_prod >= b.energy_prod && a.tr >= b.tr)
                    dead[list[i]] = 1;
            }
    }
    size_t kept = 0;
    for (size_t i = 0; i < v.size(); ++i)
        if (!dead[i]) v[kept++] = v[i];
    v.resize(kept);
}

}  // namespace

