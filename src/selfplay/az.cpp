// AlphaZero-style search for the solo card game.
//
//   az selfplay --games N --sims S [--weights W] [--out data.bin] [--threads T]
//   az imitate --games N --width W --out data.bin   (warm-start data from beam search)
//   az beam --width W [--corp C] [--weights W --rank policy|value --lambda L]
//   az import games.txt line files...              (saved lines to the games format)
//   az search --jobs jobs.txt --weights W --games-out games.txt --out values.bin
//   az export --games-in games.txt --out policy.bin
//   az lines --games-in games.txt --out folder
// The last four belong to train/alpha.py, which describes the files.
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "../game/cardgame.hpp"
#include "../inference/gpu_net.hpp"

using namespace mars;

#ifndef WITH_GPU  // never made without --gpu, but the class must be complete
struct GpuNet::Impl {};
GpuNet::~GpuNet() {}
void GpuNet::run(GpuRequest&) {}
#endif

namespace {

// ---------------------------------------------------------------- features

constexpr int kScalar = 64;
constexpr int kFeatures = kScalar + 3 * kMaxCards;
struct Feature { int16_t index; float value; };

// The non-zero features, in increasing order of index.
struct Features {
    std::array<Feature, kFeatures> data;
    int count = 0;
    void push_back(Feature f) { data[count++] = f; }
    const Feature* begin() const { return data.data(); }
    const Feature* end() const { return data.data() + count; }
};

void features(const Game& g, Features& out) {
    const State& s = g.s;
    out.count = 0;
    int i = 0;
    auto add = [&](float v) {
        if (v != 0) out.push_back({static_cast<int16_t>(i), v});
        ++i;
    };
    add(1);
    add(s.temp / 19.f); add(s.oxygen / 14.f); add(s.oceans / 9.f); add(s.steps_left() / 42.f);
    add(s.generation / 30.f); add(s.tr / 60.f);
    add(s.money / 50.f); add(s.steel / 10.f); add(s.titanium / 10.f); add(s.plants / 10.f);
    add(s.energy / 8.f); add(s.heat / 16.f);
    add(s.money_prod / 20.f); add(s.steel_prod / 5.f); add(s.titanium_prod / 5.f);
    add(s.plant_prod / 8.f); add(s.energy_prod / 8.f); add(s.heat_prod / 10.f);
    add(std::popcount(s.greeneries) / 12.f); add(std::popcount(s.cities) / 6.f);
    add(s.hand / 10.f); add(g.bought / 10.f); add(g.drawn / 100.f);
    add(g.research); add(g.indentured); add(g.special_design); add(s.tr_raised); add(s.unmi_used);
    add(g.events / 10.f);
    for (int t = 0; t < kTags; ++t) add(g.tags[t] / 6.f);
    for (int c = 0; c < static_cast<int>(Corp::Count); ++c) add(static_cast<int>(s.corp) == c);
    i = kScalar;
    for (const auto* set : {&g.played, &g.used}) {
        for (size_t c = set->_Find_first(); c < kMaxCards; c = set->_Find_next(c))
            out.push_back({static_cast<int16_t>(i + c), 1.f});
        i += kMaxCards;
    }
    static_assert(kMaxCards % 8 == 0);
    const bool any_acted = g.acted.any();
    for (int c = 0; c < kMaxCards; c += 8) {  // almost all are zero
        uint64_t eight;
        std::memcpy(&eight, &g.counter[c], 8);
        if (!eight && !any_acted) continue;
        for (int k = c; k < c + 8; ++k)
            if (g.acted[k] || g.counter[k])
                out.push_back({static_cast<int16_t>(i + k), g.acted[k] ? 1.f : g.counter[k] / 4.f});
    }
}

std::vector<Feature> sample_features(const Game& g) {
    Features x;
    features(g, x);
    return {x.begin(), x.end()};
}

// ---------------------------------------------------------------- network

// Finishing times: generations 4 to 15, each cut in four by how much of the planet was
// still missing when the last generation began (see finishing_time()).
constexpr int kFirstTime = 3, kTimeParts = 4, kTimes = 48;
constexpr int kLastGeneration = kFirstTime + kTimes / kTimeParts;

// output = bias + sum of value * row over the inputs, for rows of kHidden weights stored in
// blocks of kBlock outputs: [block][input][kBlock]. A block's sums stay in registers.
constexpr int kHidden = 256, kBlock = 64;
struct Input { int row; float value; };
void accumulate(const float* bias, const std::vector<float>& weights, int rows, const Input* in, int n, float* out) {
    typedef float V __attribute__((vector_size(32), aligned(4), may_alias));
    constexpr int kParts = kBlock / 8;
    for (int block = 0; block < kHidden; block += kBlock) {
        const float* w = &weights[static_cast<size_t>(block) * rows];
        V sum[kParts];
        for (int k = 0; k < kParts; ++k) sum[k] = *reinterpret_cast<const V*>(bias + block + 8 * k);
        for (int i = 0; i < n; ++i) {
            const V* row = reinterpret_cast<const V*>(w + static_cast<size_t>(in[i].row) * kBlock);
            #pragma GCC unroll 8
            for (int k = 0; k < kParts; ++k) sum[k] += in[i].value * row[k];
        }
        for (int k = 0; k < kParts; ++k) *reinterpret_cast<V*>(out + block + 8 * k) = sum[k];
    }
}
// start + a * b, for kHidden values: four sums, so that no add waits for the one before.
float dot(float start, const float* a, const float* b) {
    typedef float V __attribute__((vector_size(32), aligned(4), may_alias));
    V sum[4] = {};
    for (int i = 0; i < kHidden; i += 32)
        #pragma GCC unroll 4
        for (int k = 0; k < 4; ++k)
            sum[k] += *reinterpret_cast<const V*>(a + i + 8 * k) * *reinterpret_cast<const V*>(b + i + 8 * k);
    V all = (sum[0] + sum[1]) + (sum[2] + sum[3]);
    for (int k = 0; k < 8; ++k) start += all[k];
    return start;
}
std::vector<float> blocked(const std::vector<float>& w, int rows) {
    std::vector<float> out(w.size());
    for (int r = 0; r < rows; ++r)
        for (int j = 0; j < kHidden; ++j)
            out[static_cast<size_t>(j / kBlock * kBlock) * rows + r * kBlock + j % kBlock] =
                w[static_cast<size_t>(r) * kHidden + j];
    return out;
}

struct Net {
    int hidden = 0;
    // A net that never saw the late cards has random opinions on them. Their moves
    // then get this fixed probability and are left out of the softmax (0: off).
    float late_prior = 0;
    std::vector<float> w1, b1, w2, b2, wp, bp, wv, bv;  // w1, w2 are blocked(), wp [move][hidden]
    // Newer nets predict a distribution over the finishing time and the VP instead of wv.
    std::vector<float> wt, bt, ws, bs;  // wt is [hidden][class]
    bool timed() const { return !wt.empty(); }

    bool load(const char* path) {
        std::ifstream in(path, std::ios::binary);
        int32_t dims[3], version = 0;
        if (!in.read(reinterpret_cast<char*>(dims), sizeof dims)) return false;
        if (dims[0] == -2) {  // newer nets: marker, number of time classes, then as before
            if (dims[1] != kTimes) return false;
            version = 2;
            dims[0] = dims[2];
            if (!in.read(reinterpret_cast<char*>(dims + 1), 2 * sizeof(int32_t))) return false;
        }
        if (dims[0] != kFeatures || dims[2] != kMoves) return false;
        hidden = dims[1];
        if (hidden != kHidden) return false;
        auto read = [&](std::vector<float>& v, size_t n) {
            v.resize(n);
            in.read(reinterpret_cast<char*>(v.data()), n * sizeof(float));
        };
        size_t h = hidden;
        read(w1, kFeatures * h); read(b1, h);
        read(w2, h * h); read(b2, h);
        w1 = blocked(w1, kFeatures), w2 = blocked(w2, kHidden);
        read(wp, h * kMoves); read(bp, kMoves);
        std::vector<float> by_input = std::move(wp);  // stored as [hidden][move]
        wp.resize(h * kMoves);
        for (size_t i = 0; i < h; ++i)
            for (size_t m = 0; m < kMoves; ++m) wp[m * h + i] = by_input[i * kMoves + m];
        if (version == 2) {
            read(wt, h * kTimes);
            read(bt, kTimes); read(ws, h); read(bs, 1);
            wv.assign(h, 0), bv.assign(1, 0);
            return bool(in);
        }
        read(wv, h); read(bv, 1);
        double size = 0;  // of the late cards' policy weights; about 0.5 untrained, 8 trained
        for (int m = kPlay + kFirstLateCard; m < kPlay + kMaxCards; ++m) {
            double sum = 0;
            for (size_t i = 0; i < h; ++i) sum += wp[m * h + i] * wp[m * h + i];
            size += std::sqrt(sum) / (kMaxCards - kFirstLateCard);
        }
        late_prior = size < 1 ? 0.05f : 0;
        return bool(in);
    }

