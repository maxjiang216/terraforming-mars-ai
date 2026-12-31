// Ecoline without cards: search for a win in generation T for one final choice
// of the nine ocean spaces, usual neutral setup, at most C-1 cities and E-1 power
// plants. Within those limits every cut is safe, so running dry is an answer.
//
// phi[w][k][q]: most money that w oceans and k land tiles of this layout can have
// paid if they paid at least q plants, raised so that no step pays less than 0.
// The table (backward DP) pays the increase of phi per tile. A real position is
// owed only what the free spaces can still pay (see owed()).
// Usage: layout_search find T set seconds [out] | replay T line... | check T set
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include "exact_search.hpp"
#ifndef CITIES
#define CITIES 1
#endif
namespace {
constexpr int E = 2, C = CITIES, K = 14 + C - 1, kNo = 20000;
int Q, T, phi[10][K + 1][64];
std::vector<int> sea, land;
Mask goal, blocked;  // the nine ocean spaces; neutral tiles
struct P { int t, o, w, pl, h, e, c, q; };
size_t idx(const P& p) { return ((((((size_t(p.e) * 20 + p.t) * 15 + p.o) * 10 + p.w) * C + p.c) * Q + p.q) * 7 + p.pl) * 8 + p.h; }
std::vector<std::vector<int16_t>> tab;

// Adds to best[w][k][q] everything that new oceans from `free_sea` and new land
// tiles off `used` can pay on top of the oceans `down`.
template <class F> void payouts(Mask down, Mask used, Mask free_sea, int most, F&& f) {
    std::vector<int> u; for (Mask m = free_sea; m; m &= m - 1) u.push_back(std::countr_zero(m));
    for (int pick = 0; pick < 1 << u.size(); ++pick) {
        Mask now = down; int pay = 0, pl = 0, n = std::popcount(unsigned(pick));
        for (size_t i = 0; i < u.size(); ++i) if (pick >> i & 1) { const Space& s = board()[u[i]]; pay += s.cards + 2 * std::popcount(s.neighbours & now); pl += s.plants; now |= bit(u[i]); }
        int count[3][16] = {}, sum[3][K + 2], size[3];
        for (int i : land) if (!(used >> i & 1)) ++count[board()[i].plants][board()[i].cards + 2 * std::popcount(board()[i].neighbours & now)];
        for (int a = 0; a < 3; ++a) { int k = 0; sum[a][0] = 0; for (int v = 15; v >= 0; --v) for (int j = 0; j < count[a][v] && k < most; ++j, ++k) sum[a][k + 1] = sum[a][k] + v; size[a] = k; }
        for (int a = 0; a <= size[2]; ++a) for (int b = 0; b <= size[1] && a + b <= most; ++b) for (int c = 0; c <= size[0] && a + b + c <= most; ++c)
            f(n, a + b + c, pl + 2 * a + b, pay + sum[2][a] + sum[1][b] + sum[0][c]);
    }
}
void curves() {
    std::memset(phi, -1, sizeof phi);
    payouts(0, blocked, goal, K, [&](int w, int k, int q, int m) { phi[w][k][q] = std::max(phi[w][k][q], m); });
    for (int w = 0; w < 10; ++w) for (int k = 0; k <= K; ++k) {
        for (int q = 62; q >= 0; --q) phi[w][k][q] = std::max(phi[w][k][q], phi[w][k][q + 1]);
        for (int q = 0; q < 64; ++q) if (phi[w][k][q] >= 0) for (int d = 0; d < 3 && d <= q; ++d) {
            if (k) phi[w][k][q] = std::max(phi[w][k][q], phi[w][k - 1][q - d]);
            if (w) phi[w][k][q] = std::max(phi[w][k][q], phi[w - 1][k][q - d]); } }
    Q = 0; for (int q = 0; q < 64; ++q) if (phi[9][K][q] >= 0) Q = q + 1;
}
template <class F> void ocean(const P& p, int got, F&& f) {
    if (p.w == 9) return f(p, got);
    int k = p.o + p.c, b = phi[p.w][k][p.q];
    for (int d = 0; d < 3; ++d) if (p.q + d < Q && phi[p.w + 1][k][p.q + d] >= 0) { P n = p; ++n.w; n.q += d; n.pl += d; f(n, got + phi[n.w][k][n.q] - b); }
}
template <class F> void warm(P p, int got, F&& f) { if (p.t == 19) return f(p, got); if (++p.t == 15) ocean(p, got, f); else f(p, got); }
template <class F> void ground(const P& p, bool city, int got, F&& f) {
    int k = p.o + p.c, b = phi[p.w][k][p.q];
    for (int d = 0; d < 3; ++d) if (p.q + d < Q && phi[p.w][k + 1][p.q + d] >= 0) {
        P n = p; n.q += d; n.pl += d; int g = got + phi[p.w][k + 1][n.q] - b;
        if (city) ++n.c, f(n, g); else if (++n.o == 8) warm(n, g, f); else f(n, g); }
}
void settle(P p, int got, const std::vector<int16_t>& t, int& best) {
    auto again = [&](const P& n, int g) { settle(n, g, t, best); };
    if (p.t == 19) p.h = 0;
    if (p.o == 14) p.pl = std::min(p.pl, 6);
    if (p.h >= 8) p.h -= 8, warm(p, got, again);
    else if (p.pl >= 7) p.pl -= 7, ground(p, false, got, again);
    else best = std::min(best, t[idx(p)] - got);
}
void build(int threads) {
    for (int r = 0; r < T; ++r) {
        tab.emplace_back(size_t(E) * 3000 * C * Q * 56, int16_t(kNo)); auto& now = tab[r];
        for (int s = 42 + C - 1; s >= 0; --s) {
            std::vector<P> job;
            for (int t = 0; t < 20; ++t) for (int o = 0; o < 15; ++o) for (int c = 0; c < C; ++c) { int w = s - t - o - c; if (w >= 0 && w < 10) for (int e = 0; e < E; ++e) for (int q = 0; q < Q; ++q) if (phi[w][o + c][q] >= 0) job.push_back({t, o, w, 0, 0, e, c, q}); }
            #pragma omp parallel for schedule(dynamic, 16) num_threads(threads)
            for (size_t i = 0; i < job.size(); ++i) for (int pl = 6; pl >= 0; --pl) for (int h = job[i].t == 19 ? 0 : 7; h >= 0; --h) {
                P at = job[i]; at.pl = pl; at.h = h;
                if (at.t == 19 && at.o == 14 && at.w == 9) { now[idx(at)] = 0; continue; }
                int best = kNo;
                auto to = [&](int cost) { return [&, cost](const P& n, int g) { int v = kNo; settle(n, g, now, v); best = std::min(best, std::max(cost, v + cost)); }; };
                if (at.t < 19) warm(at, 0, to(14));
                if (at.w < 9) ocean(at, 0, to(18));
                if (at.o < 14) ground(at, false, 0, to(23));
                if (at.c + 1 < C) ground(at, true, 0, to(25));
                if (r) for (int m = 0; at.e + m < E; ++m) { P p = at; p.e += m; p.pl += 2; p.h += at.e + (at.t >= 3) + (at.t >= 5); int v = kNo; settle(p, 0, tab[r - 1], v);
                    best = std::min(best, 11 * m + std::max(0, v - (kSoloStartTr + at.t + at.o + at.w + at.c))); }
                now[idx(at)] = int16_t(std::min(best, kNo));
            } } }
}
int few = 0;  // if not 0, land spaces tried per tile (for finding wins only)
struct N { int money, plants, heat, t, o, w, e, gen, paid, q; Mask seas, green, city; };
int cities(const N& n) { return std::popcount(n.city); }
// The most that the free spaces can still pay beyond what the table will pay.
int owed(const N& n) {
    static thread_local std::unordered_map<uint64_t, int> memo;
    uint64_t key = mix(mix(mix(7, n.seas), n.green), n.city);
    auto [it, fresh] = memo.try_emplace(key, 0);
    if (!fresh) return it->second;
    int k0 = n.o + cities(n), best[10][K + 1][64]; std::memset(best, -1, sizeof best);
    payouts(n.seas, blocked | n.green | n.city, goal & ~n.seas, K - k0, [&](int w, int k, int q, int m) { int& b = best[n.w + w][k0 + k][n.q + q]; b = std::max(b, n.paid + m); });
    int top = -kNo;
    for (int w = n.w; w < 10; ++w) for (int k = k0; k <= K; ++k) { if (w == n.w && k == k0) continue;
        int run = -1; for (int q = 63; q >= n.q; --q) { run = std::max(run, best[w][k][q]); if (run >= 0 && phi[w][k][q] >= 0) top = std::max(top, run - phi[w][k][q]); } }
    if (memo.size() > 500000) memo.clear();  // one per thread
    int v = std::max(0, top + phi[n.w][k0][n.q] - n.paid);
    return memo[key] = v;
}
int slack(const N& n) {
    int left = T - n.gen, v = kNo;
    settle({n.t, n.o, n.w, n.plants, n.heat, n.e, cities(n), n.q}, 0, tab[left], v);
    return n.money - std::max(0, v - owed(n));
}
// Moves on the real map. Cards drawn are sold at once.
void put(N& n, int i, Mask& kind) {
    const Space& s = board()[i]; int pay = s.cards + 2 * std::popcount(s.neighbours & n.seas);
    n.money += pay; n.paid += pay; n.plants += s.plants; n.q += s.plants; kind |= bit(i);
}
template <class F> void heat_up(N n, int spot, F&& f) {
    if (n.t == 19) return f(n, spot, -1);
    if (++n.t != 15 || n.w == 9) return f(n, spot, -1);
    for (Mask m = goal & ~n.seas; m; m &= m - 1) { N x = n; ++x.w; put(x, std::countr_zero(m), x.seas); f(x, spot, std::countr_zero(m)); }
}
State shape(const N& n) { State s; s.ocean_tiles = n.seas; s.greeneries = n.green; s.cities = n.city; s.neutral_cities = best_neutral_layout().cities; s.neutral_greeneries = best_neutral_layout().greeneries; return s; }
// The `few` spaces that pay best now; one that would pay more once further oceans are down should wait.
Mask likely(const N& n, Mask m) {
    if (!few || std::popcount(m) <= few) return m;
    std::vector<std::pair<int, int>> v;
    for (; m; m &= m - 1) { int i = std::countr_zero(m); const Space& s = board()[i];
        v.push_back({-(20 * std::popcount(s.neighbours & n.seas) + 10 * s.cards + 26 * s.plants - 7 * std::popcount(s.neighbours & goal & ~n.seas)), i}); }
    std::nth_element(v.begin(), v.begin() + few - 1, v.end()); Mask out = 0; for (int j = 0; j < few; ++j) out |= bit(v[j].second); return out;
}
template <class F> void moves(const N& n, F&& f) {  // f(state, action, spot, extra ocean)
    auto as = [&](Action a) { return [&f, a](const N& x, int i, int j) { f(x, a, i, j); }; };
    if (n.heat >= 8 && n.t < 19) { N x = n; x.heat -= 8; return heat_up(x, -1, as(Action::ConvertHeat)); }  // never hurts
    auto grow = [&](N x, Action a) { for (Mask m = likely(n, legal_spaces(shape(n), Tile::Greenery)); m; m &= m - 1) { N y = x; int i = std::countr_zero(m); put(y, i, y.green); if (++y.o == 8) heat_up(y, i, as(a)); else f(y, a, i, -1); } };
    if (n.plants >= 7 && n.o < 14) { N x = n; x.plants -= 7; grow(x, Action::ConvertPlants); }
    if (n.money >= 23 && n.o < 14) { N x = n; x.money -= 23; grow(x, Action::Greenery); }
    if (n.money >= 18 && n.w < 9) for (Mask m = goal & ~n.seas; m; m &= m - 1) { N x = n; x.money -= 18; ++x.w; put(x, std::countr_zero(m), x.seas); f(x, Action::Aquifer, std::countr_zero(m), -1); }
    if (n.money >= 14 && n.t < 19) { N x = n; x.money -= 14; heat_up(x, -1, as(Action::Asteroid)); }
    if (n.money >= 25 && cities(n) + 1 < C) for (Mask m = likely(n, legal_spaces(shape(n), Tile::City)); m; m &= m - 1) { N x = n; x.money -= 25; put(x, std::countr_zero(m), x.city); f(x, Action::City, std::countr_zero(m), -1); }
}
N next_gen(N n, int power) {
    n.money += kSoloStartTr + n.t + n.o + n.w + cities(n) - 11 * power; n.plants += 2; n.heat += n.e + (n.t >= 3) + (n.t >= 5); n.e += power; ++n.gen; if (n.t == 19) n.heat = 0; return n;
}
bool won(const N& n) { return n.t == 19 && n.o == 14 && n.w == 9; }
N start() { State s = new_game(Corp::Ecoline); return {s.money, s.plants, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0}; }

struct Finder {
    struct Seen { int16_t money, plants, heat; };
    std::unordered_map<uint64_t, std::vector<Seen>> seen;
    std::vector<std::string> path; long nodes = 0, cut = 0, at[32] = {}; int deepest = 0; bool late = false;
    std::chrono::steady_clock::time_point stop;
    static std::string where(char c, int i) { return i < 0 ? "" : c + std::to_string(board()[i].row + 1) + "," + std::to_string(board()[i].x - std::abs(board()[i].row - 4) + 1); }
    bool go(const N& n) {
        if (won(n)) return true;
        if (late || (!(nodes & 255) && std::chrono::steady_clock::now() > stop)) return late = true, false;
        auto& v = seen[mix(mix(mix(mix(3, n.seas), n.green), n.city), uint64_t(n.t) | n.gen << 8 | n.e << 16)];
        for (const Seen& s : v) if (s.money >= n.money && s.plants >= n.plants && s.heat >= n.heat) return false;
        std::erase_if(v, [&](const Seen& s) { return s.money <= n.money && s.plants <= n.plants && s.heat <= n.heat; });
        v.push_back({int16_t(n.money), int16_t(n.plants), int16_t(n.heat)});
        ++nodes; ++at[n.gen]; deepest = std::max(deepest, n.gen);
        struct Child { int slack; N n; std::string move; }; std::vector<Child> kids;
        auto add = [&](const N& x, std::string m) { int s = slack(x); if (s >= 0) kids.push_back({s, x, std::move(m)}); else ++cut; };
        moves(n, [&](const N& x, Action a, int i, int j) {
            std::string m = std::string(" ") + action_name(a) + where('@', i) + where('+', j);
            for (int c = (i < 0 ? 0 : board()[i].cards) + (j < 0 ? 0 : board()[j].cards); c > 0; --c) m += " sell-card";
            add(x, m); });
        if (n.gen < T && !(n.heat >= 8 && n.t < 19)) for (int p = 0; n.e + p < E && 11 * p <= n.money; ++p) add(next_gen(n, p), std::string(p ? " power-plant" : "") + "|");
        std::stable_sort(kids.begin(), kids.end(), [](const Child& a, const Child& b) { return a.slack > b.slack; });
        for (const Child& c : kids) { path.push_back(c.move); if (go(c.n)) return true; path.pop_back(); }
        return false;
    }
};
// Generation by generation, keeping the `width` undominated positions with the
// most slack. Nothing found is an answer only if no layer and no expansion was cut.
struct Kept { N n; int slack, parent; std::string moves; float score = 0; };
struct Beam {
    size_t width, per_item; int threads; double seconds; bool cut = false, late = false;
    std::vector<std::vector<Kept>> layers; std::string last; int from = -1;
    int rank = 0;  // 0 slack; 1 the ranking of the beam in az.cpp (time-aware); 2 both; 3 that of main.cpp
    float score(const N& n, int slack) const {
        int left = T - n.gen, steps = 42 - n.t - n.o - n.w; double income = kSoloStartTr + n.t + n.o + n.w + cities(n), rate = n.e + (n.t >= 3) + (n.t >= 5);
        if (!rank) return float(slack);
        if (rank == 3) return float(-18. * steps + n.money + 1.5 * n.heat + 2.5 * n.plants + 5 * income + 7 * rate);
        double v = -18. * steps + n.money + left * income + 1.5 * std::min<double>(n.heat + left * rate, 8 * (19 - n.t)) + 2.5 * n.plants;
        return float(rank == 1 ? v : v + 2 * slack);
    }
    static uint64_t key(const N& n) { return mix(mix(mix(3, n.seas), n.green), mix(n.city, uint64_t(n.t) | n.e << 8)); }
    static void thin(std::vector<Kept>& v) {
        std::sort(v.begin(), v.end(), [](const Kept& a, const Kept& b) { return a.n.money > b.n.money; });
        std::unordered_map<uint64_t, std::vector<std::pair<int, int>>> best; size_t kept = 0;
        for (size_t i = 0; i < v.size(); ++i) { auto& b = best[key(v[i].n)]; bool dead = false; for (auto [p, h] : b) dead |= p >= v[i].n.plants && h >= v[i].n.heat;
            if (!dead) { b.push_back({v[i].n.plants, v[i].n.heat}); if (kept != i) v[kept] = std::move(v[i]); ++kept; } }
        v.resize(kept);
    }
    bool run(const N& root) {
        auto t0 = std::chrono::steady_clock::now(); layers = {{{root, slack(root), -1, ""}}};
        for (int g = 1; g <= T; ++g) {
            auto& now = layers.back(); std::vector<Kept> next; std::vector<Finder> done(now.size() * (g == T)); size_t made = 0;
            #pragma omp parallel for schedule(dynamic, 1) num_threads(threads)
            for (size_t i = 0; i < now.size(); ++i) {
                if (from >= 0 || std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > seconds) { if (from < 0) late = true; continue; }
                if (g == T) { Finder f; f.stop = std::chrono::steady_clock::now() + std::chrono::seconds(5); bool ok = f.go(now[i].n);
                    #pragma omp critical
                    { cut |= f.late; if (ok && from < 0) { from = int(i); for (auto& m : f.path) last += m; } }
                    continue; }
                std::vector<Kept> open = {{now[i].n, now[i].slack, int(i), ""}}, out; Set seen; bool full = false;
                while (!open.empty()) { Kept x = std::move(open.back()); open.pop_back();
                    if (seen.n > per_item) { full = true; break; }
                    auto add = [&](const N& n, std::string m, bool end) { if (!seen.insert(mix(mix(key(n), uint64_t(n.money) | uint64_t(n.plants) << 16 | uint64_t(n.heat) << 32), n.gen))) return;
                        int v = slack(n); if (v >= 0) (end ? out : open).push_back({n, v, int(i), x.moves + m, score(n, v)}); };
                    moves(x.n, [&](const N& n, Action a, int p, int q) { std::string m = std::string(" ") + action_name(a) + Finder::where('@', p) + Finder::where('+', q);
                        for (int c = (p < 0 ? 0 : board()[p].cards) + (q < 0 ? 0 : board()[q].cards); c > 0; --c) m += " sell-card"; add(n, m, false); });
                    if (!(x.n.heat >= 8 && x.n.t < 19)) for (int p = 0; x.n.e + p < E && 11 * p <= x.n.money; ++p) add(next_gen(x.n, p), p ? " power-plant" : "", true); }
                thin(out);
                #pragma omp critical
                { cut |= full; made += out.size(); for (Kept& x : out) next.push_back(std::move(x)); if (next.size() > 40 * width + 200000) { thin(next); if (next.size() > 20 * width + 100000) { std::nth_element(next.begin(), next.begin() + 10 * width, next.end(), [](const Kept& a, const Kept& b) { return a.score > b.score; }); next.resize(10 * width); cut = true; } } }
            }
            if (from >= 0) return true;
            if (late || g == T) return false;
            thin(next); size_t all = next.size();
            std::stable_sort(next.begin(), next.end(), [](const Kept& a, const Kept& b) { return a.score > b.score; });
            if (all > width) next.resize(width), cut = true;
            printf("  gen %2d: %zu made, %zu undominated, kept %zu, slack %d..%d, %.0fs\n", g, made, all, next.size(), next.empty() ? 0 : next[0].slack, next.empty() ? 0 : next.back().slack, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); fflush(stdout);
            if (next.empty()) return false;
            layers.push_back(std::move(next));
        }
        return false;
    }
    std::string line() { std::string text = last; int at = from; for (int g = int(layers.size()) - 1; g > 0; --g) { text = layers[g][at].moves + "|" + text; at = layers[g][at].parent; } return text; }
};
void choose(int set) { goal = 0; for (size_t i = 0; i < sea.size(); ++i) if (set >> i & 1) goal |= bit(sea[i]); }
}  // namespace

