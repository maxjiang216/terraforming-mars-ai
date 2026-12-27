// Plays the real solo game (src/deal.hpp): the highest chance of terraforming Mars by the end of
// generation 14, and once that is done, the most points.
//
//   solo selfplay --games N --out FILE [--weights W] [--missing M] [--noise X] [--random E] [--keep K]
//   solo eval --games N [--weights W] [--width B]      results on fixed deals, seeds from --seed
//   solo show --seed S --weights W [--width B]         prints one game
//   solo advise --weights W                            answers for web/server.py; see src/advisor.hpp
//   solo check --games N --weights W                   the full search against brute force
//   solo count --games N --weights W [--limit L]       how many positions a full search has
//
// The net predicts the win, the steps missing at the end, points and M€ left, for positions in
// which no unknown card has been turned up yet. A move that draws cards is therefore scored as it
// is, without trying out the draws. --width 0 plays the best single move; --width B > 0 searches
// whole sequences of moves up to the next draw or the end of the generation, keeping the B best
// positions after each move. --full L searches all of them, each position once, as long as there
// are at most L; beyond that it falls back on --width (30 if not given). --gpu 1 (build/solo_gpu)
// scores the end points and purchases on the GPU; use more threads than cores then.
// --vp X counts points from the start, X of a win each: --vp 1 --missing 0.2 is nearly "points if won, else 0".
// --buy K (with --full) searches what follows each of the K best sets before cards are taken.
#include <immintrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "deal.hpp"
#include "gpu_value.hpp"

using namespace mars;

#ifndef WITH_GPU  // never made without --gpu, but the class must be complete
struct GpuValue::Impl {};
GpuValue::~GpuValue() {}
void GpuValue::run(ValueRequest&) {}
#endif

namespace {

enum Output { Win, Missing, Points, Money, kOutputs };
constexpr float kScale[kOutputs] = {1, 10, 50, 100};  // real value = output * scale; Win is a logit

// ---------------------------------------------------------------- features

constexpr int kScalar = 128;
constexpr int kFeatures = kScalar + 5 * kMaxCards;

struct Features {
    std::array<int16_t, kFeatures> index;
    std::array<float, kFeatures> value;
    int count = 0;
    void add(int i, float v) {
        if (v != 0) index[count] = static_cast<int16_t>(i), value[count++] = v;
    }
};

// Could the card be played now as far as its requirements go?
bool ready(const Game& g, const Card& c, int slack) {
    const State& s = g.s;
    if (s.temp < c.min_temp - slack || s.temp > c.max_temp + slack || s.oxygen < c.min_oxygen - slack ||
        s.oxygen > c.max_oxygen + slack || s.oceans < c.min_oceans - slack || s.oceans > c.max_oceans + slack)
        return false;
    for (int t = 0; t < kTags; ++t)
        if (g.tags[t] < c.req_tags[t]) return false;
    return (!c.req_steel_prod || s.steel_prod) && (!c.req_titanium_prod || s.titanium_prod);
}

void features(const Deal& d, Features& x) {
    const Game& g = d.g;
    const State& s = g.s;
    static const int adaptation = [] {
        for (int i = 0; i < kMaxCards; ++i)
            if (!std::strcmp(cards()[i].name, "Adaptation Technology")) return i;
        return 0;
    }();
    x.count = 0;
    int i = 0;
    auto add = [&](float v) { x.add(i++, v); };
    add(s.temp / 19.f); add(s.oxygen / 14.f); add(s.oceans / 9.f); add(s.steps_left() / 42.f);
    add((kLastGeneration + 1 - s.generation) / 14.f); add(s.tr / 60.f);
    add(s.money / 50.f); add(s.steel / 10.f); add(s.titanium / 10.f); add(s.plants / 10.f);
    add(s.energy / 8.f); add(s.heat / 16.f);
    add(s.money_prod / 20.f); add(s.steel_prod / 5.f); add(s.titanium_prod / 5.f);
    add(s.plant_prod / 8.f); add(s.energy_prod / 8.f); add(s.heat_prod / 10.f);
    add(std::popcount(s.greeneries) / 12.f); add(std::popcount(s.cities) / 6.f);
    add(d.hand.count() / 10.f); add(g.events / 10.f);
    add(g.indentured); add(g.special_design); add(s.tr_raised); add(s.unmi_used);
    add(d.phase == Phase::Reveal); add(d.phase == Phase::Discard);
    add(d.draw / 4.f); add(d.price ? d.look / 4.f : 0); add(d.price ? 0 : d.look / 4.f); add(d.university / 2.f);
    add(d.first_actions); add(d.search);
    // What the next tiles would bring, roughly.
    const int green = ranked_space(s, Tile::Greenery, 0), ocean = ranked_space(s, Tile::Ocean, 0);
    add(green < 0 ? 0 : board()[green].plants / 2.f);
    add(green < 0 ? 0 : std::popcount(board()[green].neighbours & s.ocean_tiles) / 3.f);
    add(ocean < 0 ? 0 : board()[ocean].plants / 2.f);
    const int per = s.corp == Corp::Ecoline ? 7 : 8;
    add(s.plants / per / 3.f); add(s.heat / 8 / 5.f);
    i = 40;
    for (int t = 0; t < kTags; ++t) add(g.tags[t] / 6.f);
    x.add(50 + static_cast<int>(s.corp), 1);
    x.add(64 + std::min<int>(s.generation, kLastGeneration), 1);
    // Parameters in steps too: many card limits depend on them.
    x.add(88 + s.temp / 2, 1);
    x.add(98 + s.oxygen / 2, 1);
    x.add(106 + s.oceans, 1);
    i = kScalar;
    for (const CardSet* set : {&g.played, &d.hand}) {
        for (size_t c = set->_Find_first(); c < kMaxCards; c = set->_Find_next(c)) x.add(i + static_cast<int>(c), 1);
        i += kMaxCards;
    }
    const int slack = 2 * (s.corp == Corp::Inventrix) + 2 * g.played[adaptation] + 2 * g.special_design;
    for (size_t c = d.hand._Find_first(); c < kMaxCards; c = d.hand._Find_next(c))
        if (ready(g, cards()[c], slack)) x.add(i + static_cast<int>(c), 1);
    i += kMaxCards;
    for (size_t c = g.played._Find_first(); c < kMaxCards; c = g.played._Find_next(c))
        x.add(i + static_cast<int>(c), g.acted[c] ? 1.f : g.counter[c] / 4.f);
    i += kMaxCards;  // cards that will not come again: played events, sold or passed over
    const CardSet gone = d.seen & ~d.hand & ~g.played;
    for (size_t c = gone._Find_first(); c < kMaxCards; c = gone._Find_next(c)) x.add(i + static_cast<int>(c), 1);
}

// ---------------------------------------------------------------- net

// Two hidden layers, then the four outputs.
struct Net {
    int hidden = 0;
    std::vector<float> w1, b1, w2, b2, w3, b3;  // [input][output]