    static bool late(int move) {
        if (move < kPlay) return false;
        if (move >= kUse) return (move - kUse) / 2 >= kFirstLateCard;
        int id = (move - kPlay) % kMaxCards;
        return id >= kFirstLateCard || (move >= kPlayAlt && copies(id));
    }

    // The kHidden activations of the last hidden layer.
    void trunk(const Game& g, float* b) const {
        thread_local Features x;
        std::array<Input, kFeatures> in;
        alignas(32) std::array<float, kHidden> a;
        features(g, x);
        int n = 0;
        for (Feature f : x) {
            if (late_prior > 0 && f.index >= kScalar && (f.index - kScalar) % kMaxCards >= kFirstLateCard) continue;
            in[n++] = {f.index, f.value};
        }
        accumulate(b1.data(), w1, kFeatures, in.data(), n, a.data());
        n = 0;
        for (int i = 0; i < kHidden; ++i) {
            in[n] = {i, a[i]};
            n += a[i] > 0;
        }
        accumulate(b2.data(), w2, kHidden, in.data(), n, b);
        for (int i = 0; i < kHidden; ++i) b[i] = std::max(b[i], 0.f);
    }

    // Predicted finishing time in generations, averaged over the best quarter of the
    // distribution (as AlphaTensor does), and the predicted VP.
    std::pair<float, float> finish(const float* b) const {
        typedef float V __attribute__((vector_size(32), aligned(4), may_alias));
        constexpr int kParts = kTimes / 8;
        static_assert(kTimes % 8 == 0);
        std::array<float, kTimes> p;
        V sum_of[kParts];
        for (int k = 0; k < kParts; ++k) sum_of[k] = *reinterpret_cast<const V*>(&bt[8 * k]);
        for (int i = 0; i < kHidden; ++i) {
            if (b[i] <= 0) continue;
            const V* row = reinterpret_cast<const V*>(&wt[static_cast<size_t>(i) * kTimes]);
            #pragma GCC unroll 8
            for (int k = 0; k < kParts; ++k) sum_of[k] += b[i] * row[k];
        }
        std::memcpy(p.data(), sum_of, sizeof p);
        const float highest = *std::max_element(p.begin(), p.end()), vp = dot(bs[0], b, ws.data());
        float total = 0;
        for (float& x : p) total += x = std::exp(x - highest);
        float left = 0.25f, sum = 0;
        for (int t = 0; t < kTimes && left > 0; ++t) {
            float take = std::min(left, p[t] / total);
            sum += take * t, left -= take;
        }
        return {kFirstTime + (sum / (0.25f - left) + 0.5f) / kTimeParts, 100 * vp};
    }