int main(int argc, char** argv) {
    for (int i = 0; i < kSpaces; ++i) if (!board()[i].noctis) (board()[i].ocean_area ? sea : land).push_back(i);
    blocked = best_neutral_layout().cities | best_neutral_layout().greeneries;
    if (getenv("FEW")) few = atoi(getenv("FEW"));
    std::string what = argv[1]; T = atoi(argv[2]); int threads = getenv("THREADS") ? atoi(getenv("THREADS")) : 1;
    if (what == "check") {  // owed() must cover all that random play on the map collects later
        std::mt19937_64 rng(3); long tests = 0, bad = 0, tight = 0; choose(atoi(argv[3])); curves();
        for (int g = 0; g < 3000; ++g) { N n = start(); std::vector<std::pair<N, int>> line; bool greedy = g % 2;
            while (n.w < 9 || n.o + cities(n) < K) { line.push_back({n, owed(n)}); bool wet = n.w < 9 && (n.o == K || rng() % 23 < 9); int pick = -1, score = -1;
                for (Mask m = wet ? goal & ~n.seas : ~(blocked | n.green) & ((Mask{1} << kSpaces) - 1); m; m &= m - 1) { int i = std::countr_zero(m); if (!wet && (board()[i].ocean_area || board()[i].noctis)) continue;
                    int v = greedy ? 100 * std::popcount(board()[i].neighbours & n.seas) + 60 * board()[i].plants + int(rng() % 90) : int(rng() % 1000); if (v > score) score = v, pick = i; }
                put(n, pick, wet ? n.seas : n.green); if (wet) ++n.w; else ++n.o; 
                for (auto& [a, credit] : line) { int gap = phi[n.w][n.o][n.q] - phi[a.w][a.o][a.q] + credit - (n.paid - a.paid); ++tests; bad += gap < 0; tight += gap == 0; } } }
        printf("owed(): %ld pairs, %ld too low, %ld exact\n", tests, bad, tight); return bad > 0;
    }
    if (what == "replay") { int bad = 0;
        for (int f = 3; f < argc; ++f) { State s; Mask end = 0;
            for (int pass = 0; pass < 2; ++pass) { std::ifstream in(argv[f]); std::string text, word; std::getline(in, text); s = new_game(Corp::Ecoline); Paid d; int low = kNo;
                if (pass) { goal = end; tab.clear(); curves(); build(threads); printf("%s: slack by gen", argv[f]); }
                auto look = [&] { N n{s.money + s.hand, s.plants, s.heat, s.temp, s.oxygen, s.oceans, s.energy, s.generation, d.land_money + d.ocean_money, d.land_plants + d.ocean_plants, s.ocean_tiles, s.greeneries, s.cities}; if (s.energy != s.energy_prod) n.money += 11, n.e = s.energy; return cities(n) < C && std::popcount(n.green) == n.o ? slack(n) : kNo; };
                while (std::getline(in, text)) { if (text.rfind("  gen", 0)) continue; if (pass) printf(" %d", look()); std::istringstream mv(text.substr(text.find(':') + 1));
                    while (mv >> word) { std::string name = word.substr(0, word.find_first_of("@+"));
                        auto at = [&](char m) { int r, c; size_t i = word.find(m); if (i == std::string::npos || sscanf(word.c_str() + i + 1, "%d,%d", &r, &c) != 2) return -1; for (int j = 0; j < kSpaces; ++j) if (board()[j].row + 1 == r && board()[j].x - std::abs(board()[j].row - 4) + 1 == c) return j; return -1; };
                        int a = 0, sp = at('@'), se = at('+'); while (a < int(Action::Count) && name != action_name(Action(a))) ++a; State n = s; bool ok = false;
                        if (se < 0) { for (int k = 0, x = -1; !ok && apply(n = s, Action(a), k, &x); ++k) ok = sp < 0 || x == sp; } else results(s, Action(a), [&](const State& c, Move m) { if (m.spot == sp && m.sea == se) n = c, ok = true; });
                        if (!ok) { printf(" ILLEGAL %s\n", word.c_str()); return 1; } d.add(s, n); s = n; if (pass) low = std::min(low, look()); }
                    if (!s.terraformed()) produce(s); }
                end = s.ocean_tiles; if (pass) { printf("  lowest %d, %s in gen %d\n", low, s.terraformed() ? "finished" : "NOT FINISHED", s.generation); bad += low < 0; } } }
        return bad > 0;
    }
    int set = atoi(argv[3]); choose(set); curves(); auto t0 = std::chrono::steady_clock::now(); build(threads);
    auto took = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }; double b = took();
    if (what == "beam") {  // beam T set seconds out width [positions per expansion]
        N n = start(); int s0 = slack(n);
        for (int rank = 0; rank < 4; ++rank) { const char* only = getenv("RANKS"); if (only && !strchr(only, '0' + rank)) continue;
            Beam x{size_t(atoi(argv[6])), size_t(argc > 7 ? atoi(argv[7]) : 20000), threads, atof(argv[4])}; x.rank = rank; printf("rank %d\n", rank);
            bool win = s0 >= 0 && x.run(n);
            printf("set %d T%d slack %d rank %d: %s, table %.0fs, total %.0fs\n", set, T, s0, rank, win ? "WIN" : x.late ? "out of time" : x.cut || few ? "nothing found, but choices were cut" : "RAN DRY (nothing cut)", b, took());
            if (!win) continue;
            std::ofstream out(std::string(argv[5]) + "_r" + std::to_string(rank) + ".txt"); out << " 1 Ecoline                          gen " << T << "  vp 0\n  neutral setup card costs: 0 2 1 3\n  gen  1:"; int g = 1;
            for (char c : x.line()) if (c == '|') { char y[20]; snprintf(y, 20, "\n  gen %2d:", ++g); out << y; } else out << c; out << "\n"; }
        return 0; }
    Finder f; f.stop = std::chrono::steady_clock::now() + std::chrono::milliseconds(int(1000 * atof(argv[4]))); N n = start(); int s0 = slack(n);
    bool win = s0 >= 0 && f.go(n);
    printf("set %d T%d slack %d: %s; %ld positions, %ld cut, deepest gen %d, table %.0fs, total %.0fs |", set, T, s0, win ? "WIN" : f.late ? "out of time" : "RAN DRY", f.nodes, f.cut, f.deepest, b, took());
    for (int g = 1; g <= T; ++g) printf(" %ld", f.at[g]); puts("");
    if (win && argc > 5) { std::ofstream out(argv[5]); out << " 1 Ecoline                          gen " << T << "  vp 0\n  neutral setup card costs: 0 2 1 3\n  gen  1:"; int g = 1;
        for (auto& m : f.path) { bool end = m.back() == '|'; out << (end ? m.substr(0, m.size() - 1) : m); if (end) { char x[20]; snprintf(x, 20, "\n  gen %2d:", ++g); out << x; } } out << "\n"; }
}