    bool load(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        int32_t head[4];
        if (!in.read(reinterpret_cast<char*>(head), sizeof head)) return false;
        if (head[0] != -4 || head[1] != kFeatures || head[3] != kOutputs) return false;
        hidden = head[2];
        auto read = [&](std::vector<float>& v, size_t n) {
            v.resize(n);
            in.read(reinterpret_cast<char*>(v.data()), n * 4);
        };
        const size_t h = hidden;
        read(w1, kFeatures * h), read(b1, h), read(w2, h * h), read(b2, h), read(w3, h * kOutputs), read(b3, kOutputs);
        return bool(in) && hidden % 64 == 0 && hidden <= 1024;
    }

    // out = bias + sum of value * row, a block of 64 outputs at a time so the sums stay in registers.
    static void sums(const float* bias, const float* w, int width, const int* row, const float* value, int n, float* out) {
        for (int block = 0; block < width; block += 64) {
            __m256 s[8];
            for (int k = 0; k < 8; ++k) s[k] = _mm256_loadu_ps(bias + block + 8 * k);
            for (int i = 0; i < n; ++i) {
                const __m256 v = _mm256_set1_ps(value[i]);
                const float* r = w + static_cast<size_t>(row[i]) * width + block;
                #pragma GCC unroll 8
                for (int k = 0; k < 8; ++k) s[k] = _mm256_fmadd_ps(v, _mm256_loadu_ps(r + 8 * k), s[k]);
            }
            for (int k = 0; k < 8; ++k) _mm256_storeu_ps(out + block + 8 * k, s[k]);
        }
    }

    std::array<float, kOutputs> evaluate(const Deal& d) const {
        thread_local Features x;
        std::array<int, kFeatures> row;
        std::array<float, 1024> a, b, v;
        features(d, x);
        for (int i = 0; i < x.count; ++i) row[i] = x.index[i];
        sums(b1.data(), w1.data(), hidden, row.data(), x.value.data(), x.count, a.data());
        auto active = [&](const std::array<float, 1024>& from) {
            int n = 0;
            for (int i = 0; i < hidden; i += 8) {
                const auto values = _mm256_loadu_ps(from.data() + i);
                unsigned mask = _mm256_movemask_ps(_mm256_cmp_ps(values, _mm256_setzero_ps(), _CMP_GT_OQ));
                for (; mask; mask &= mask - 1) {
                    const int k = i + std::countr_zero(mask);
                    row[n] = k, v[n++] = from[k];
                }
            }
            return n;
        };
        int n = active(a);
        sums(b2.data(), w2.data(), hidden, row.data(), v.data(), n, b.data());
        n = active(b);
        std::array<float, kOutputs> out;
        std::copy(b3.begin(), b3.end(), out.begin());
        for (int i = 0; i < n; ++i)
            for (int t = 0; t < kOutputs; ++t) out[t] += v[i] * w3[static_cast<size_t>(row[i]) * kOutputs + t];
        for (int t = 0; t < kOutputs; ++t) out[t] *= kScale[t];
        out[Win] = 1 / (1 + std::exp(-out[Win]));
        return out;
    }
};

GpuValue* g_gpu = nullptr;  // with --gpu 1

// ---------------------------------------------------------------- policy

struct Options {
    int games = 1000, width = 0, full = 0, threads = 8;
    uint64_t seed = 1;
    double missing = 0.01, noise = 0, random = 0, keep = 0.25;
    int limit = 100000;
    double vp = 0;  // worth of a point as a share of a win; 0: points count only once Mars is terraformed
    int buy = 0;  // sets of cards to take whose follow-up is searched (with --full); 0: the net alone decides
    std::string weights, out;
};

// Before there is a net: rough worth of a position in M€, as in the beam search of az.cpp.
double rough(const Deal& d) {
    const State& s = d.g.s;
    const double left = (kLastGeneration + 1 - s.generation) / 6.0;
    const double cold = std::min(1.0, (kTempSteps - s.temp) / 4.0);
    return -18.0 * s.steps_left() + s.money + 1.8 * s.steel + 2.5 * s.titanium + 2.6 * s.plants +
           cold * 1.6 * (s.heat + s.energy) + 5.0 * std::min<int>(d.hand.count(), 8) +
           left * (5.5 * (s.tr + s.money_prod) + cold * 8.0 * (s.heat_prod + s.energy_prod) + 14 * s.plant_prod +
                   7 * s.steel_prod + 9 * s.titanium_prod) + 2.0 * d.g.played.count();
}

// What a position has more or less of. If all else is equal, having at least as much of each of
// these is never worse. Helion's heat pays for everything M€ pay for, and more: there M€ count
// together with heat.
struct Amounts {
    std::array<int16_t, 16> v;
    explicit Amounts(const Deal& d) {
        const State& s = d.g.s;
        const bool exchange = s.corp == Corp::Helion;
        v = {s.heat, int16_t(s.money + (exchange ? s.heat : 0)), s.steel, s.titanium, s.plants, s.energy, s.tr,
             s.money_prod, s.steel_prod, s.titanium_prod, s.plant_prod, s.energy_prod, s.heat_prod, 0, 0, 0};
    }
    bool covers(const Amounts& b) const {
        const __m256i less = _mm256_cmpgt_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(b.v.data())),
                                                _mm256_loadu_si256(reinterpret_cast<const __m256i*>(v.data())));
        return _mm256_testz_si256(less, less);
    }
};