    // Policy priors over `moves` and the value in [0, 1].
    float evaluate(const Game& g, const std::vector<int>& moves, std::vector<float>& priors) const {
        std::array<float, kHidden> b;
        trunk(g, b.data());
        return evaluate(b.data(), moves, priors);
    }
    float evaluate(const float* b, const std::vector<int>& moves, std::vector<float>& priors) const {
        priors.resize(moves.size());
        float highest = -1e30f, total = 0, value = bv[0];
        for (size_t m = 0; m < moves.size(); ++m) {
            if (late_prior > 0 && late(moves[m])) continue;
            const float logit = dot(bp[moves[m]], b, &wp[static_cast<size_t>(moves[m]) * hidden]);
            priors[m] = logit;
            highest = std::max(highest, logit);
        }
        for (size_t m = 0; m < moves.size(); ++m)
            if (!(late_prior > 0 && late(moves[m]))) total += priors[m] = std::exp(priors[m] - highest);
        for (size_t m = 0; m < moves.size(); ++m)
            priors[m] = late_prior > 0 && late(moves[m]) ? late_prior : priors[m] / total;
        for (int i = 0; i < hidden; ++i) value += b[i] * wv[i];
        return 1.f / (1.f + std::exp(-value));
    }
};

GpuNet* g_gpu = nullptr;  // with --gpu 1 (build/alpha_gpu): evaluates whole layers

// The last hidden layer (kHidden values) and, for newer nets, finish() of n positions.
template <class Position>
void evaluate_all(const Net& net, int n, Position position, float* hidden, std::pair<float, float>* finish) {
    if (!g_gpu) {
        for (int i = 0; i < n; ++i) {
            net.trunk(position(i), hidden + static_cast<size_t>(i) * kHidden);
            if (finish) finish[i] = net.finish(hidden + static_cast<size_t>(i) * kHidden);
        }
        return;
    }
    thread_local GpuRequest r;
    thread_local std::vector<float> out;
    thread_local Features x;
    for (int from = 0; from < n; from += r.count) {
        r.count = 0;
        r.at.clear(), r.value.clear();
        // Full rows only, and never more entries than the GPU's input buffer takes.
        for (int most = std::min(4096, n - from); r.count < most && r.at.size() + kFeatures <= kMaxGpuEntries; ++r.count) {
            features(position(from + r.count), x);
            for (Feature f : x) r.at.push_back(r.count * kFeatures + f.index), r.value.push_back(f.value);
        }
        if (out.size() < 2u * r.count) out.resize(2 * r.count);
        r.hidden = hidden + static_cast<size_t>(from) * kHidden, r.finish = out.data();
        g_gpu->run(r);
        for (int i = 0; finish && i < r.count; ++i)
            finish[from + i] = {kFirstTime + (out[2 * i] + 0.5f) / kTimeParts, 100 * out[2 * i + 1]};
    }
}

// ---------------------------------------------------------------- values

// Rough worth of a position in M€ terms; larger means closer to finishing.
using Weights = std::array<double, 13>;
constexpr Weights kWeights = {18.0, 1.0, 1.6, 2.6, 1.8, 2.5, 5.5, 8.0, 14.0, 7.0, 9.0, 3.5, 2.0};

int card_id(const std::string& name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (name == cards()[i].name) return static_cast<int>(i);
    return -1;
}

// Experiments: a card that must be the first play of some generation, and
// credit for the plants Arctic Algae will still bring (2 per ocean left).
int g_force = -1, g_force_generation = 1;
bool g_potential = false;
// Cards to play in this order, each as soon as its generation starts: (card, generation).
thread_local std::vector<std::pair<int, int>> g_plan;
// Cards the ranking favours once in play: (card, credit in M€). When to play them, if at
// all, is left to the search.
thread_local std::vector<std::pair<int, int>> g_like;
bool g_loose = false;  // plan cards in any order, but before their generation ends
// Extra credit per science tag, up to seven (what Anti-Gravity Technology needs).
double g_science = 0;
// Value metal at what it pays for (Advanced Alloys, PhoboLog) instead of a flat rate.
bool g_metal = false;

// Ranking for a chosen finishing generation (0: off). Income, production and lasting card
// effects are then worth what they still bring by that generation.
thread_local int g_target = 0;
double g_engine = 1;  // scales the credit for lasting card effects
double g_floor = 1e-4;  // added to the net's probabilities: limits how much it can hold against a move
double g_growth = 1;  // what 1 M€ now is worth in M€ one generation later, if invested

// Cards played per generation after the first, averaged over the 289 saved games that finish in 7.
constexpr double kPlays = 4.6, kEvents = 2.1, kSpaceEvents = 1.4;
constexpr std::array<double, kTags> kTagPlays = {0.5, 0.4, 1.8, 1.15, 0.2, 0, 0, 1.0, 0.1, 0.05};

// What lasting effects bring per generation, in M€.
struct Lasting {
    std::array<double, kMaxCards> effect{}, action{};
    std::bitset<kMaxCards> any;
    Lasting() {
        constexpr std::array<double, kResources> stock = {1, 1.8, 2.5, 2.6, 1.6, 1.6};
        constexpr double kStep = 18, kCard = 3;
        for (int i = 0; i < kMaxCards; ++i) {
            const Card& c = cards()[i];
            effect[i] = c.discount * (c.discount_tag < 0 ? kPlays : kTagPlays[c.discount_tag]);
            effect[i] += c.steel_value * 1.0 + c.titanium_value * 1.0;  // about one metal of each per generation
            for (const CardAction& a : c.actions) {
                // Counters are worth their share of what the card trades them for.
                double value = kStep * (a.temperature + a.oxygen + a.ocean) + 7 * a.tr + kCard * a.draw;
                for (int res = 0; res < kResources; ++res) value += stock[res] * (a.stock[res] - a.spend[res]);
                if (a.need_counter) value /= 1 + a.need_counter;
                action[i] = std::max(action[i], value);
            }
            any[i] = effect[i] > 0 || action[i] > 0;
        }
        effect[card_id("Media Group")] += 3 * kEvents;
        effect[card_id("Optimal Aerobraking")] += (3 + 3 * 1.6) * kSpaceEvents;
        effect[card_id("Olympus Conference")] += kCard / 2 * kTagPlays[Science];
        any[card_id("Media Group")] = any[card_id("Optimal Aerobraking")] = any[card_id("Olympus Conference")] = true;
    }
};

double targeted(const Game& g, const Weights& w) {
    static const Lasting lasting;
    static const int algae = card_id("Arctic Algae");
    const State& s = g.s;
    // Production phases left, and generations of play left (this one in part).
    const double phases = std::max(g_target - s.generation, s.generation > g_target ? 1 : 0);
    const double plays = phases + (g.research ? 1 : 0.5);
    // In M€ of the target generation: money now, and 1 M€ in each later generation.
    const double now = std::pow(g_growth, phases);
    double later = 0;
    for (int k = 0; k < phases; ++k) later += std::pow(g_growth, k);
    const double spending = later + now * (plays - phases);  // 1 M€ saved per generation of play
    double engine = 0;
    const auto in_play = g.played & lasting.any;
    for (size_t i = in_play._Find_first(); i < kMaxCards; i = in_play._Find_next(i))
        engine += lasting.effect[i] * spending + lasting.action[i] * (later + now * !g.acted[i]);
    if (g.played[algae]) engine += 2 * w[3] * (kMaxOceans - s.oceans) * 0.7;
    for (auto [id, credit] : g_like)
        if (cards()[id].type == Type::Event ? g.used[id] : g.played[id]) engine += credit;
    double heat = 0;  // only what still raises the temperature
    if (s.temp < kTempSteps)
        heat = std::min<double>(s.heat + s.energy + phases * s.heat_prod + std::max(phases - 1, 0.) * s.energy_prod,
                                8 * (kTempSteps - s.temp));
    return -w[0] * s.steps_left() + w[1] * (now * s.money + later * (s.tr + s.money_prod)) + w[2] * heat +
           w[3] * (s.plants + phases * s.plant_prod) + w[4] * (now * s.steel + later * s.steel_prod) +
           w[5] * (now * s.titanium + later * s.titanium_prod) + w[11] * now * s.hand + g_engine * engine;
}

double heuristic(const Game& g, const Weights& w = kWeights) {
    if (g_target) return targeted(g, w);
    static const int algae = card_id("Arctic Algae");
    static const std::vector<int> metal = [] {
        std::vector<int> ids;
        for (size_t i = 0; i < cards().size(); ++i)
            if (cards()[i].steel_value || cards()[i].titanium_value) ids.push_back(static_cast<int>(i));
        return ids;
    }();
    const double later = g_potential && g.played[algae] ? 2 * w[3] * (kMaxOceans - g.s.oceans) : 0;
    double liked = 0;
    for (auto [id, credit] : g_like)
        if (cards()[id].type == Type::Event ? g.used[id] : g.played[id]) liked += credit;
    const State& s = g.s;
    double steel_up = 1, titanium_up = 1;  // relative to the plain 2 and 3 M€
    if (g_metal) {
        double more_steel = 0, more_titanium = s.corp == Corp::PhoboLog;
        for (int id : metal) if (g.played[id])
            more_steel += cards()[id].steel_value, more_titanium += cards()[id].titanium_value;
        steel_up += more_steel / 2 + 0.1;
        titanium_up += more_titanium / 3 + 0.2;  // plain weight is 2.5 for 3 M€
    }
    bool warm = s.temp >= kTempSteps;
    double heat = warm ? 0 : std::min<int>(s.heat + s.energy, 8 * (kTempSteps - s.temp));
    double heat_prod = warm ? 0 : s.heat_prod + s.energy_prod;
    double income = s.tr + s.money_prod;
    return -w[0] * s.steps_left() + w[1] * s.money + w[2] * heat + w[3] * s.plants +
           w[4] * steel_up * s.steel + w[5] * titanium_up * s.titanium + w[6] * income + w[7] * heat_prod +
           w[8] * s.plant_prod + w[9] * steel_up * s.steel_prod + w[10] * titanium_up * s.titanium_prod + w[11] * s.hand +
           w[12] * g.played.count() + later + liked + g_science * std::min<int>(g.tags[Science], 7);
}

float outcome(const Game& g) {
    if (g.s.terraformed()) {
        int finish = g.s.generation - 1;
        float v = 0.3f + 0.7f * (31 - finish) / 24.f + score(g) / 5000.f;
        return std::min(v, 1.f);
    }
    return 0.25f * (42 - g.s.steps_left()) / 42.f;
}

// ---------------------------------------------------------------- search

struct Node {
    Game game;
    std::vector<int> moves;
    std::vector<float> priors, total;
    std::vector<int> visits;
    std::vector<int> child;  // index into the pool, -1 if not expanded
    float value = 0;
};

struct Search {
    const Net* net;
    int sims;
    std::mt19937 rng;
    std::vector<Node> pool;
    float low = 1e9f, high = -1e9f;  // value range in this tree, for normalising

    int expand(const Game& g) {
        Node n;
        n.game = g;
        n.moves = legal_moves(g);
        if (g.over) {
            n.value = outcome(g);
        } else {
            n.value = net->evaluate(g, n.moves, n.priors);
        }
        low = std::min(low, n.value);
        high = std::max(high, n.value);
        n.total.assign(n.moves.size(), 0);
        n.visits.assign(n.moves.size(), 0);
        n.child.assign(n.moves.size(), -1);
        pool.push_back(std::move(n));
        return static_cast<int>(pool.size()) - 1;
    }

