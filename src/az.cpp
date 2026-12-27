// AlphaZero-style search for the solo card game.
//
//   az selfplay --games N --sims S [--weights W] [--out data.bin] [--threads T]
//   az imitate --games N --width W --out data.bin   (warm-start data from beam search)
//   az beam --width W [--corp C] [--weights W --rank policy|value --lambda L]
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "cardgame.hpp"

using namespace mars;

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

struct Net {
    int hidden = 0;
    // A net that never saw the late cards has random opinions on them. Their moves
    // then get this fixed probability and are left out of the softmax (0: off).
    float late_prior = 0;
    std::vector<float> w1, b1, w2, b2, wp, bp, wv, bv;  // w1, w2 are [input][output], wp [move][hidden]

    bool load(const char* path) {
        std::ifstream in(path, std::ios::binary);
        int32_t dims[3];
        if (!in.read(reinterpret_cast<char*>(dims), sizeof dims)) return false;
        if (dims[0] != kFeatures || dims[2] != kMoves) return false;
        hidden = dims[1];
        auto read = [&](std::vector<float>& v, size_t n) {
            v.resize(n);
            in.read(reinterpret_cast<char*>(v.data()), n * sizeof(float));
        };
        size_t h = hidden;
        read(w1, kFeatures * h); read(b1, h);
        read(w2, h * h); read(b2, h);
        read(wp, h * kMoves); read(bp, kMoves);
        std::vector<float> by_input = std::move(wp);  // stored as [hidden][move]
        wp.resize(h * kMoves);
        for (size_t i = 0; i < h; ++i)
            for (size_t m = 0; m < kMoves; ++m) wp[m * h + i] = by_input[i * kMoves + m];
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

    // Policy priors over `moves` and the value in [0, 1].
    float evaluate(const Game& g, const std::vector<int>& moves, std::vector<float>& priors) const {
        thread_local std::vector<float> a, b;
        thread_local Features x;
        a = b1, b = b2;
        features(g, x);
        for (Feature f : x) {
            if (late_prior > 0 && f.index >= kScalar && (f.index - kScalar) % kMaxCards >= kFirstLateCard) continue;
            const float* row = &w1[static_cast<size_t>(f.index) * hidden];
            for (int j = 0; j < hidden; ++j) a[j] += f.value * row[j];
        }
        for (int i = 0; i < hidden; ++i) {
            float x = a[i];
            if (x <= 0) continue;
            const float* row = &w2[static_cast<size_t>(i) * hidden];
            for (int j = 0; j < hidden; ++j) b[j] += x * row[j];
        }
        for (float& x : b) x = std::max(x, 0.f);
        priors.resize(moves.size());
        float highest = -1e30f, total = 0, value = bv[0];
        for (size_t m = 0; m < moves.size(); ++m) {
            if (late_prior > 0 && late(moves[m])) continue;
            float logit = bp[moves[m]];
            const float *row = &wp[static_cast<size_t>(moves[m]) * hidden], *in = b.data();
            for (int i = 0; i < hidden; ++i) logit += in[i] * row[i];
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
std::vector<std::pair<int, int>> g_plan;
// Cards the ranking favours once in play: (card, credit in M€). When to play them, if at
// all, is left to the search.
std::vector<std::pair<int, int>> g_like;
bool g_loose = false;  // plan cards in any order, but before their generation ends
// Extra credit per science tag, up to seven (what Anti-Gravity Technology needs).
double g_science = 0;
// Value metal at what it pays for (Advanced Alloys, PhoboLog) instead of a flat rate.
bool g_metal = false;

// Ranking for a chosen finishing generation (0: off). Income, production and lasting card
// effects are then worth what they still bring by that generation.
int g_target = 0;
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
    std::ofstream(path) << text;
    return true;
}

// ---------------------------------------------------------------- beam baseline

std::atomic<size_t> g_pruned{0}, g_seen{0};
bool g_dominance = true;  // drop positions that another one beats in everything
bool g_reorder = true;  // improve the order of plays inside the beam

// Tells apart every position whose future can differ. The older hash below leaves out
// special tiles, mined resources, card VP and the counters of cards that have acted.
bool g_exact_hash = false;

uint64_t exact_hash(const Game& g) {
    uint64_t h = 0x9E3779B97F4A7C15ULL;
    auto mix = [&](uint64_t x) {
        h = (h ^ x) * 0xD6E8FEB86659FD93ULL;
        h ^= h >> 32;
    };
    auto pack = [&](std::initializer_list<int> values) {  // four 16-bit values at a time
        uint64_t x = 0;
        int n = 0;
        for (int v : values) {
            x = x << 16 | static_cast<uint16_t>(v);
            if (++n % 4 == 0) mix(x), x = 0;
        }
        mix(x);
    };
    const State& s = g.s;
    pack({s.money, s.heat, s.plants, s.energy, s.steel, s.titanium, s.steel_prod, s.titanium_prod,
          s.money_prod, s.plant_prod, s.energy_prod, s.heat_prod, s.temp, s.oxygen, s.oceans, s.tr,
          s.hand, s.generation, s.tr_raised, s.unmi_used, g.drawn, g.bought, g.events, g.card_vp,
          g.mined[0], g.mined[1], g.research, g.over, g.indentured, g.special_design});
    for (Mask m : {s.ocean_tiles, s.greeneries, s.cities, s.special_tiles}) mix(m);
    for (const auto* set : {&g.used, &g.played, &g.acted}) {
        for (size_t i = set->_Find_first(); i < kMaxCards; i = set->_Find_next(i)) mix(i + 1);
        mix(0);
    }
    for (int c = 0; c < kMaxCards; c += 8) {
        uint64_t eight;
        std::memcpy(&eight, &g.counter[c], 8);
        if (eight) mix(c), mix(eight);
    }
    return h;
}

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
};

std::vector<int> beam_line(Corp corp, size_t width, const Weights& weights, Guide guide = {}) {
    struct Entry { Game g; int trail; double rank; double logp; int root; };
    std::vector<std::pair<int, int>> trail = {{-1, 0}};  // (previous, move)
    std::vector<Entry> frontier = {{new_card_game(corp), 0, 0, 0, 0}};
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
    auto trim = [&](std::vector<Entry>& v) {
        if (g_dominance) prune(v);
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
    std::vector<int> line;
    std::vector<Game> prefix;
    auto reorder = [&](Entry& e) {
        if (e.g.research) return;
        int root_trail = root_trails[e.root];
        line.clear();
        for (int at = e.trail; at != root_trail; at = trail[at].first) line.push_back(trail[at].second);
        std::reverse(line.begin(), line.end());
        prefix.assign(1, roots[e.root]);
        size_t start = 0;  // first play after research
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            Game g = prefix.back();
            play(g, line[i]);
            if (prefix.back().research && line[i] == kPass) start = i + 1;
            prefix.push_back(g);
        }
        if (line.empty() || line.back() == kPass) return;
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
            e.trail = at;
            return;
        }
    };
    int best_vp = -1, best_trail = 0;
    while (!frontier.empty() && best_vp < 0) {
        std::vector<Entry> next, layer = std::move(frontier);
        std::unordered_set<uint64_t> seen, seen_next;
        roots.clear();
        root_trails.clear();
        for (Entry& e : layer) {
            e.root = static_cast<int>(roots.size());
            roots.push_back(e.g);
            root_trails.push_back(e.trail);
        }
        while (!layer.empty()) {  // one layer per move within the generation
            std::vector<Entry> deeper;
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
                        std::erase(legal, kPass);
                        if (legal.empty()) continue;
                    } else if (due != g_plan.end()) {
                        if (!is_legal(e.g, kPlay + due->first)) continue;
                        legal = {kPlay + due->first};
                    }
                }
                std::vector<float> priors;
                if (guide.net && !guide.use_value) guide.net->evaluate(e.g, legal, priors);
                for (size_t m = 0; m < legal.size(); ++m) {
                    int move = legal[m];
                    double logp = priors.empty() ? 0 : e.logp + std::log(priors[m] + g_floor);
                    Game g = e.g;
                    bool ends = move == kPass && !g.research;
                    play(g, move);
                    if (!(ends ? seen_next : seen).insert(hash_game(g)).second) continue;
                    trail.push_back({e.trail, move});
                    int at = static_cast<int>(trail.size()) - 1;
                    if (g.won()) {
                        if (score(g) > best_vp) best_vp = score(g), best_trail = at;
                    } else if (!g.over) {
                        double rank;
                        if (guide.net && guide.use_value) {
                            std::vector<float> unused;
                            rank = guide.net->evaluate(g, {}, unused);
                        } else {
                            rank = heuristic(g, weights) + guide.lambda * logp;
                        }
                        auto& to = ends ? next : deeper;
                        to.push_back({g, at, rank, logp, e.root});
                        // Bounds memory: far more than survive trim() are kept.
                        if (to.size() >= 8 * width) {
                            std::nth_element(to.begin(), to.begin() + 4 * width, to.end(),
                                             [](const Entry& a, const Entry& b) { return a.rank > b.rank; });
                            to.erase(to.begin() + 4 * width, to.end());
                        }
                    }
                }
            }
            trim(deeper);
            if (g_reorder)
                for (Entry& e : deeper) reorder(e);
            layer = std::move(deeper);
        }
        trim(next);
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

}  // namespace

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "", weights, out_path;
    int games = 18, sims = 200, corp = -1;
    size_t width = 500;
    int threads = 16, noise = 1;
    unsigned seed = 1;
    std::vector<int> corps;  // empty: all
    double lambda = 0, late_prior = -1;
    std::string rank = "policy", extra_tag;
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
        else if (k == "--seed") seed = std::strtoul(v, nullptr, 10);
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
            guide = {&net, lambda, rank == "value"};
            tag = guide.use_value ? "_value" : "_policy" + std::to_string(static_cast<int>(lambda));
        }
        tag += extra_tag;
        std::atomic<int> todo{0};
        std::mutex lock;
        std::vector<std::thread> workers;
        for (int t = 0; t < threads; ++t)
            workers.emplace_back([&] {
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
    if (mode == "selfplay" && !net.load(weights.c_str())) {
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