// The bucket chains contain only undominated positions. Node IDs never move:
// a later improvement marks an old node dead but its children can still use
// the parent links to recover their path. One entry per accepted node.
struct Seen {
    struct Entry { uint64_t key; Amounts have; int next; };
    std::vector<int> first;
    std::vector<Entry> entries;
    std::vector<uint8_t> beaten;

    void clear(int limit) {
        // Aim for at most one entry per bucket. Grow on demand for large --full.
        const size_t n = std::min<size_t>(size_t(std::max(limit, 0)) + 1, 32768);
        first.assign(std::bit_ceil(n), -1);
        entries.clear(), beaten.clear();
        entries.reserve(n), beaten.reserve(n);
    }

    bool add(uint64_t key, const Amounts& have) {
        if (entries.size() == first.size()) {
            first.assign(2 * first.size(), -1);
            for (size_t i = 0; i < entries.size(); ++i) {
                if (beaten[i]) continue;
                int& head = first[entries[i].key & (first.size() - 1)];
                entries[i].next = head;
                head = static_cast<int>(i);
            }
        }
        int& head = first[key & (first.size() - 1)];
        for (int* link = &head; *link >= 0;) {
            Entry& e = entries[*link];
            if (e.key == key) {
                if (e.have.covers(have)) return false;
                if (have.covers(e.have)) {
                    beaten[*link] = true;
                    *link = e.next;
                    continue;
                }
            }
            link = &e.next;
        }
        entries.push_back({key, have, head});
        beaten.push_back(false);
        head = static_cast<int>(entries.size()) - 1;
        return true;
    }
};

// Avoid growing and compacting vectors of whole deals. Keep only indices in
// the list we filter, and allocate the backing storage a block at a time.
struct Endpoints {
    static constexpr int block = 256;
    // A few workers hit very large searches at a time. Share their spare
    // blocks so each worker needn't keep its worst-case allocation forever.
    using Block = std::unique_ptr<Deal[]>;
    static inline std::mutex mutex;
    static inline std::vector<Block> spare;
    std::vector<Block> deals;
    struct End { int node, index; };
    std::vector<End> list;
    ~Endpoints() {
        if (deals.empty()) return;
        std::lock_guard guard(mutex);
        for (auto& b : deals) spare.push_back(std::move(b));
    }
    static Block acquire() {
        {
            std::lock_guard guard(mutex);
            if (!spare.empty()) {
                Block b = std::move(spare.back());
                spare.pop_back();
                return b;
            }
        }
        return std::make_unique<Deal[]>(block);
    }
    void add(const Deal& d, int node) {
        const int i = static_cast<int>(list.size());
        if (i / block == static_cast<int>(deals.size())) deals.push_back(acquire());
        deals[i / block][i % block] = d;
        list.push_back({node, i});
    }
    const Deal& operator[](int i) const {
        const int k = list[i].index;
        return deals[k / block][k % block];
    }
};

struct Player {
    const Net* net;  // null: rough()
    Options o;
    std::mt19937_64 rng;
    std::vector<int> moves;
    long evaluations = 0;
    double found = 0;  // value of the sequence that plan() or full() returned last
    struct Plan { std::vector<int> moves; double value; Deal end; };
    std::vector<Plan>* plans = nullptr;      // for advise(): the best few end points
    std::vector<Deal>* kept_ends = nullptr;  // for check(): the end points that were scored
    // Of the full search: searches, those over the limit, positions, end points, end points scored.
    struct Stats { long searches = 0, over = 0, positions = 0, ends = 0, scored = 0; double grow = 0, score = 0; } stats;

    Player(const Net* n, const Options& options, uint64_t seed) : net(n), o(options), rng(seed) {}