    void simulate(int root) {
        std::vector<std::pair<int, int>> path;
        int node = root;
        float value;
        for (;;) {
            Node& n = pool[node];
            if (n.game.over) {
                value = n.value;
                break;
            }
            int parent_visits = 1;
            for (int v : n.visits) parent_visits += v;
            float scale = 1.25f * std::sqrt(static_cast<float>(parent_visits));
            int best = 0;
            float best_score = -1e30f;
            for (size_t m = 0; m < n.moves.size(); ++m) {
                // Unvisited moves start a little below the parent's estimate.
                float q = n.visits[m] ? n.total[m] / n.visits[m] : n.value;
                // Values differ only slightly between moves: rescale to the tree's range.
                q = (q - low) / std::max(high - low, 0.02f);
                float u = q + scale * n.priors[m] / (1 + n.visits[m]);
                if (u > best_score) best_score = u, best = static_cast<int>(m);
            }
            path.push_back({node, best});
            if (n.child[best] < 0) {
                Game next = n.game;
                play(next, n.moves[best]);
                int created = expand(next);  // may move the pool
                pool[path.back().first].child[best] = created;
                value = pool[created].value;
                break;
            }
            node = n.child[best];
        }
        for (auto [at, move] : path) {
            pool[at].visits[move] += 1;
            pool[at].total[move] += value;
        }
    }
};

struct Sample {
    std::vector<Feature> x;
    std::vector<std::pair<int16_t, float>> policy;
};

struct Played {
    Game final;
    std::vector<int> moves;
    std::vector<Sample> samples;
};

Played self_play(Corp corp, const Net* net, int sims, unsigned seed, bool noise) {
    Search search{net, sims, std::mt19937(seed), {}};
    Played result;
    Game g = new_card_game(corp);
    while (!g.over && result.moves.size() < 2000) {
        std::vector<int> moves = legal_moves(g);
        int move = moves[0];
        if (moves.size() > 1) {
            search.pool.clear();
            search.low = 1e9f, search.high = -1e9f;
            search.pool.reserve(sims + 2);
            int root = search.expand(g);
            if (noise) {
                std::gamma_distribution<float> gamma(10.f / moves.size(), 1.f);
                std::vector<float> d(moves.size());
                float total = 0;
                for (float& x : d) total += x = gamma(search.rng) + 1e-9f;
                auto& p = search.pool[root].priors;
                for (size_t i = 0; i < p.size(); ++i) p[i] = 0.75f * p[i] + 0.25f * d[i] / total;
            }
            for (int i = 0; i < sims; ++i) search.simulate(root);
            const Node& n = search.pool[root];
            // Sharpened visit counts: the move played and the training target.
            std::vector<double> weight(moves.size());
            double total = 0;
            int most = *std::max_element(n.visits.begin(), n.visits.end());
            for (size_t i = 0; i < moves.size(); ++i)
                total += weight[i] = std::pow(double(n.visits[i]) / most, 1.5);
            size_t pick = std::max_element(n.visits.begin(), n.visits.end()) - n.visits.begin();
            if (noise && g.s.generation <= 6) {
                double r = std::uniform_real_distribution<double>(0, total)(search.rng);
                for (pick = 0; pick + 1 < moves.size() && (r -= weight[pick]) > 0; ++pick) {}
            }
            move = moves[pick];
            Sample sample{sample_features(g), {}};
            for (size_t i = 0; i < moves.size(); ++i)
                sample.policy.push_back({static_cast<int16_t>(moves[i]), static_cast<float>(weight[i] / total)});
            result.samples.push_back(std::move(sample));
        }
        result.moves.push_back(move);
        play(g, move);
    }
    result.final = g;
    return result;
}

void write_samples(std::ofstream& out, const Played& p) {
    float z = outcome(p.final);
    auto put = [&](const auto& v) { out.write(reinterpret_cast<const char*>(&v), sizeof v); };
    for (const Sample& s : p.samples) {
        put(static_cast<int16_t>(s.x.size()));
        for (Feature f : s.x) put(f.index), put(f.value);
        put(static_cast<int16_t>(s.policy.size()));
        for (auto [move, prob] : s.policy) put(move), put(prob);
        put(z);
    }
}

// Replays a line from the start, checking each move is legal, and writes it out.
bool write_line(const std::string& path, Corp corp, const std::vector<int>& moves) {
    Game g = new_card_game(corp);
    std::string text = std::string("corporation: ") + corp_name(corp) + "\ngen 1:";
    for (int move : moves) {
        auto legal = legal_moves(g);
        if (std::find(legal.begin(), legal.end(), move) == legal.end()) return false;
        bool new_generation = move == kPass && !g.research;
        text += " " + move_name(move) + ",";
        play(g, move);
        if (new_generation && !g.over) text += "\ngen " + std::to_string(g.s.generation) + ":";
    }
    if (!g.won()) return false;
    text += "\nterraformed in generation " + std::to_string(g.s.generation - 1) + ", VP " +
            std::to_string(score(g)) + "\n";
    std::ofstream out(path);
    out << text;
    out.close();
    return static_cast<bool>(out);
}

// ---------------------------------------------------------------- beam baseline

std::atomic<size_t> g_pruned{0}, g_seen{0};
bool g_dominance = true;  // drop positions that another one beats in everything
// UNMI's raise costs the same whenever it is made, and nothing reads TR before production, so
// the beam makes it last: this move also passes. One rare loss: pay() overpays with metal only
// when money is short, so raising first can make a later card take that metal instead of money.
constexpr int kRaise = kStandard + static_cast<int>(Action::UnmiRaiseTr);

// The same game with every raise just before the pass that ends its generation.
std::vector<int> raise_last(const std::vector<int>& moves) {
    std::vector<int> out;
    bool due = false;
    for (int m : moves) {
        if (m == kRaise) {
            due = true;
            continue;
        }
        if (m == kPass && due) out.push_back(kRaise), due = false;
        out.push_back(m);
    }
    if (due) out.push_back(kRaise);
    return out;
}

bool g_reorder = true;  // improve the order of plays inside the beam

// Tells apart every position whose future can differ. The older hash below leaves out
// special tiles, mined resources, card VP and the counters of cards that have acted.
bool g_exact_hash = false;

uint64_t exact_hash(const Game& g) {
    std::array<uint64_t, 64> word;
    int n = 0;
    auto pack = [&](int a, int b, int c, int d) {
        word[n++] = uint64_t(uint16_t(a)) << 48 | uint64_t(uint16_t(b)) << 32 | uint64_t(uint16_t(c)) << 16 | uint16_t(d);
    };
    const State& s = g.s;
    pack(s.money, s.heat, s.plants, s.energy);
    pack(s.steel, s.titanium, s.steel_prod, s.titanium_prod);
    pack(s.money_prod, s.plant_prod, s.energy_prod, s.heat_prod);
    pack(s.temp, s.oxygen, s.oceans, s.tr);
    pack(s.hand, s.generation, s.tr_raised, s.unmi_used);
    pack(g.drawn, g.bought, g.events, g.card_vp);
    pack(g.mined[0], g.mined[1], g.research, g.over);
    pack(g.indentured, g.special_design, 0, 0);
    for (Mask m : {s.ocean_tiles, s.greeneries, s.cities, s.special_tiles}) word[n++] = m;
    static_assert(sizeof g.used == 32);
    for (const auto* set : {&g.used, &g.played, &g.acted}) std::memcpy(&word[n], set, 32), n += 4;
    std::memcpy(&word[n], g.counter.data(), kMaxCards), n += kMaxCards / 8;
    static_assert(8 + 4 + 12 + kMaxCards / 8 == 50);
    // Pairs of words are mixed independently, each with its own constants.
    uint64_t h = 0;
    for (int i = 0; i < n; i += 2) {
        const uint64_t salt = 0x9E3779B97F4A7C15ULL * (i + 1);
        auto x = static_cast<unsigned __int128>(word[i] ^ salt) * (word[i + 1] ^ (salt + 0xD6E8FEB86659FD93ULL));
        h += static_cast<uint64_t>(x) ^ static_cast<uint64_t>(x >> 64);
    }
    h = (h ^ h >> 32) * 0xD6E8FEB86659FD93ULL;
    return h ^ h >> 32;
}

// A set of hashes in one flat table.
class HashSet {
    std::vector<uint64_t> slot = std::vector<uint64_t>(1024);
    size_t count = 0;
    bool put(uint64_t h) {
        size_t at = h & (slot.size() - 1);
        for (; slot[at]; at = (at + 1) & (slot.size() - 1))
            if (slot[at] == h) return false;
        slot[at] = h;
        return true;
    }
public:
    void clear() { slot.assign(1024, 0), count = 0; }
    bool insert(uint64_t h) {  // false if it was there
        if (!put(h ? h : 1)) return false;
        if (++count * 2 > slot.size()) {
            std::vector<uint64_t> old(slot.size() * 2);
            old.swap(slot);
            for (uint64_t x : old) if (x) put(x);
        }
        return true;
    }
};

uint64_t hash_game(const Game& g) {
    if (g_exact_hash) return exact_hash(g);
    uint64_t h = 1469598103934665603ULL;
    thread_local Features x;
    features(g, x);
    for (Feature f : x) {
        uint32_t bits;
        std::memcpy(&bits, &f.value, 4);
        h = (h ^ (uint64_t(f.index) << 32 | bits)) * 1099511628211ULL;
    }
    for (Mask m : {g.s.ocean_tiles, g.s.greeneries, g.s.cities}) h = (h ^ m) * 1099511628211ULL;
    return h;
}

// Returns the best line found (empty if none terraforms).
// With a net, rank is heuristic + lambda * (log-probability of the line under
// the policy), or with use_value the net's value of the position.
struct Guide {
    const Net* net = nullptr;
    double lambda = 0;
    bool use_value = false;
    double mu = 0;        // M€ per generation of predicted finishing time (newer nets)
    double mu_vp = 0;     // M€ per predicted VP
    bool alone = false;   // rank by the prediction only
};

// Where beam_line() leaves one random candidate per layer, to be labelled later.
thread_local std::vector<Game>* t_sampled = nullptr;
thread_local std::mt19937 t_rng;

std::vector<int> beam_line(Corp corp, size_t width, const Weights& weights, Guide guide = {},
                           const Game* start = nullptr, int last_generation = 99) {
    // While `pending` is a move, `trail` is still the parent's: link() adds the move once the
    // entry has survived, since most do not.
    struct Entry { Game g; int trail; int pending; double rank; double logp; int root; int act = -1; };
    std::vector<std::pair<int, int>> trail = {{-1, 0}};  // (previous, move)
    std::vector<Entry> frontier = {{start ? *start : new_card_game(corp), 0, -1, 0, 0, 0}};
    auto link = [&](int from, int move) {
        for (int m : {move, kPass}) {  // UNMI's raise is followed by the pass
            trail.push_back({from, m});
            from = static_cast<int>(trail.size()) - 1;
            if (move != kRaise) break;
        }
        return from;
    };
    auto link_all = [&](std::vector<Entry>& v) {
        for (Entry& e : v)
            if (e.pending >= 0) e.trail = link(e.trail, e.pending), e.pending = -1;
    };
    // Positions that can be compared at all share these.
    auto group_of = [](const Game& g) {
        uint64_t h = std::hash<std::bitset<kMaxCards>>()(g.played);
        for (uint64_t x : {std::hash<std::bitset<kMaxCards>>()(g.acted), g.s.ocean_tiles, g.s.greeneries,
                           g.s.cities, g.s.special_tiles, uint64_t(g.s.oxygen), uint64_t(g.research)})
            h = (h ^ x ^ (h >> 29)) * 1099511628211ULL;
        return h;
    };
    auto prune = [&](std::vector<Entry>& v) {
        std::unordered_map<uint64_t, std::vector<int>> groups;
        for (size_t i = 0; i < v.size(); ++i) groups[group_of(v[i].g)].push_back(static_cast<int>(i));
        std::vector<char> dead(v.size(), 0);
        for (auto& [key, group] : groups) {
            if (group.size() < 2) continue;
            std::sort(group.begin(), group.end(), [&](int a, int b) { return v[a].rank > v[b].rank; });
            size_t reach = std::min<size_t>(group.size(), 200);  // the best-ranked are what matters
            for (size_t i = 0; i < reach; ++i)
                for (size_t j = 0; j < reach && !dead[group[i]]; ++j) {
                    Entry &a = v[group[j]], &b = v[group[i]];
                    if (i == j || dead[group[j]] || !dominates(a.g, b.g)) continue;
                    dead[group[i]] = 1;
                    // The better position must not be cut for a lower prior.
                    if (b.rank > a.rank) a.rank = b.rank, a.logp = b.logp;
                }
        }
        size_t kept = 0;
        for (size_t i = 0; i < v.size(); ++i)
            if (!dead[i]) {
                if (kept != i) v[kept] = std::move(v[i]);
                ++kept;
            }
        g_pruned += v.size() - kept;
        g_seen += v.size();
        v.erase(v.begin() + kept, v.end());
    };
    // The net's last hidden layer for entries that trim() evaluated (Entry::act), used again
    // when they are expanded.
    thread_local std::vector<float> acts, acts_next, fresh;
    thread_local std::vector<std::pair<float, float>> finishes;
    // Evaluates the entries of a layer that trim() did not, or that reorder() changed since.
    std::vector<int> missing;
    std::vector<char> taken;
    if (guide.net && !guide.use_value) {
        const size_t rows = (guide.net->timed() && (guide.mu > 0 || guide.alone) ? 3 : 1) * width;
        for (auto* buffer : {&acts, &acts_next}) buffer->reserve(rows * kHidden);
    }
    auto complete = [&](std::vector<Entry>& v) {
        missing.clear();
        taken.assign(acts.size() / kHidden, 0);
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i].act < 0) missing.push_back(static_cast<int>(i));
            else taken[v[i].act] = 1;
        }
        if (missing.empty()) return;
        if (fresh.size() < missing.size() * kHidden) fresh.resize(missing.size() * kHidden);
        evaluate_all(*guide.net, static_cast<int>(missing.size()), [&](int i) -> const Game& { return v[missing[i]].g; },
                     fresh.data(), nullptr);
        // They go where trim() left rows of entries that are gone.
        size_t slot = 0;
        for (size_t k = 0; k < missing.size(); ++k, ++slot) {
            while (slot < taken.size() && taken[slot]) ++slot;
            if (acts.size() < (slot + 1) * kHidden) acts.resize((slot + 1) * kHidden);
            std::copy_n(&fresh[k * kHidden], kHidden, &acts[slot * kHidden]);
            v[missing[k]].act = static_cast<int>(slot);
        }
    };
    auto trim = [&](std::vector<Entry>& v, std::vector<float>& buffer) {
        if (g_dominance) prune(v);
        if (guide.net && guide.net->timed() && (guide.mu > 0 || guide.alone) && v.size() > width) {
            // The prediction costs a net evaluation, so only the better candidates get one.
            if (v.size() > 3 * width) {
                std::nth_element(v.begin(), v.begin() + 3 * width, v.end(),
                                 [](const Entry& a, const Entry& b) { return a.rank > b.rank; });
                v.erase(v.begin() + 3 * width, v.end());
            }
            if (buffer.size() < v.size() * kHidden) buffer.resize(v.size() * kHidden);
            finishes.resize(v.size());
            evaluate_all(*guide.net, static_cast<int>(v.size()), [&](int i) -> const Game& { return v[i].g; },
                         buffer.data(), finishes.data());
            for (Entry& e : v) {
                e.act = static_cast<int>(&e - v.data());
                auto [time, vp] = finishes[e.act];
                double predicted = -guide.mu * time + guide.mu_vp * vp;
                e.rank = guide.alone ? -time + 1e-3 * vp : e.rank + predicted;
            }
        }
        if (t_sampled && !v.empty()) t_sampled->push_back(v[t_rng() % v.size()].g);
        if (v.size() > width) {
            std::nth_element(v.begin(), v.begin() + width, v.end(),
                             [](const Entry& a, const Entry& b) { return a.rank > b.rank; });
            v.resize(width);
        }
    };
    // Moves the last play to the earliest point of its generation where that is
    // at least as good in every respect, e.g. a rebate card before what it rebates.
    std::vector<Game> roots;  // positions at the start of the generation
    std::vector<int> root_trails;
    std::vector<int> line, prefix_line;
    std::vector<Game> prefix;  // the positions before each move of prefix_line, from root prefix_root
    int prefix_root = -1;
    auto reorder = [&](Entry& e) {
        int root_trail = root_trails[e.root];
        if (e.g.research || e.trail == root_trail || trail[e.trail].second == kPass) return;
        line.clear();
        for (int at = e.trail; at != root_trail; at = trail[at].first) line.push_back(trail[at].second);
        std::reverse(line.begin(), line.end());
        // Neighbours often share the first moves of the generation.
        size_t shared = 0;
        if (prefix_root == e.root)
            while (shared + 1 < std::min(line.size(), prefix_line.size()) && line[shared] == prefix_line[shared]) ++shared;
        else
            prefix.assign(1, roots[e.root]);
        prefix.resize(shared + 1);
        for (size_t i = shared; i + 1 < line.size(); ++i) {
            prefix.push_back(prefix.back());
            play(prefix.back(), line[i]);
        }
        prefix_root = e.root, prefix_line = line;
        size_t start = 0;  // first play after research
        for (size_t i = 0; i + 1 < line.size(); ++i)
            if (prefix[i].research && line[i] == kPass) start = i + 1;
        int last = line.back();
        for (size_t j = start; j + 1 < line.size(); ++j) {
            if (line[j] == last) continue;
            Game g = prefix[j];
            if (!is_legal(g, last)) continue;
            play(g, last);
            bool ok = true;
            for (size_t i = j; ok && i + 1 < line.size(); ++i)
                if ((ok = is_legal(g, line[i]))) play(g, line[i]);
            if (!ok || !at_least(g, e.g) || at_least(e.g, g)) continue;  // only strict gains
            line.pop_back();
            line.insert(line.begin() + j, last);
            int at = root_trail;
            for (int move : line) {
                trail.push_back({at, move});
                at = static_cast<int>(trail.size()) - 1;
            }
            e.g = g;
            e.act = -1;
            e.trail = at;
            return;
        }
    };
    int best_vp = -1, best_money = 0, best_trail = 0;
    thread_local HashSet seen, seen_next;
    std::vector<float> priors;
    while (!frontier.empty() && best_vp < 0 && frontier[0].g.s.generation <= last_generation) {
        std::vector<Entry> next, layer = std::move(frontier);
        seen.clear(), seen_next.clear();
        roots.clear();
        root_trails.clear();
        prefix_root = -1;
        for (Entry& e : layer) {
            e.root = static_cast<int>(roots.size());
            roots.push_back(e.g);
            root_trails.push_back(e.trail);
        }
        while (!layer.empty()) {  // one layer per move within the generation
            std::vector<Entry> deeper;
            if (guide.net && !guide.use_value) complete(layer);
            for (const Entry& e : layer) {
                std::vector<int> legal = legal_moves(e.g);
                if (g_force >= 0 && !e.g.research && !e.g.used[g_force] &&
                    e.g.s.generation == g_force_generation) {
                    if (!is_legal(e.g, kPlay + g_force)) continue;
                    legal = {kPlay + g_force};
                }
                if (!e.g.research) {
                    auto due = std::find_if(g_plan.begin(), g_plan.end(), [&](auto& x) {
                        return x.second <= e.g.s.generation && !e.g.used[x.first];
                    });
                    if (due != g_plan.end() && g_loose) {
                        std::erase(legal, kPass), std::erase(legal, kRaise);
                        if (legal.empty()) continue;
                    } else if (due != g_plan.end()) {
                        if (!is_legal(e.g, kPlay + due->first)) continue;
                        legal = {kPlay + due->first};
                    }
                }
                if (guide.net && !guide.use_value)
                    guide.net->evaluate(&acts[static_cast<size_t>(e.act) * kHidden], legal, priors);
                for (size_t m = 0; m < legal.size(); ++m) {
                    const int move = legal[m];
                    double logp = priors.empty() ? 0 : e.logp + std::log(priors[m] + g_floor);
                    Game g = e.g;
                    bool ends = (move == kPass && !g.research) || move == kRaise;
                    play(g, move);
                    if (move == kRaise) play(g, kPass);
                    if (!(ends ? seen_next : seen).insert(hash_game(g))) continue;
                    if (g.won()) {
                        // Ties on VP go to the most M€ left, as in the real game.
                        int vp = score(g), money = g.s.money;
                        if (std::pair(vp, money) > std::pair(best_vp, best_money))
                            best_vp = vp, best_money = money, best_trail = link(e.trail, move);
                    } else if (!g.over) {
                        double rank;
                        if (guide.net && guide.use_value) {
                            std::vector<float> unused;
                            rank = guide.net->evaluate(g, {}, unused);
                        } else {
                            rank = heuristic(g, weights) + guide.lambda * logp;
                        }
                        auto& to = ends ? next : deeper;
                        to.push_back({g, e.trail, move, rank, logp, e.root});
                        // Bounds memory: far more than survive trim() are kept.
                        if (to.size() >= 8 * width) {
                            std::nth_element(to.begin(), to.begin() + 4 * width, to.end(),
                                             [](const Entry& a, const Entry& b) { return a.rank > b.rank; });
                            to.erase(to.begin() + 4 * width, to.end());
                        }
                    }
                }
            }
            trim(deeper, acts_next);
            link_all(deeper);
            if (g_reorder)
                for (Entry& e : deeper) reorder(e);
            layer = std::move(deeper);
            std::swap(acts, acts_next);
        }
        trim(next, acts);
        link_all(next);
        frontier = std::move(next);
    }
    std::vector<int> moves;
    if (best_vp < 0) return moves;
    for (int at = best_trail; at > 0; at = trail[at].first) moves.push_back(trail[at].second);
    std::reverse(moves.begin(), moves.end());
    return moves;
}

Game replay(Corp corp, const std::vector<int>& moves) {
    Game g = new_card_game(corp);
    for (int m : moves) play(g, m);
    return g;
}

void beam(Corp corp, size_t width, Guide guide, const std::string& tag, std::mutex& lock) {
    std::vector<int> moves = beam_line(corp, width, kWeights, guide);
    std::lock_guard<std::mutex> guard(lock);
    if (moves.empty()) {
        std::printf("%-32s not terraformed\n", corp_name(corp));
        return;
    }
    Game g = replay(corp, moves);
    std::string path = "lines/beam_" + std::to_string(static_cast<int>(corp)) + "_w" +
                       std::to_string(width) + tag + ".txt";
    bool ok = write_line(path, corp, moves);
    // Steps still missing when the last generation began: a finer measure than the generation.
    Game at = new_card_game(corp);
    int left = 0;
    for (int m : moves) {
        if (at.s.generation == g.s.generation - 1 && at.research && !at.bought) left = at.s.steps_left();
        play(at, m);
    }
    std::printf("%-32s gen %2d  vp %3d  %s  left %d\n", corp_name(corp), g.s.generation - 1, score(g),
                ok ? path.c_str() : "REPLAY FAILED", left);
    std::fflush(stdout);
}

// A beam line turned into training samples: the move taken is the policy target.
Played imitate(Corp corp, size_t width, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> noise(0, 0.35);
    Weights w = kWeights;
    for (double& x : w) x *= std::exp(noise(rng));
    Played result;
    result.moves = beam_line(corp, width, w);
    Game g = new_card_game(corp);
    for (int move : result.moves) {
        std::vector<int> legal = legal_moves(g);
        if (legal.size() > 1) {
            Sample sample{sample_features(g), {}};
            for (int m : legal)
                sample.policy.push_back({static_cast<int16_t>(m), m == move ? 1.f : 0.f});
            result.samples.push_back(std::move(sample));
        }
        play(g, move);
    }
    result.final = g;
    return result;
}