    // A win first; a finished planet is worth more than any chance of one, and then points count,
    // then M€. Before that a small price per missing step, which guides while wins are out of reach.
    double value(const Deal& d) {
        ++evaluations;
        if (d.phase == Phase::Over) return final_value(d);
        if (!net) return rough(d) + (d.terraformed() ? 1000 : 0);
        return combine(d, net->evaluate(d));
    }
    // With o.vp > 0 points count from the start, at o.vp of a win each, and finishing Mars early is
    // worth nothing in itself.
    double final_value(const Deal& d) const {
            if (o.vp > 0) return d.terraformed() ? 1 + o.vp * (deal_vp(d) + d.g.s.money * 1e-3) : -o.missing * d.g.s.steps_left();
            return d.terraformed() ? 2 + (deal_vp(d) + d.g.s.money * 1e-3) / 100 : -o.missing * d.g.s.steps_left();
    }
    double combine(const Deal& d, const std::array<float, kOutputs>& out) const {
        if (o.vp > 0) {
            const double win = d.terraformed() ? 1 : out[Win];
            return win * (1 + o.vp * (out[Points] + out[Money] * 1e-3)) - (d.terraformed() ? 0 : o.missing * std::clamp<float>(out[Missing], 0, d.g.s.steps_left()));
        }
        return d.terraformed() ? 2 + (out[Points] + out[Money] * 1e-3) / 100
                    : out[Win] - o.missing * std::clamp<float>(out[Missing], 0, d.g.s.steps_left());
    }
    // value() of many positions, on the GPU if there is one.
    template <class At>
    void values(int n, At at, std::vector<double>& out) {
        out.resize(n);
        if (!g_gpu) {
            for (int i = 0; i < n; ++i) out[i] = value(at(i));
            return;
        }
        thread_local ValueRequest r;
        thread_local std::vector<int> asked;
        thread_local Features x;
        evaluations += n;
        for (int i = 0; i < n;) {
            r.at.clear(), r.value.clear(), asked.clear();
            for (; i < n && asked.size() < 4096 && r.at.size() + kFeatures < size_t(GpuValue::kMaxNonZero); ++i) {
                const Deal& d = at(i);
                if (d.phase == Phase::Over) {
                    out[i] = final_value(d);
                    continue;
                }
                features(d, x);
                const int base = static_cast<int>(asked.size()) * kFeatures;
                const size_t begin = r.at.size();
                r.at.resize(begin + x.count);
                r.value.resize(begin + x.count);
                int k = 0;
                for (; k + 8 <= x.count; k += 8) {
                    const auto ids = _mm_loadu_si128(reinterpret_cast<const __m128i*>(x.index.data() + k));
                    const auto at = _mm256_add_epi32(_mm256_set1_epi32(base), _mm256_cvtepi16_epi32(ids));
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(r.at.data() + begin + k), at);
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(r.value.data() + begin + k),
                                     _mm256_cvtps_ph(_mm256_loadu_ps(x.value.data() + k), 0));
                }
                for (; k < x.count; ++k) {
                    r.at[begin + k] = base + x.index[k];
                    r.value[begin + k] = _cvtss_sh(x.value[k], 0);
                }
                asked.push_back(i);
            }
            if (asked.empty()) continue;
            r.count = static_cast<int>(asked.size());
            g_gpu->run(r);
            for (int k = 0; k < r.count; ++k) {
                std::array<float, kOutputs> raw;
                for (int t = 0; t < kOutputs; ++t) raw[t] = r.out[k * kOutputs + t] * kScale[t];
                raw[Win] = 1 / (1 + std::exp(-raw[Win]));
                out[asked[k]] = combine(at(asked[k]), raw);
            }
        }
    }
    double jitter() {
        if (o.noise <= 0) return 0;
        double u = std::uniform_real_distribution<double>(1e-9, 1)(rng);
        return -o.noise * std::log(-std::log(u));
    }
    bool blunder() { return o.random > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < o.random; }

    static bool sells_any(const std::vector<int>& path, const CardSet& of) {
        return std::any_of(path.begin(), path.end(), [&](int m) { return m >= kSell && of[m - kSell]; });
    }

    // The best set to take from an offer: all sets when few or when searching, else by single changes.
    std::pair<double, CardSet> best_choice(const Deal& d) {
        std::vector<int> ids;
        for (int i = 0; i < kMaxCards; ++i) if (d.offer[i]) ids.push_back(i);
        const int n = static_cast<int>(ids.size()), most = most_choices(d);
        auto worth_of = [&](unsigned bits) {
            CardSet take;
            for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
            Deal next = d;
            choose(next, take);
            return value(next) + jitter();
        };
        unsigned best = 0;
        double best_value = worth_of(0);
        std::vector<std::pair<double, unsigned>> ranked{{best_value, 0}};
        if (n <= 4 || o.width > 0) {
            std::vector<Deal> next;
            std::vector<unsigned> sets;
            std::vector<double> scores;
            next.reserve(1u << n);
            sets.reserve(1u << n);
            for (unsigned bits = 1; bits < 1u << n; ++bits) {
                if (std::popcount(bits) > most) continue;
                CardSet take;
                for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
                next.push_back(d), sets.push_back(bits);
                choose(next.back(), take);
            }
            values(static_cast<int>(next.size()), [&](int i) -> const Deal& { return next[i]; }, scores);
            for (size_t i = 0; i < sets.size(); ++i) {
                const double v = scores[i] + jitter();
                ranked.push_back({v, sets[i]});
                if (v > best_value) best_value = v, best = sets[i];
            }
        } else {
            for (bool better = true; better;) {
                better = false;
                const unsigned from = best;
                for (int i = 0; i < n; ++i) {
                    unsigned bits = from ^ 1u << i;
                    if (std::popcount(bits) > most) continue;
                    double v = worth_of(bits);
                    if (v > best_value) best_value = v, best = bits, better = true;
                }
            }
        }
        if (o.buy > 0 && o.full > 0 && ranked.size() > 1) {
            // Search what follows each of the best sets, so that nothing is bought only to be sold.
            const size_t few = std::min<size_t>(ranked.size(), o.buy);
            std::partial_sort(ranked.begin(), ranked.begin() + few, ranked.end(), std::greater<>());
            best_value = -1e30;
            for (size_t k = 0; k < few; ++k) {
                const unsigned bits = ranked[k].second;
                CardSet take;
                for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
                Deal next = d;
                choose(next, take);
                double v = ranked[k].first;
                if (next.phase == Phase::Act) {
                    std::vector<int> path = full(next);
                    if (path.empty()) path = plan(next);
                    v = found;
                    // Sold again before anything new is known: the smaller set is better, whatever the net says.
                    if (sells_any(path, take)) v -= 100;
                }
                if (v > best_value) best_value = v, best = bits;
            }
        }
        if (blunder()) {  // one card more or less
            unsigned bits = best ^ 1u << rng() % n;
            if (std::popcount(bits) <= most) best = bits;
        }
        CardSet take;
        for (int i = 0; i < n; ++i) if (best >> i & 1) take.set(ids[i]);
        return {best_value, take};
    }

    int greedy(const Deal& d) {
        deal_moves(d, moves);
        if (blunder()) return moves[rng() % moves.size()];
        int best = moves[0];
        double best_value = -1e30;
        for (int m : moves) {
            Deal next = d;
            deal_play(next, m);
            double v = value(next) + jitter();
            if (v > best_value) best_value = v, best = m;
        }
        return best;
    }

    static uint64_t hash(const Deal& d, bool amounts = true) {
#ifdef __AES__
        // Mix two independent streams of 16-byte blocks, then diffuse the
        // last blocks before taking 64 bits. Only hash named fields (no padding).
        __m128i a = _mm_set1_epi32(17), b = _mm_set1_epi32(31);
        auto mix = [&](const void* p, size_t n) {
            const auto* bytes = static_cast<const unsigned char*>(p);
            for (; n >= 32; n -= 32, bytes += 32) {
                a = _mm_aesenc_si128(a, _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes)));
                b = _mm_aesenc_si128(b, _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes + 16)));
            }
            if (n >= 16) {
                a = _mm_aesenc_si128(a, _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes)));
                bytes += 16, n -= 16;
            }
            if (n) {
                __m128i tail = {};
                std::memcpy(&tail, bytes, n);
                b = _mm_aesenc_si128(b, tail);
            }
        };
#else
        uint64_t h = 1469598103934665603ull;  // of everything that can differ within one generation
        auto mix = [&](const void* p, size_t n) {
            const auto* b = static_cast<const unsigned char*>(p);
            for (; n >= 8; n -= 8, b += 8) {
                uint64_t v;
                std::memcpy(&v, b, 8);
                h = (h ^ v) * 0x9E3779B97F4A7C15ull, h ^= h >> 29;
            }
            for (; n; --n, ++b) h = (h ^ *b) * 1099511628211ull;
        };
#endif
        const State& s = d.g.s;
        if (amounts) {
            const auto a = Amounts(d);
            mix(&a, sizeof a);
        }
        const int16_t stock[] = {s.temp, s.oxygen, s.oceans, d.draw, d.look, d.university, d.search, s.generation, d.capital,
                                 d.commercial, int16_t(d.g.events), int16_t(d.phase), s.tr_raised, s.unmi_used, d.g.indentured,
                                 d.g.special_design, int16_t(d.g.card_vp), d.g.mined[0], d.g.mined[1]};
        mix(stock, sizeof stock);
        const Mask tiles[] = {s.ocean_tiles, s.greeneries, s.cities, s.special_tiles};
        mix(tiles, sizeof tiles);
        mix(&d.g.tags, sizeof d.g.tags), mix(&d.hand, sizeof d.hand), mix(&d.g.played, sizeof d.g.played), mix(&d.g.acted, sizeof d.g.acted);
        mix(d.g.counter.data(), d.g.counter.size());
#ifdef __AES__
        a = _mm_aesenc_si128(a, b);
        for (int i = 0; i < 3; ++i) a = _mm_aesenc_si128(a, _mm_setzero_si128());
        return _mm_cvtsi128_si64(a);
#else
        return h;
#endif
    }

    // The best sequence of moves up to the next unknown card.
    std::vector<int> plan(const Deal& start) {
        struct Step { int parent, move; };
        struct Item { Deal d; int step; double value; };
        std::vector<Step> steps{{-1, -1}};
        std::vector<Item> layer{{start, 0, 0}}, next;
        std::unordered_set<uint64_t> seen;
        int best_step = -1;
        double best_value = -1e30;
        while (!layer.empty()) {
            next.clear();
            for (const Item& at : layer) {
                deal_moves(at.d, moves);
                for (int m : moves) {
                    // Sales in one order only.
                    if (m >= kSell && at.d.phase == Phase::Act && at.step && steps[at.step].move > m) continue;
                    Deal child = at.d;
                    deal_play(child, m);
                    if (!seen.insert(hash(child)).second) continue;
                    double v = value(child);
                    const bool leaf = child.phase == Phase::Reveal || child.phase == Phase::Over;
                    if (leaf && v <= best_value) continue;
                    if (!leaf && static_cast<int>(next.size()) >= 4 * o.width) {
                        std::nth_element(next.begin(), next.begin() + o.width, next.end(),
                                         [](const Item& a, const Item& b) { return a.value > b.value; });
                        next.resize(o.width);
                    }
                    steps.push_back({at.step, m});
                    if (leaf) best_value = v, best_step = static_cast<int>(steps.size()) - 1;
                    else next.push_back({child, static_cast<int>(steps.size()) - 1, v});
                }
            }
            if (static_cast<int>(next.size()) > o.width) {
                std::nth_element(next.begin(), next.begin() + o.width, next.end(),
                                 [](const Item& a, const Item& b) { return a.value > b.value; });
                next.resize(o.width);
            }
            std::swap(layer, next);
        }
        found = best_value;
        std::vector<int> path;
        for (int s = best_step; steps[s].parent >= 0; s = steps[s].parent) path.push_back(steps[s].move);
        std::reverse(path.begin(), path.end());
        return path;
    }

    // Every position up to the next unknown card, each once whatever the order of moves, and without
    // those that another one beats (Amounts). Only the end points (a draw, or the end of the
    // generation) are scored. Empty if there are more than o.full positions.
    std::vector<int> full(const Deal& start) {
        struct Node { int parent; int move; };
        struct Open { Deal d; int node; bool selling; };
        thread_local std::vector<Node> nodes;
        thread_local std::vector<Open> open;
        Endpoints ends;
        thread_local Seen seen;
        nodes.assign(1, {-1, -1}), open.clear(), seen.clear(o.full);
        open.push_back({start, 0, true});
        seen.add(hash(start, false), Amounts(start));
        auto clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
        const double t0 = clock();
        ++stats.searches;
        while (!open.empty()) {
            const Open at = open.back();
            open.pop_back();
            if (seen.beaten[at.node]) continue;  // found since
            deal_moves(at.d, moves);
            for (int m : moves) {
                // Sales come first, in one order: money sooner never hurts, and the hand does not
                // grow before the next draw.
                const bool sale = m >= kSell && at.d.phase == Phase::Act;
                if (sale && (!at.selling || nodes[at.node].move > m)) continue;
                Deal next = at.d;
                deal_play(next, m);
                const uint64_t key = hash(next, false);
                const int id = static_cast<int>(nodes.size());
                if (!seen.add(key, Amounts(next))) continue;
                if (id >= o.full) {
                    ++stats.over;
                    stats.grow += clock() - t0;
                    return {};
                }
                nodes.push_back({at.node, m});
                if (next.phase == Phase::Act || next.phase == Phase::Discard)
                    open.push_back({next, id, at.selling && (sale || at.d.phase == Phase::Discard)});
                else
                    ends.add(next, id);
            }
        }
        stats.ends += ends.list.size();
        std::erase_if(ends.list, [&](const Endpoints::End& e) { return seen.beaten[e.node]; });
        const double t1 = clock();
        thread_local std::vector<double> scores;
        values(static_cast<int>(ends.list.size()), [&](int i) -> const Deal& { return ends[i]; }, scores);
        int best = -1;
        double best_value = -1e30;
        for (size_t i = 0; i < ends.list.size(); ++i) {
            const double v = scores[i] + jitter();
            if (v > best_value) best_value = v, best = ends.list[i].node;
        }
        if (plans) {
            std::vector<int> order(ends.list.size());
            std::iota(order.begin(), order.end(), 0);
            const size_t n = std::min<size_t>(order.size(), 6);
            std::partial_sort(order.begin(), order.begin() + n, order.end(), [&](int a, int b) { return scores[a] > scores[b]; });
            for (size_t k = 0; k < n; ++k) {
                Plan plan{{}, scores[order[k]], ends[order[k]]};
                for (int at = ends.list[order[k]].node; nodes[at].parent >= 0; at = nodes[at].parent) plan.moves.push_back(nodes[at].move);
                std::reverse(plan.moves.begin(), plan.moves.end());
                plans->push_back(std::move(plan));
            }
        }
        if (kept_ends) for (size_t i = 0; i < ends.list.size(); ++i) kept_ends->push_back(ends[i]);
        stats.positions += nodes.size(), stats.scored += ends.list.size();
        stats.grow += t1 - t0, stats.score += clock() - t1;
        found = best_value;
        std::vector<int> path;
        for (int n = best; nodes[n].parent >= 0; n = nodes[n].parent) path.push_back(nodes[n].move);
        std::reverse(path.begin(), path.end());
        return path;
    }

    // Plays a deal to the end; calls see(position) for each position reached that the net scores,
    // and say(text) with what happens.
    template <class See, class Say>
    Deal play_out(uint64_t seed, See see, Say say) {
        const Setup setup = shuffle_setup(seed);
        Deal best;
        CardSet take;
        double best_value = -1e30;
        for (Corp corp : setup.corps) {
            Deal d = new_deal(setup, corp);
            reveal(d, setup.deck);
            auto [v, cards_taken] = best_choice(d);
            if (o.random > 0 && corp == setup.corps[1] && rng() % 10 == 0) v = 1e30;  // see every corporation
            if (v > best_value) best_value = v, best = d, take = cards_taken;
        }
        Deal d = best;
        auto bought = [&](const Deal& from, const CardSet& set) {
            std::string text = from.price ? "buys" : "keeps";
            for (int i = 0; i < kMaxCards; ++i)
                if (from.offer[i]) text += std::string(set[i] ? "  [" : "  (") + cards()[i].name + (set[i] ? "]" : ")");
            say(d, text);
        };
        bought(d, take);
        choose(d, take);
        see(d);
        finish(d, setup.deck, see, say, bought);
        return d;
    }

    // Plays on from any position to the end.
    template <class See, class Say, class Bought>
    void finish(Deal& d, const std::array<uint8_t, kMaxCards>& deck, See see, Say say, Bought bought) {
        while (d.phase != Phase::Over) {
            if (d.phase == Phase::Reveal) {
                reveal(d, deck);
                continue;
            }
            if (d.phase == Phase::Choose) {
                auto set = best_choice(d).second;
                bought(d, set);
                choose(d, set);
                see(d);
                continue;
            }
            std::vector<int> path;
            if (o.full > 0) path = full(d);
            if (path.empty() && o.width > 0) path = plan(d);
            else if (path.empty()) path = {greedy(d)};
            for (int m : path) {
                say(d, deal_move_name(m));
                deal_play(d, m);
                see(d);
            }
        }
    }
};