// ---------------------------------------------------------------- data for train/alpha.py

struct Finish {
    int generation = 99, left = 0, vp = 0;  // left: steps missing when the last generation began
};

// Plays the moves from g on. False if one is illegal or Mars is not terraformed.
bool finish_line(Game g, const std::vector<int>& moves, Finish& f) {
    f.left = g.s.steps_left();
    int generation = g.s.generation;
    for (int m : moves) {
        if (g.over || !is_legal(g, m)) return false;
        play(g, m);
        if (g.over) break;
        if (g.s.generation != generation) generation = g.s.generation, f.left = g.s.steps_left();
    }
    if (!g.won()) return false;
    f.generation = g.s.generation - 1;
    f.vp = score(g);
    return true;
}

// Class of a finish. Saved games start their last generation 1 to 15 steps short.
int time_class(const Finish& f) {
    if (f.generation > kLastGeneration) return kTimes - 1;
    int part = std::min(f.left * kTimeParts / 16, kTimeParts - 1);
    return std::clamp((f.generation - 1 - kFirstTime) * kTimeParts + part, 0, kTimes - 1);
}

// Training samples, written column by column: count, sizes, then the arrays.
struct Table {
    std::vector<int64_t> x_end, m_end;
    std::vector<int16_t> x_index, move, chosen, time, vp;
    std::vector<float> x_value;
    std::vector<int32_t> group;  // samples of one group belong on the same side of a split

    void add(const Game& g, const std::vector<int>& legal, int choice, int time_, int vp_, int group_) {
        thread_local Features x;
        features(g, x);
        for (Feature f : x) x_index.push_back(f.index), x_value.push_back(f.value);
        x_end.push_back(static_cast<int64_t>(x_index.size()));
        for (int m : legal) move.push_back(static_cast<int16_t>(m));
        m_end.push_back(static_cast<int64_t>(move.size()));
        chosen.push_back(static_cast<int16_t>(choice));
        time.push_back(static_cast<int16_t>(time_));
        vp.push_back(static_cast<int16_t>(vp_));
        group.push_back(group_);
    }
    bool write(const std::string& path) const {
        std::ofstream out(path, std::ios::binary);
        int64_t head[3] = {static_cast<int64_t>(x_end.size()), static_cast<int64_t>(x_index.size()),
                           static_cast<int64_t>(move.size())};
        out.write(reinterpret_cast<const char*>(head), sizeof head);
        auto put = [&](const auto& v) {
            out.write(reinterpret_cast<const char*>(v.data()), v.size() * sizeof v[0]);
        };
        put(x_end), put(m_end), put(x_value), put(group), put(x_index), put(move), put(chosen), put(time), put(vp);
        return bool(out.flush());
    }
};

std::string game_text(int corp, const Finish& f, int job, const std::vector<int>& moves) {
    std::string text = std::to_string(corp);
    for (int v : {f.generation, f.left, f.vp, job}) text += " " + std::to_string(v);
    for (int m : moves) text += " " + std::to_string(m);
    return text + "\n";
}