template <class F>
void parallel(int n, int threads, F f) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] { for (int i; (i = next++) < n;) f(i); });
    for (auto& t : pool) t.join();
}

// ---------------------------------------------------------------- modes

struct Result { int missing, vp, money; };
Result result(const Deal& d) { return {d.g.s.steps_left(), deal_vp(d), d.g.s.money}; }

int selfplay(const Net* net, const Options& o) {
    struct Table {
        std::vector<int32_t> end;
        std::vector<int32_t> game;
        std::vector<int16_t> index;
        std::vector<uint16_t> value;  // half precision
        std::vector<int16_t> missing, points, money;
        std::vector<uint8_t> done;    // Mars already terraformed in this position
    };
    std::vector<Table> tables(o.threads);
    std::atomic<int> thread_id{0}, won{0};
    std::atomic<long> missing{0}, points{0};
    parallel(o.games, o.threads, [&](int i) {
        thread_local int id = thread_id++;
        thread_local Features x;
        Table& t = tables[id];
        const uint64_t seed = o.seed + i;
        Player p(net, o, seed * 7919 + 13);
        std::mt19937 pick(static_cast<unsigned>(seed));
        const size_t first = t.end.size();
        const Result r = result(p.play_out(seed, [&](const Deal& at) {
            if (at.phase == Phase::Over || pick() > o.keep * 4294967295.0) return;
            features(at, x);
            t.index.insert(t.index.end(), x.index.begin(), x.index.begin() + x.count);
            for (int k = 0; k < x.count; ++k) t.value.push_back(_cvtss_sh(x.value[k], 0));
            t.end.push_back(static_cast<int32_t>(t.index.size()));
            t.done.push_back(at.terraformed());
            t.game.push_back(static_cast<int32_t>(seed & 0x7fffffff));
        }, [](const Deal&, const std::string&) {}));
        const size_t n = t.end.size() - first;
        t.missing.insert(t.missing.end(), n, r.missing);
        t.points.insert(t.points.end(), n, r.vp);
        t.money.insert(t.money.end(), n, std::min(r.money, 300));
        won += !r.missing, missing += r.missing, points += r.vp;
    });
    std::ofstream out(o.out + ".tmp", std::ios::binary);
    int64_t n = 0, nx = 0;
    for (Table& t : tables) {
        for (auto& e : t.end) e += static_cast<int32_t>(nx);
        n += t.end.size(), nx += t.index.size();
    }
    out.write(reinterpret_cast<char*>(&n), 8), out.write(reinterpret_cast<char*>(&nx), 8);
    auto put = [&](auto member) {
        for (Table& t : tables) out.write(reinterpret_cast<const char*>((t.*member).data()), (t.*member).size() * sizeof((t.*member)[0]));
    };
    put(&Table::end), put(&Table::game), put(&Table::index), put(&Table::value), put(&Table::missing), put(&Table::points);
    put(&Table::money), put(&Table::done);
    out.close();
    if (!out || std::rename((o.out + ".tmp").c_str(), o.out.c_str())) return 1;
    std::printf("selfplay: %d games, won %.1f%%, missing %.2f, VP %.1f, %ld positions\n", o.games, 100.0 * won / o.games,
                double(missing) / o.games, double(points) / o.games, long(n));
#ifdef WITH_GPU
    if (g_gpu) std::printf("  %s\n", g_gpu->report().c_str());
#endif
    return 0;
}