// Reads a saved line; empty if it does not replay on this engine.
std::vector<int> read_line(const std::string& path, int& corp) {
    std::ifstream in(path);
    std::string line;
    if (!std::getline(in, line) || line.rfind("corporation: ", 0) != 0) return {};
    for (corp = 0; corp < static_cast<int>(Corp::Count); ++corp)
        if (line.substr(13) == corp_name(static_cast<Corp>(corp))) break;
    if (corp == static_cast<int>(Corp::Count)) return {};
    Game g = new_card_game(static_cast<Corp>(corp));
    std::vector<int> moves;
    while (std::getline(in, line)) {
        if (line.rfind("gen ", 0) != 0) continue;
        for (size_t at = line.find(':') + 1, end; (end = line.find(',', at)) != std::string::npos; at = end + 1) {
            std::string name = line.substr(at + 1, end - at - 1);
            auto legal = legal_moves(g);
            auto find = [&](const std::string& n) {
                return std::find_if(legal.begin(), legal.end(), [&](int m) { return move_name(m) == n; });
            };
            auto it = find(name);
            if (it == legal.end() && name.rfind("use[", 0) == 0)  // older lines do not mark second options
                it = find(name.substr(0, name.size() - 1) + " (b)]");
            if (it == legal.end() || g.over) return {};
            moves.push_back(*it);
            play(g, *it);
        }
    }
    return g.won() ? moves : std::vector<int>{};
}

// The same game with plays of one generation in another order, where that changes nothing that counts.
std::vector<int> shuffled(int corp, std::vector<int> moves, const Finish& f, std::mt19937& rng) {
    const Game start = new_card_game(static_cast<Corp>(corp));
    for (int tries = 0; tries < 60; ++tries) {
        size_t i = rng() % (moves.size() - 1);
        auto fixed = [](int m) { return m == kPass || m == kBuy || m == kRaise; };
        if (fixed(moves[i]) || fixed(moves[i + 1]) || moves[i] == moves[i + 1]) continue;
        std::swap(moves[i], moves[i + 1]);
        Finish now;
        if (!finish_line(start, moves, now) || now.generation != f.generation || now.vp < f.vp)
            std::swap(moves[i], moves[i + 1]);
    }
    return moves;
}

struct Job {
    int corp = 0, target = 6;
    size_t width = 300;
    double lambda = 3, mu = 0, noise = 0;
    unsigned seed = 0;
    std::vector<std::pair<int, int>> plan, like;
};

// "id:number,id:number", or "-" for none.
std::vector<std::pair<int, int>> pairs(const std::string& text) {
    std::vector<std::pair<int, int>> out;
    for (const char* at = text.c_str(); at && *at && *at != '-'; at = std::strchr(at, ','), at += at ? 1 : 0) {
        int a, b;
        if (std::sscanf(at, "%d:%d", &a, &b) == 2) out.push_back({a, b});
    }
    return out;
}

// Runs every job's beam. Then labels up to `per_game` of the positions it looked at with
// what a narrow beam makes of them, so that the net sees poor positions as well as good ones.
int run_jobs(const std::string& path, const Net& net, Guide label, size_t label_width, size_t per_game,
             int threads, const std::string& games_path, const std::string& table_path) {
    std::vector<Job> jobs;
    std::ifstream in(path);
    Job j;
    std::string plan, like;
    while (in >> j.corp >> j.width >> j.target >> j.lambda >> j.mu >> j.noise >> j.seed >> plan >> like) {
        j.plan = pairs(plan), j.like = pairs(like);
        jobs.push_back(j);
    }
    if (jobs.empty()) return std::printf("no jobs in '%s'\n", path.c_str()), 1;
    std::ofstream games(games_path);
    if (!games) return std::printf("cannot write '%s'\n", games_path.c_str()), 1;
    Table table;
    std::mutex lock;
    int failed = 0;  // lines that do not replay: a bug, unlike jobs that find no win
    std::atomic<size_t> todo{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            std::vector<Game> sampled;
            for (size_t i; (i = todo++) < jobs.size();) {
                const Job& job = jobs[i];
                const Corp corp = static_cast<Corp>(job.corp);
                t_rng.seed(job.seed);
                Weights w = kWeights;
                std::normal_distribution<double> noise(0, 1);
                if (job.noise > 0)
                    for (double& x : w) x *= std::exp(job.noise * noise(t_rng));
                g_target = job.target, g_plan = job.plan, g_like = job.like;
                sampled.clear();
                t_sampled = per_game ? &sampled : nullptr;
                Guide guide{&net, job.lambda, false, job.mu, 0, false};
                std::vector<int> moves = beam_line(corp, job.width, w, guide);
                t_sampled = nullptr;
                Finish f;
                bool ok = !moves.empty() && finish_line(new_card_game(corp), moves, f);
                g_plan.clear(), g_like.clear();  // the labels keep the aim of the job
                std::shuffle(sampled.begin(), sampled.end(), t_rng);
                if (sampled.size() > per_game) sampled.resize(per_game);
                std::vector<Finish> labels;
                for (const Game& g : sampled) {
                    Finish end;
                    std::vector<int> rest = beam_line(corp, label_width, kWeights, label, &g, kLastGeneration);
                    if (rest.empty() || !finish_line(g, rest, end)) end = Finish{};
                    labels.push_back(end);
                }
                std::lock_guard<std::mutex> guard(lock);
                if (!moves.empty() && !ok) ++failed, std::printf("REPLAY FAILED: job %d\n", static_cast<int>(i));
                games << game_text(job.corp, ok ? f : Finish{}, static_cast<int>(i), ok ? moves : std::vector<int>{});
                for (size_t k = 0; k < sampled.size(); ++k)
                    table.add(sampled[k], {}, -1, time_class(labels[k]),
                              labels[k].generation > kLastGeneration ? -1 : labels[k].vp, static_cast<int>(job.seed));
            }
        });
    for (auto& t : pool) t.join();
    games.close();
    if (!games) return std::printf("writing '%s' failed\n", games_path.c_str()), 1;
    if (failed) return 1;
    return table_path.empty() || table.write(table_path) ? 0 : 1;
}