int eval(const Net* net, const Options& o) {
    std::vector<Result> results(o.games);
    std::vector<int> corp(o.games);
    std::atomic<long> evaluations{0};
    Player::Stats all;
    std::mutex lock;
    parallel(o.games, o.threads, [&](int i) {
        Player p(net, o, o.seed + i);
        const Deal d = p.play_out(o.seed + i, [](const Deal&) {}, [](const Deal&, const std::string&) {});
        results[i] = result(d);
        corp[i] = static_cast<int>(d.g.s.corp);
        evaluations += p.evaluations;
        std::lock_guard<std::mutex> hold(lock);
        all.searches += p.stats.searches, all.over += p.stats.over, all.positions += p.stats.positions, all.ends += p.stats.ends;
        all.scored += p.stats.scored, all.grow += p.stats.grow, all.score += p.stats.score;
    });
    int won = 0;
    double missing = 0, vp = 0;
    std::array<std::array<int, 2>, 12> by{};
    std::map<int, int> histogram;
    for (int i = 0; i < o.games; ++i) {
        const bool win = !results[i].missing;
        won += win, missing += results[i].missing, vp += win * results[i].vp, ++histogram[results[i].missing];
        ++by[corp[i]][0], by[corp[i]][1] += win;
    }
    const double p = double(won) / o.games;
    std::printf("eval: won %.2f%% +- %.2f of %d, score %.2f, missing %.3f, VP when won %.1f, %ld evaluations per game\n  missing", 100 * p,
                100 * std::sqrt(p * (1 - p) / o.games), o.games, vp / o.games, missing / o.games, vp / std::max(won, 1), evaluations / o.games);
    for (auto [t, n] : histogram) if (t <= 12) std::printf(" %d:%.1f%%", t, 100.0 * n / o.games);
    std::printf("\n ");
    for (int c = 0; c < 12; ++c)
        if (by[c][0]) std::printf(" %s %d%% of %d,", corp_name(static_cast<Corp>(c)), 100 * by[c][1] / by[c][0], by[c][0]);
    std::printf("\n");
#ifdef WITH_GPU
    if (g_gpu) std::printf("  %s\n", g_gpu->report().c_str());
#endif
    if (all.searches)
        std::printf("  full search per game: %.1f searches, %.2f over the limit, %.0f positions, %.0f end points, %.0f scored; ms: tree with dominance %.1f, net %.1f\n",
                    double(all.searches) / o.games, double(all.over) / o.games, double(all.positions) / o.games, double(all.ends) / o.games,
                    double(all.scored) / o.games, 1e3 * all.grow / o.games, 1e3 * all.score / o.games);
    if (!o.out.empty()) {
        std::ofstream out(o.out);
        for (int i = 0; i < o.games; ++i)
            out << o.seed + i << ' ' << corp[i] << ' ' << results[i].missing << ' ' << results[i].vp << ' ' << results[i].money << '\n';
    }
    return 0;
}

// The full search against plain recursion over every order of moves, on positions small enough:
// each end point the recursion reaches must be among those the search kept, or beaten by one.
int check(const Net* net, const Options& o) {
    std::atomic<long> compared{0}, ends{0}, kept_count{0}, missing{0}, mixed{0};
    parallel(o.games, o.threads, [&](int i) {
        Player p(net, o, o.seed + i), q(net, o, 1);
        if (!q.o.full) q.o.full = o.limit;  // otherwise every comparison would be skipped
        p.play_out(o.seed + i, [&](const Deal& at) {
            if (at.phase != Phase::Act && at.phase != Phase::Discard) return;
            std::unordered_map<uint64_t, std::vector<Amounts>> kept;
            std::vector<Deal> list;
            q.kept_ends = &list;
            if (q.full(at).empty()) return;
            for (const Deal& d : list) kept[Player::hash(d, false)].push_back(Amounts(d));
            long left = 20000, bad = 0, mix = 0, reached = 0;
            auto dive = [&](auto& self, const Deal& d) -> void {
                std::vector<int> all;
                deal_moves(d, all);
                for (int m : all) {
                    if (--left < 0) return;
                    Deal next = d;
                    deal_play(next, m);
                    if (next.phase == Phase::Act || next.phase == Phase::Discard) { self(self, next); continue; }
                    ++reached;
                    const Amounts have(next);
                    const auto& same = kept[Player::hash(next, false)];
                    if (std::any_of(same.begin(), same.end(), [&](const Amounts& a) { return a.covers(have); })) continue;
                    // The engine spends metal without waste first and wastes some only when money is
                    // short. A sale made late can thus waste a metal and keep its 1 M€: the search
                    // has the metal instead, which is worth more.
                    const bool metal = std::any_of(same.begin(), same.end(), [&](Amounts a) {
                        const int extra = a.v[2] - have.v[2] + a.v[3] - have.v[3], hand = at.hand.count();
                        a.v[1] += std::min(extra, hand);
                        return extra > 0 && a.covers(have);
                    });
                    ++(metal ? mix : bad);
                }
            };
            dive(dive, at);
            if (left < 0) return;
            ++compared, ends += reached, kept_count += list.size(), missing += bad, mixed += mix;
        }, [](const Deal&, const std::string&) {});
    });
    std::printf("check: %ld searches, %ld end points by brute force, %ld kept by the search, %ld with a metal wasted, %ld missing\n",
                compared.load(), ends.load(), kept_count.load(), mixed.load(), missing.load());
    return missing > 0 || compared == 0;
}