// Policy samples from a games file (corp gen left vp group moves...), each game also in another order.
int export_games(const std::string& path, const std::string& out) {
    std::ifstream in(path);
    std::string line;
    Table table;
    std::mt19937 rng(1);
    int bad = 0;
    while (std::getline(in, line)) {
        std::vector<int> v;
        for (const char* at = line.c_str(); *at;) {
            char* end;
            v.push_back(static_cast<int>(std::strtol(at, &end, 10)));
            if (end == at) { v.pop_back(); break; }
            at = end;
        }
        if (v.size() < 7) continue;
        const std::vector<int> saved(v.begin() + 5, v.end()), moves = raise_last(saved);
        const Game start = new_card_game(static_cast<Corp>(v[0]));
        Finish f, before;
        if (!finish_line(start, saved, before) || !finish_line(start, moves, f) ||
            f.generation != before.generation || f.vp != before.vp) { ++bad; continue; }
        for (const auto& order : {moves, shuffled(v[0], moves, f, rng)}) {
            Game g = new_card_game(static_cast<Corp>(v[0]));
            for (int m : order) {
                std::vector<int> legal = legal_moves(g);
                auto it = std::find(legal.begin(), legal.end(), m);
                if (legal.size() > 1 && it != legal.end())
                    table.add(g, legal, static_cast<int>(it - legal.begin()), time_class(f), f.vp, v[4]);
                play(g, m);
            }
        }
    }
    std::printf("policy samples %zu, games that did not replay %d\n", table.chosen.size(), bad);
    return table.write(out) ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "", weights, out_path;
    int games = 18, sims = 200, corp = -1;
    size_t width = 500;
    int threads = 16, noise = 1;
    unsigned seed = 1;
    std::vector<int> corps;  // empty: all
    double lambda = 0, late_prior = -1;
    std::string rank = "policy", extra_tag, jobs_path, games_in, games_out;
    double mu = 0, mu_vp = 0;
    int gpu = 0;
    size_t label_width = 20, per_game = 0;
    if (mode == "import") {  // az import out.txt files...
        std::ofstream out(argc > 2 ? argv[2] : "");
        int kept = 0;
        for (int i = 3; i < argc; ++i) {
            int c = 0;
            std::vector<int> moves = read_line(argv[i], c);
            Finish f;
            if (moves.empty() || !finish_line(new_card_game(static_cast<Corp>(c)), moves, f)) continue;
            out << game_text(c, f, -1, moves);
            ++kept;
        }
        std::printf("%d of %d lines replay\n", kept, argc - 3);
        return 0;
    }
    for (int i = 2; i + 1 < argc; i += 2) {
        std::string k = argv[i];
        const char* v = argv[i + 1];
        if (k == "--games") games = std::atoi(v);
        else if (k == "--sims") sims = std::atoi(v);
        else if (k == "--weights") weights = v;
        else if (k == "--out") out_path = v;
        else if (k == "--corp") corp = std::atoi(v);
        else if (k == "--width") width = std::atoll(v);
        else if (k == "--threads") threads = std::atoi(v);
        else if (k == "--noise") noise = std::atoi(v);
        else if (k == "--lambda") lambda = std::atof(v);
        else if (k == "--late-prior") late_prior = std::atof(v);
        else if (k == "--rank") rank = v;
        else if (k == "--dominance") g_dominance = std::atoi(v);
        else if (k == "--force") {
            if ((g_force = card_id(v)) < 0) return std::printf("no card '%s'\n", v), 1;
        } else if (k == "--force-gen") g_force_generation = std::atoi(v);
        else if (k == "--corps") {  // "0,4,11"
            corps.clear();
            for (const char* at = v; at;) corps.push_back(std::atoi(at)), at = std::strchr(at, ','), at += at ? 1 : 0;
        }
        else if (k == "--loose") g_loose = std::atoi(v);
        else if (k == "--metal") g_metal = std::atoi(v);
        else if (k == "--science") g_science = std::atof(v);
        else if (k == "--plan" || k == "--like") {  // "Research:1,Quantum Extractor:2"
            auto& list = k == "--plan" ? g_plan : g_like;
            std::string text = v;
            for (size_t at = 0, end; at < text.size(); at = end + 1) {
                end = std::min(text.find(',', at), text.size());
                size_t colon = text.find(':', at);
                int id = card_id(text.substr(at, colon - at));
                if (id < 0) return std::printf("no card in plan at '%s'\n", text.c_str() + at), 1;
                list.push_back({id, std::atoi(text.c_str() + colon + 1)});
            }
        } else if (k == "--potential") g_potential = std::atoi(v);
        else if (k == "--target") g_target = std::atoi(v);
        else if (k == "--engine") g_engine = std::atof(v);
        else if (k == "--floor") g_floor = std::atof(v);
        else if (k == "--growth") g_growth = std::atof(v);
        else if (k == "--exact-hash") g_exact_hash = std::atoi(v);
        else if (k == "--reorder") g_reorder = std::atoi(v);
        else if (k == "--tag") extra_tag = v;
        else if (k == "--mu") mu = std::atof(v);
        else if (k == "--mu-vp") mu_vp = std::atof(v);
        else if (k == "--jobs") jobs_path = v;
        else if (k == "--gpu") gpu = std::atoi(v);
        else if (k == "--games-in") games_in = v;
        else if (k == "--games-out") games_out = v;
        else if (k == "--label-width") label_width = std::atoll(v);
        else if (k == "--per-game") per_game = std::atoll(v);
        else if (k == "--seed") seed = std::strtoul(v, nullptr, 10);
    }
    if (gpu && mode != "search") return std::puts("--gpu works with search only"), 1;
    if (mode == "lines") {  // az lines --games-in games.txt --out folder: one line file per game, for the audit
        std::ifstream in(games_in);
        std::string text;
        int failed = 0;
        for (int i = 0; std::getline(in, text); ++i) {
            std::istringstream words(text);
            std::vector<int> v;
            for (int x; words >> x;) v.push_back(x);
            if (v.size() < 7) continue;
            std::string path = out_path + "/c" + std::to_string(v[0]) + "_g" + std::to_string(v[1]) + "_vp" +
                               std::to_string(v[3]) + "_" + std::to_string(i) + ".txt";
            if (!write_line(path, static_cast<Corp>(v[0]), {v.begin() + 5, v.end()}))
                ++failed, std::printf("REPLAY FAILED: game %d\n", i);
        }
        return failed ? 1 : 0;
    }
    if (mode == "export") return export_games(games_in, out_path);
    if (mode == "search") {
        Net net;
        if (!net.load(weights.c_str())) return std::printf("cannot load weights '%s'\n", weights.c_str()), 1;
        if (late_prior >= 0) net.late_prior = static_cast<float>(late_prior);
        std::unique_ptr<GpuNet> on_gpu;
#ifdef WITH_GPU
        if (gpu) on_gpu = std::make_unique<GpuNet>(weights), g_gpu = on_gpu.get();
#else
        if (gpu) return std::puts("--gpu needs build/alpha_gpu"), 1;
#endif
        int code = run_jobs(jobs_path, net, {&net, lambda, false, mu, mu_vp, false}, label_width, per_game, threads,
                            games_out, out_path);
#ifdef WITH_GPU
        if (gpu) std::printf("  %s\n", on_gpu->report().c_str());
#endif
        return code;
    }
    if (mode == "beam") {
        Net net;
        Guide guide;
        std::string tag;
        if (!weights.empty()) {
            if (!net.load(weights.c_str())) {
                std::printf("cannot load weights '%s'\n", weights.c_str());
                return 1;
            }
            if (late_prior >= 0) net.late_prior = static_cast<float>(late_prior);
            if (rank == "value" && net.timed()) return std::puts("this net has no such value: use --rank time"), 1;
            guide = {&net, lambda, rank == "value", mu, mu_vp, rank == "time"};
            tag = guide.use_value ? "_value" : "_policy" + std::to_string(static_cast<int>(lambda));
        }
        tag += extra_tag;
        std::atomic<int> todo{0};
        std::mutex lock;
        std::vector<std::thread> workers;
        const int target = g_target;  // the settings are per thread
        const auto plan = g_plan, like = g_like;
        for (int t = 0; t < threads; ++t)
            workers.emplace_back([&] {
                g_target = target, g_plan = plan, g_like = like;
                for (int c; (c = todo++) < static_cast<int>(Corp::Count);)
                    if ((corp < 0 || c == corp) && (corps.empty() || std::count(corps.begin(), corps.end(), c))) beam(static_cast<Corp>(c), width, guide, tag, lock);
            });
        for (auto& w : workers) w.join();
        if (g_seen) std::printf("dominated: %.1f%% of positions\n", 100.0 * g_pruned / g_seen);
        return 0;
    }
    if (mode != "selfplay" && mode != "imitate") {
        std::puts("usage: az selfplay|imitate|beam [options]");
        return 1;
    }
    Net net;
    if (mode == "selfplay" && (!net.load(weights.c_str()) || net.timed())) {
        std::printf("cannot load weights '%s'\n", weights.c_str());
        return 1;
    }
    std::ofstream out;
    if (!out_path.empty()) out.open(out_path, std::ios::binary);

    std::atomic<int> next{0};
    std::mutex lock;
    int wins = 0, best_gen = 999;
    double gen_sum = 0, z_sum = 0, steps_sum = 0;
    size_t samples = 0;
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&] {
            for (int i; (i = next++) < games;) {
                Corp c = static_cast<Corp>(corp >= 0 ? corp : i % static_cast<int>(Corp::Count));
                Played p = mode == "imitate" ? imitate(c, width, seed * 100003 + i)
                                             : self_play(c, &net, sims, seed * 100003 + i, noise);
                std::lock_guard<std::mutex> guard(lock);
                samples += p.samples.size();
                z_sum += outcome(p.final);
                steps_sum += p.final.s.steps_left();
                if (out.is_open()) write_samples(out, p);
                if (p.final.won()) {
                    ++wins;
                    int finish = p.final.s.generation - 1;
                    gen_sum += finish;
                    best_gen = std::min(best_gen, finish);
                    std::string line = "lines/az_gen" + std::to_string(finish) + "_c" +
                                       std::to_string(static_cast<int>(c)) + ".txt";
                    if (!write_line(line, c, p.moves)) std::printf("REPLAY FAILED seed %d\n", i);
                }
            }
        });
    for (auto& t : pool) t.join();
    std::printf("games %d  finished %d  mean_gen %.2f  best_gen %d  steps_left %.1f  value %.3f  samples %zu\n",
                games, wins, wins ? gen_sum / wins : 0.0, wins ? best_gen : 0, steps_sum / games,
                z_sum / games, samples);
}