// Size of the full search at the first decision of each generation of played games.
int count(const Net* net, const Options& o) {
    struct Row { int generation, cards, money; long positions, scored; };
    std::vector<Row> rows;
    std::mutex lock;
    parallel(o.games, o.threads, [&](int i) {
        Player p(net, o, o.seed + i), q(net, o, 1);
        q.o.full = o.limit;
        int last = 0;
        p.play_out(o.seed + i, [&](const Deal& at) {
            if (at.phase != Phase::Act || at.generation() == last) return;
            last = at.generation();  // the first position after buying
            q.stats = {};
            q.full(at);
            std::lock_guard<std::mutex> hold(lock);
            rows.push_back({last, int(at.hand.count()), at.g.s.money, q.stats.over ? o.limit : q.stats.positions, q.stats.scored});
        }, [](const Deal&, const std::string&) {});
    });
    std::printf("gen  hand  M€   positions: median      90%%     99%%  over %d    scored: median\n", o.limit);
    for (int g = 1; g <= kLastGeneration; ++g) {
        std::vector<long> a, b;
        double hand = 0, money = 0;
        for (const Row& r : rows) if (r.generation == g) a.push_back(r.positions), b.push_back(r.scored), hand += r.cards, money += r.money;
        if (a.empty()) continue;
        std::sort(a.begin(), a.end()), std::sort(b.begin(), b.end());
        const size_t n = a.size();
        const double over = 100.0 * std::count_if(a.begin(), a.end(), [&](long x) { return x >= o.limit; }) / n;
        std::printf("%3d  %4.1f  %3.0f  %17ld %8ld %7ld  %8.1f%%  %15ld\n", g, hand / n, money / n, a[n / 2], a[n * 9 / 10], a[n * 99 / 100], over, b[n / 2]);
    }
    return 0;
}

#include "advisor.hpp"

int show(const Net* net, const Options& o) {
    Player p(net, o, o.seed);
    int generation = 0;
    Deal d = p.play_out(o.seed, [](const Deal&) {}, [&](const Deal& at, const std::string& text) {
        const State& s = at.g.s;
        if (at.generation() != generation) {
            generation = at.generation();
            if (generation == 1) std::printf("%s\n", corp_name(s.corp));
            std::printf("\nGen %d  temp %d ox %d oceans %d TR %d | M€ %d (%+d) steel %d (%+d) ti %d (%+d) plants %d (%+d) energy %d (%+d) heat %d (%+d)\n",
                        generation, -30 + 2 * s.temp, s.oxygen, s.oceans, s.tr, s.money, s.money_prod, s.steel, s.steel_prod,
                        s.titanium, s.titanium_prod, s.plants, s.plant_prod, s.energy, s.energy_prod, s.heat, s.heat_prod);
        }
        std::printf("  %s\n", text.c_str());
        if (net && text == "pass") {
            Deal after = at;
            deal_play(after, kPass);
            if (after.phase != Phase::Over) {
                const auto out = net->evaluate(after);
                std::printf("  -> win %.0f%%, missing %.1f, VP %.0f\n", 100 * out[Win], out[Missing], out[Points]);
            }
        }
    });
    const Result r = result(d);
    std::printf("\n%s; missing %d, VP %d, M€ %d\n", r.missing ? "lost" : "won", r.missing, r.vp, r.money);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return std::fprintf(stderr, "see the top of src/solo.cpp\n"), 2;
    Options o;
    bool gpu = false;
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--games") o.games = std::stoi(v);
        else if (k == "--width") o.width = std::stoi(v);
        else if (k == "--gpu") gpu = v == "1";
        else if (k == "--full") o.full = std::stoi(v);
        else if (k == "--vp") o.vp = std::stod(v);
        else if (k == "--buy") o.buy = std::stoi(v);
        else if (k == "--threads") o.threads = std::stoi(v);
        else if (k == "--seed") o.seed = std::stoull(v);
        else if (k == "--missing") o.missing = std::stod(v);
        else if (k == "--noise") o.noise = std::stod(v);
        else if (k == "--random") o.random = std::stod(v);
        else if (k == "--limit") o.limit = std::stoi(v);
        else if (k == "--keep") o.keep = std::stod(v);
        else if (k == "--weights") o.weights = v;
        else if (k == "--out") o.out = v;
        else return std::fprintf(stderr, "unknown option %s\n", k.c_str()), 2;
    }
    if (o.games < 1 || o.threads < 1 || o.full < 0 || o.width < 0 || o.limit < 1)
        return std::fprintf(stderr, "games, threads and limit must be positive, full and width nonnegative\n"), 2;
    if (o.full && !o.width) o.width = 30;
    Net net;
    if (!o.weights.empty() && !net.load(o.weights)) return std::fprintf(stderr, "cannot load %s\n", o.weights.c_str()), 1;
    const Net* use = o.weights.empty() ? nullptr : &net;
#ifdef WITH_GPU
    std::unique_ptr<GpuValue> on_gpu;
    if (gpu) on_gpu = std::make_unique<GpuValue>(o.weights), g_gpu = on_gpu.get();
#else
    if (gpu) return std::fprintf(stderr, "--gpu needs build/solo_gpu\n"), 2;
#endif
    const std::string mode = argv[1];
    if (mode == "selfplay") return selfplay(use, o);
    if (mode == "eval") return eval(use, o);
    if (mode == "advise") return advise(use, o);
    if (mode == "check") return check(use, o);
    if (mode == "count") return count(use, o);
    if (mode == "show") return show(use, o);
    return 2;
}
