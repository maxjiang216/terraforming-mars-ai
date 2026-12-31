// Plays the real solo game (src/game/deal.hpp): the highest chance of terraforming Mars by the end of
// generation 14, and once that is done, the most points.
//
//   solo selfplay --games N --out FILE [--weights W] [--missing M] [--noise X] [--random E] [--keep K]
//   solo beams --games N --limit L                     what beams miss against the full search
//   solo eval --games N [--weights W] [--width B]      results on fixed deals, seeds from --seed
//   solo show --seed S --weights W [--width B]         prints one game
//   solo advise --weights W                            answers for web/server.py; see src/solo/advisor.hpp
//   solo check --games N --weights W                   the full search against brute force
//   solo locks --seeds FILE --weights W --limit B      from when on a win was certain; see src/solo/lock.hpp
//   solo hindsight --games N --weights W --out FILE [--limit KICKS]  points lost by where tiles went; see src/solo/hindsight.hpp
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
// --spots K lets the search choose between up to K more spaces for each tile (4: the best by kind of bonus, 9: all).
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
#include <functional>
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

#include "../game/deal.hpp"
#include "../inference/gpu_value.hpp"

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
#ifndef GONE_CARDS
#define GONE_CARDS 0  // 1: also inputs for cards that will not come again (played events, sold, passed over)
#endif
constexpr int kLayers = 6;  // kinds of tile on the map
constexpr int kFeatures = kScalar + (3 + GONE_CARDS) * kMaxCards + kLayers * kSpaces;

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
    // Hand cards by their limits: playable now, within two steps, too late for good.
    const int slack = 2 * (s.corp == Corp::Inventrix) + 2 * g.played[adaptation] + 2 * g.special_design;
    int now = 0, soon = 0, late = 0;
    for (size_t c = d.hand._Find_first(); c < kMaxCards; c = d.hand._Find_next(c)) {
        const Card& card = cards()[c];
        if (ready(g, card, slack)) ++now;
        else if (s.temp > card.max_temp + slack || s.oxygen > card.max_oxygen + slack || s.oceans > card.max_oceans + slack) ++late;
        else soon += ready(g, card, slack + 2);
    }
    i = 116;
    add(now / 10.f), add(soon / 10.f), add(late / 10.f);
    // What tiles are worth beside each other: city points now, room beside cities, and the most the next tile could add.
    const Mask green_all = s.greeneries | s.neutral_greeneries;
    const Mask empty = ~(s.ocean_tiles | green_all | s.cities | s.neutral_cities | s.special_tiles);
    static const Mask land = [] {
        Mask m = 0;
        for (int k = 0; k < kSpaces; ++k) if (!board()[k].ocean_area && !board()[k].noctis) m |= bit(k);
        return m;
    }();
    int city_vp = 0;
    Mask room = 0;
    for (Mask m = s.cities; m; m &= m - 1) {
        const Mask around = board()[std::countr_zero(m)].neighbours;
        city_vp += std::popcount(around & green_all), room |= around & land & empty;
    }
    auto most = [&](Tile tile, Mask beside) {
        int top = 0;
        if (beside) for (Mask m = legal_spaces(s, tile); m; m &= m - 1) top = std::max(top, std::popcount(board()[std::countr_zero(m)].neighbours & beside));
        return top;
    };
    add(city_vp / 10.f), add(std::popcount(room) / 10.f);
    add(most(Tile::Greenery, s.cities) / 3.f), add(most(Tile::City, green_all) / 3.f);
    add((d.seen & ~d.hand & ~g.played).count() / 30.f);  // cards gone: played events, sold, passed over
    i = kScalar;
    for (const CardSet* set : {&g.played, &d.hand}) {
        for (size_t c = set->_Find_first(); c < kMaxCards; c = set->_Find_next(c)) x.add(i + static_cast<int>(c), 1);
        i += kMaxCards;
    }
    for (size_t c = g.played._Find_first(); c < kMaxCards; c = g.played._Find_next(c))
        x.add(i + static_cast<int>(c), g.acted[c] ? 1.f : g.counter[c] / 4.f);
    i += kMaxCards;
    if (GONE_CARDS) {
        const CardSet gone = d.seen & ~d.hand & ~g.played;
        for (size_t c = gone._Find_first(); c < kMaxCards; c = gone._Find_next(c)) x.add(i + static_cast<int>(c), 1);
        i += kMaxCards;
    }
    for (Mask layer : {s.greeneries, s.cities, s.ocean_tiles, s.special_tiles, s.neutral_cities, s.neutral_greeneries}) {
        for (; layer; layer &= layer - 1) x.add(i + std::countr_zero(layer), 1);
        i += kSpaces;
    }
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
    double base = 1;  // with vp: worth of a win before its points
    int buy = 0;  // sets of cards to take whose follow-up is searched (with --full); 0: the net alone decides
    int grow = 0, grow_first = 0;  // with buy: also search no card, each card alone, and up to so many sets built from the good ones (of 4 cards, of the first 10)
    double gift = 0;     // self-play: share of games that must also take one random card, and never sell it
    bool no_sale = false;  // self-play: no card is ever sold
    int convert = 7;  // never end a generation with heat (1) or plants (2) that could be converted, or a free action (4); see must_convert()
    double proof = 3;  // where waiting with a conversion is left open: the points it must seem to gain to be chosen
    bool hold = true;  // cards are sold only for money that is used before the next cards are seen
    int lock = 0;  // width of the search for a certain win (src/solo/lock.hpp), which is then never given up; 0: off
    int rescue = 0;  // self-play: width of the search for a lock in lost games, played on from there as a win; see selfplay()
    int lock_tries = 8;  // plans, and sets of cards, looked at for one that keeps or gives such a win
    int spots = 0;  // other spaces tried for each tile, at most 3; 0: the engine's fixed rule
    int alike = 0;  // beam: of the same move from the same position, on other spaces or with other cards sold for it, only the best so many are kept; 0: all
    int bundle = 0;  // cards are sold together with the move that needs their money, not one by one: 1 in the beam, 2 in the full search, 3 both
    int blank = 0;  // a card still to come is worth at least the 1 M€ it sells for: 1 before the last generation (floors()), 2 in it (drawn_blank()), 3 both
    double explore = 0;  // self-play: chance that a tile goes to a random legal space, in the games of --spread, so that every space is learned in the end
    int loan = 0;  // hindsight: see src/solo/hindsight.hpp
    double spread = 0;  // self-play: share of games that try the best spaces by kind of bonus (spots 4) for each tile, so that the net learns what they are worth
    std::string weights, out, seeds;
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

#include "lock.hpp"

struct Player {
    const Net* net;  // null: rough()
    Options o;
    std::mt19937_64 rng;
    std::vector<int> moves;
    long evaluations = 0;
    double found = 0;  // value of the sequence that plan() or full() returned last
    struct Plan {
        std::vector<int> moves; double value; Deal end; bool waits = false; bool locked = false;
        std::vector<int> lock = {}; CardSet own = {};  // advise(): the win that is certain from `end` on, and Lock::own of it
    };
    std::vector<Plan>* plans = nullptr;      // for advise(): the best few end points
    std::vector<Plan>* tops = nullptr;       // of plan(): the best --lock-tries end points
    std::function<void(const CardSet*, int)> acts;  // told each set taken (else null) and each move, before it is played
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
            if (o.vp > 0) return d.terraformed() ? o.base + o.vp * (deal_vp(d) + d.g.s.money * 1e-3) : -o.missing * d.g.s.steps_left();
            return d.terraformed() ? 2 + (deal_vp(d) + d.g.s.money * 1e-3) / 100 : -o.missing * d.g.s.steps_left();
    }
    double combine(const Deal& d, const std::array<float, kOutputs>& out) const {
        if (o.vp > 0) {
            const double win = d.terraformed() ? 1 : out[Win];
            return win * (o.base + o.vp * (out[Points] + out[Money] * 1e-3)) - (d.terraformed() ? 0 : o.missing * std::clamp<float>(out[Missing], 0, d.g.s.steps_left()));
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

    // What best_choice() found to follow the set it took, so that finish() need not search again.
    // --gift: from this generation on (0: not in this game), the next offer gives one more card, at random.
    int gift_from = 0;
    CardSet gifts;  // not to be sold
    int gift_card = -1, gift_gen = 0;  // what was given, and when
    bool barred(const Deal& d, int move) const { return is_sale(move) && d.phase == Phase::Act && (o.no_sale || gifts[move - kSell]); }
    // Ending the generation now would waste a conversion that is never worse than waiting (user's rule):
    // the step is gained a generation earlier. Not if it shuts out a card in hand or still to come by
    // its highest temperature or oxygen, nor for Helion's heat (it is money).
    // Ends a generation with a conversion undone that must_convert() leaves open.
    bool waits(const Deal& d, const std::vector<int>& legal, int move) const {
        const int which = o.convert & 3;
        return o.proof > 0 && which && move == kPass && d.phase == Phase::Act && must_convert(d, legal, which | which << 3);
    }
    static int card(const std::string& name) {
        for (int i = 0; i < kMaxCards; ++i) if (cards()[i].name == name) return i;
        throw std::runtime_error("no card " + name);
    }
    // Moves that another one beats (user's rules). Space Elevator turns a steel, worth 3 M€ at most, into 5: at once,
    // unless Electro Catapult may want it. An ocean of 18 M€ waits for cards that place one for less.
    // True if only one move is left.
    bool narrow(const Deal& d, std::vector<int>& moves) const {
        if (!(o.convert & 4) || d.phase != Phase::Act) return false;
        // A dead card is sold at once, before anything else (user's rule): it will never be worth more than its 1 M€.
        static const std::vector<int> limited = [] {
            std::vector<int> out;
            for (int i = 0; i < kMaxCards; ++i) if (const Card& c = cards()[i]; c.max_temp < 99 || c.max_oxygen < 99 || c.max_oceans < 99) out.push_back(i);
            return out;
        }();
        for (int i : limited)
            if (d.hand[i] && !barred(d, kSell + i) && dead(d, i)) {
                moves.assign(1, kSell + i);
                return true;
            }
        static const int elevator = card("Space Elevator"), catapult = card("Electro Catapult");
        static const int pumping = card("Aquifer Pumping"), europa = card("Water Import From Europa");
        auto can = [&](int m) { return std::find(moves.begin(), moves.end(), m) != moves.end(); };
        const Game& g = d.g;
        if (g.played[elevator] && !(g.played[catapult] && !g.acted[catapult]) && can(kUse + 2 * elevator)) {
            moves.assign(1, kUse + 2 * elevator);
            return true;
        }
        // No greenery of 23 M€ while plants can make one (user's rule): the same tile, and the M€ stay. Not while Electro
        // Catapult may want the plants.
        if (can(kStandard + static_cast<int>(Action::ConvertPlants)) && !(g.played[catapult] && !g.acted[catapult]))
            std::erase_if(moves, [](int m) { return m >= 0 && without_space(m) == kStandard + static_cast<int>(Action::Greenery); });
        if ((g.played[pumping] && can(kUse + 2 * pumping)) || (g.played[europa] && can(kUse + 2 * europa)))
            std::erase_if(moves, [](int m) { return without_space(m) == kStandard + static_cast<int>(Action::Aquifer); });
        return false;
    }
    // Card actions that must not be left unused at the end of a generation, though they cost something: steel to
    // M€; heat to TR once the temperature is at its maximum; in the last generation titanium to a point.
    static bool must_use(const Deal& d, const std::vector<int>& legal) {
        static const int elevator = card("Space Elevator"), catapult = card("Electro Catapult");
        static const int caretaker = card("Caretaker Contract"), trapping = card("Local Heat Trapping"), fleet = card("Security Fleet");
        const Game& g = d.g;
        auto can = [&](int id, int option) {
            return g.played[id] && !g.acted[id] && std::find(legal.begin(), legal.end(), kUse + 2 * id + option) != legal.end();
        };
        return can(elevator, 0) || can(catapult, 1) || (d.generation() == kLastGeneration && can(fleet, 0)) ||
               (g.s.temp == kTempSteps && g.s.corp != Corp::Helion && !d.hand[trapping] && can(caretaker, 0));
    }
    static bool must_convert(const Deal& d, const std::vector<int>& legal, int which) {
        if (d.phase != Phase::Act) return false;
        if (which & 4 && must_use(d, legal)) return true;
        // Actions of cards that cost nothing and only give something (Extreme-Cold Fungus: a plant).
        static const auto free = [] {
            std::vector<bool> out(kMoves);
            for (int i = 0; i < kMaxCards; ++i) {
                const Card& c = cards()[i];
                for (size_t k = 0; k < c.actions.size() && k < 2; ++k) {
                    const CardAction& a = c.actions[k];
                    const bool costs = std::any_of(a.spend.begin(), a.spend.end(), [](int x) { return x; }) ||
                                       std::any_of(a.prod.begin(), a.prod.end(), [](int x) { return x < 0; }) || a.buy || a.need_counter;
                    out[kUse + 2 * i + k] = !costs && !a.temperature && !a.oxygen && !a.ocean && !a.feed && !a.reveal && c.special != Special::PowerInfrastructure;
                }
            }
            return out;
        }();
        if (which & 4) for (int m : legal) if (m >= kUse && m < kMoves && free[m]) return true;
        const State& s = d.g.s;
        constexpr int kHeat = kStandard + static_cast<int>(Action::ConvertHeat), kPlants = kStandard + static_cast<int>(Action::ConvertPlants);
        auto can = [&](int m) { return std::find(legal.begin(), legal.end(), m) != legal.end(); };
        const bool heat = (which & 1) && s.corp != Corp::Helion && s.heat >= 8 && s.temp < kTempSteps && can(kHeat);
        const bool plants = (which & 2) && s.plants >= (s.corp == Corp::Ecoline ? 7 : 8) && s.oxygen < kMaxOxygen && can(kPlants);
        if (!heat && !plants) return false;
        struct Limited { int card, temp, oxygen; };
        static const auto limited = [] {
            std::vector<Limited> out;
            for (int i = 0; i < kMaxCards; ++i) {
                const Card& c = cards()[i];
                if (c.max_temp < 99 || c.max_oxygen < 99) out.push_back({i, c.max_temp, c.max_oxygen});
            }
            return out;
        }();
        static const int adaptation = card("Adaptation Technology"), herbivores = card("Herbivores");
        bool warm_ok = true, grow_ok = !d.hand[herbivores] && d.seen[herbivores];  // Herbivores, in hand or still to come, gain from each later greenery
        const int slack = (s.corp == Corp::Inventrix ? 2 : 0) + (d.g.played[adaptation] ? 2 : 0);
        for (const Limited& c : limited) {
            if (!d.hand[c.card] && d.seen[c.card]) continue;  // played, sold or passed over
            const bool cold = s.temp == c.temp + slack;
            if (cold) warm_ok = false;
            if (s.oxygen == c.oxygen + slack || (cold && s.oxygen == 7)) grow_ok = false;
        }
        return (heat && (warm_ok || which & 8)) || (plants && (grow_ok || which & 16));  // 8, 16: without the exceptions
    }
    void add_gift(const Deal& d, CardSet& take) {
        if (!gift_from || d.generation() < gift_from || d.price != 3 || d.offer.count() < 4) return;
        std::vector<int> others;
        for (int i = 0; i < kMaxCards; ++i) if (d.offer[i] && !take[i]) others.push_back(i);
        if (others.empty() || static_cast<int>(take.count()) >= most_choices(d)) return;
        const int card = others[rng() % others.size()];
        take.set(card), gifts.set(card), gift_from = 0, gift_card = card, gift_gen = d.generation();
    }
    std::vector<int> planned;
    uint64_t planned_for = 0;
    static uint64_t key(const Deal& d) { return hash(d) + static_cast<uint64_t>(d.g.s.corp) * 0x9E3779B97F4A7C15ull; }

    // Moves from d with the cards that must be sold for them: exactly as many as the move is short of money (a card
    // is worth as much later, and never less in hand). Not for Helion, whose heat pays too.
    struct Offer { int move; CardSet sold; };
    bool bundles(const Deal& d, int where) const { return (o.bundle & where) && o.hold && d.phase == Phase::Act && d.g.s.corp != Corp::Helion; }
    bool offers(const Deal& d, int where, std::vector<Offer>& out) {
        out.clear();
        deal_moves(d, moves, o.spots);
        const bool only = narrow(d, moves);
        const bool stay = o.convert && must_convert(d, moves, o.convert);
        const bool bundle = !only && bundles(d, where);  // a dead card is sold by itself
        std::vector<int> own;
        for (int i = 0; i < kMaxCards; ++i) if (d.hand[i] && !barred(d, kSell + i)) own.push_back(i);
        for (int m : moves) {
            if (barred(d, m) || (stay && m == kPass) || (bundle && is_sale(m))) continue;
            out.push_back({m, {}});
            if (bundle && m == kPass && d.generation() == kLastGeneration) for (int i : own) out.back().sold.set(i);
        }
        if (!bundle || own.empty()) return only;
        std::vector<int> known, now;
        deal_moves(d, known, o.spots);
        std::sort(known.begin(), known.end());
        Deal rich = d;
        for (size_t k = 1; k <= own.size(); ++k) {
            ++rich.g.s.money;
            deal_moves(rich, now, o.spots);
            std::vector<int> fresh;
            for (int m : now) if (!std::binary_search(known.begin(), known.end(), m)) fresh.push_back(m);
            if (fresh.empty()) continue;
            known = now;
            std::sort(known.begin(), known.end());
            narrow(rich, now);
            for (int m : fresh) {
                if (std::find(now.begin(), now.end(), m) == now.end()) continue;
                std::vector<int> can;  // not the card that is played
                for (int i : own) can.push_back(i);
                CardSet sold;
                auto pick = [&](auto& self, size_t from, size_t left) -> void {
                    if (!left) { out.push_back({m, sold}); return; }
                    for (size_t i = from; i + left <= can.size(); ++i) sold.set(can[i]), self(self, i + 1, left - 1), sold.reset(can[i]);
                };
                pick(pick, 0, k);
            }
        }
        return only;
    }
    static bool play(Deal& d, const Offer& f) {  // false: the move needs a card that was sold
        for (size_t i = f.sold._Find_first(); i < kMaxCards; i = f.sold._Find_next(i)) deal_play(d, kSell + static_cast<int>(i));
        if (f.sold.any() && f.move != kPass && !deal_legal(d, f.move)) return false;
        deal_play(d, f.move);
        return true;
    }
    static void back(std::vector<int>& path, int move, const CardSet& sold) {  // paths are collected from the end
        path.push_back(move);
        for (int i = kMaxCards; i-- > 0;) if (sold[i]) path.push_back(kSell + i);
    }
    // --blank. In the last generation the search goes on through a draw, with 1 M€ for each unknown card: whatever
    // comes up is worth that much, and the end is counted in exact points instead of the net's guess. The path stops at the draw.
    bool drawn_blank(const Deal& before, Deal& d) const {
        if (!(o.blank & 2) || d.phase != Phase::Reveal || before.generation() != kLastGeneration) return false;
        Lock::settle_blank(d);
        return true;
    }
    // Before that: a position with cards to come is worth no less than the same one with 1 M€ for each.
    template <class At>
    void floors(const Deal& start, int n, At at, std::vector<double>& scores) {
        if (!(o.blank & 1) || start.generation() == kLastGeneration) return;
        std::vector<int> which;
        std::vector<Deal> blank;
        for (int i = 0; i < n; ++i)
            if (const Deal& d = at(i); d.phase == Phase::Reveal && d.generation() == start.generation()) {
                which.push_back(i), blank.push_back(d);
                Lock::settle_blank(blank.back());
            }
        std::vector<double> least;
        values(static_cast<int>(blank.size()), [&](int i) -> const Deal& { return blank[i]; }, least);
        for (size_t k = 0; k < which.size(); ++k) scores[which[k]] = std::max(scores[which[k]], least[k]);
    }
    static bool sells_any(const std::vector<int>& path, const CardSet& of) {
        return std::any_of(path.begin(), path.end(), [&](int m) { return is_sale(m) && of[m - kSell]; });
    }

    // A card whose highest temperature, oxygen or number of oceans is passed for good, whatever may still help it
    // (user's rule): bought, it could only be sold at a loss. With Mars University any card can be discarded.
    static bool dead(const Deal& d, int id) {
        const Card& c = cards()[id];
        if (c.max_temp == 99 && c.max_oxygen == 99 && c.max_oceans == 99) return false;
        static const int adaptation = card("Adaptation Technology"), design = card("Special Design"), university = card("Mars University");
        const State& s = d.g.s;
        auto held = [&](int i) { return d.hand[i] || d.offer[i]; };
        if (d.g.played[university] || held(university)) return false;
        const int slack = (s.corp == Corp::Inventrix ? 2 : 0) + (d.g.played[adaptation] || held(adaptation) || !d.seen[adaptation] ? 2 : 0) +
                          (d.g.special_design || held(design) || !d.seen[design] ? 2 : 0);
        return s.temp > c.max_temp + slack || s.oxygen > c.max_oxygen + slack || s.oceans > c.max_oceans + slack;
    }
    // Takes a dead card that costs something, or one for nothing in place of another.
    static bool pointless(const Deal& d, const CardSet& take) {
        bool dead_in = false, live_out = false;
        for (size_t i = d.offer._Find_first(); i < kMaxCards; i = d.offer._Find_next(i)) (take[i] ? dead_in : live_out) |= dead(d, static_cast<int>(i)) == take[i];
        return dead_in && (d.price || live_out);
    }

    // The best set to take from an offer: all sets when few or when searching, else by single changes.
    std::pair<double, CardSet> best_choice(const Deal& d) {
        std::vector<int> ids;
        for (int i = 0; i < kMaxCards; ++i) if (d.offer[i]) ids.push_back(i);
        if (d.price) std::erase_if(ids, [&](int i) { return dead(d, i); });
        else std::stable_partition(ids.begin(), ids.end(), [&](int i) { return !dead(d, i); });
        const int n = static_cast<int>(ids.size()), most = most_choices(d);
        auto worth_of = [&](unsigned bits) {
            CardSet take;
            for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
            Deal next = d;
            choose(next, take);
            return value(next) + jitter();
        };
        // Cards that cost nothing are all taken: each sells for 1 M€, which locks count on.
        const int least = d.price ? 0 : most;
        unsigned best = (1u << least) - 1;
        double best_value = worth_of(best);
        std::vector<std::pair<double, unsigned>> ranked{{best_value, best}};
        if (n <= 4 || o.width > 0 || !d.price) {
            std::vector<Deal> next;
            std::vector<unsigned> sets;
            std::vector<double> scores;
            next.reserve(1u << n);
            sets.reserve(1u << n);
            for (unsigned bits = 1; bits < 1u << n; ++bits) {
                if (std::popcount(bits) > most || std::popcount(bits) < least || bits == best) continue;
                CardSet take;
                for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
                if (pointless(d, take)) continue;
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
        searched.clear();
        if (o.buy > 0 && o.full > 0 && ranked.size() > 1) {
            // Search what follows a set, so that nothing is bought only to be sold.
            best_value = -1e30;
            planned.clear();
            std::unordered_set<unsigned> tried;
            const double plain = ranked[0].first;  // of the empty set
            auto search = [&](unsigned bits, double guess) {
                tried.insert(bits);
                CardSet take;
                for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
                Deal next = d;
                choose(next, take);
                double v = guess;
                std::vector<int> then;
                if (next.phase == Phase::Act) {
                    std::vector<int> path = full(next);
                    if (path.empty()) path = plan(next);
                    v = found;
                    // Sold again before anything new is known: the smaller set is better, whatever the net says.
                    if (d.price && sells_any(path, take)) v -= 100;
                    then = std::move(path);
                }
                if (o.lock > 0) searched.push_back({v, take, then});
                if (v > best_value) best_value = v, best = bits, planned = std::move(then), planned_for = key(next);
                return v;
            };
            if (o.grow > 0 && d.price) {
                // No card and each card alone; then larger sets, by the sum of what their cards added alone.
                const double none = search(0, plain);
                std::vector<double> gain(n, -3);
                for (const auto& [guess, bits] : ranked)
                    if (std::popcount(bits) == 1) gain[std::countr_zero(bits)] = std::max(search(bits, guess) - none, -3.0);
                for (int left = n > 4 ? o.grow_first : o.grow; left > 0; --left) {
                    double top = best_value - 0.5, guess = 0;
                    unsigned next = 0;
                    for (const auto& [net_guess, bits] : ranked) {
                        if (std::popcount(bits) < 2 || tried.count(bits)) continue;
                        double sum = none;
                        for (int i = 0; i < n; ++i) if (bits >> i & 1) sum += gain[i];
                        if (sum > top) top = sum, next = bits, guess = net_guess;
                    }
                    if (!next) break;
                    search(next, guess);
                }
            }
            // The sets the net likes best.
            const size_t few = std::min<size_t>(ranked.size(), o.buy);
            std::partial_sort(ranked.begin(), ranked.begin() + few, ranked.end(), std::greater<>());
            for (size_t k = 0; k < few; ++k)
                if (!tried.count(ranked[k].second)) search(ranked[k].second, ranked[k].first);
        }
        if (o.lock > 0 && searched.empty())  // nothing was searched: go by the net
            for (const auto& [v, bits] : ranked) {
                CardSet take;
                for (int i = 0; i < n; ++i) if (bits >> i & 1) take.set(ids[i]);
                searched.push_back({v, take, {}});
            }
        if (n && blunder()) {  // one card more or less
            unsigned bits = best ^ 1u << rng() % n;
            if (std::popcount(bits) <= most && std::popcount(bits) >= least) best = bits;
        }
        CardSet take;
        for (int i = 0; i < n; ++i) if (best >> i & 1) take.set(ids[i]);
        return {best_value, take};
    }

    int greedy(const Deal& d) {
        deal_moves(d, moves, o.spots);
        narrow(d, moves);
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
        struct Step { int parent, move; CardSet sold = {}; bool drew = false; };
        struct Item { Deal d; int step; double value; };
        std::vector<Step> steps{{-1, -1}};
        std::vector<Item> layer{{start, 0, 0}}, next, children;  // of an item, `step` is the parent until it is kept
        std::vector<Offer> list, played;
        std::vector<int> order;
        std::vector<bool> dropped;
        std::vector<bool> waiting, drew;
        std::vector<double> scores;
        std::unordered_set<uint64_t> seen;
        int best_step = -1;
        double best_value = -1e30;
        struct Top { double value; int step; Deal d; };
        std::vector<Top> top;
        while (!layer.empty()) {
            next.clear(), children.clear(), played.clear(), waiting.clear(), drew.clear();
            for (const Item& at : layer) {
                const bool only = offers(at.d, 1, list);
                for (const Offer& f : list) {
                    const int m = f.move;
                    // Sales in one order only.
                    if (is_sale(m) && !only && at.d.phase == Phase::Act && at.step && steps[at.step].move > m) continue;
                    Deal child = at.d;
                    if (!play(child, f)) continue;
                    const bool through = drawn_blank(start, child);
                    if (!seen.insert(hash(child)).second) continue;
                    children.push_back({child, at.step, 0}), played.push_back(f), waiting.push_back(waits(at.d, moves, m)), drew.push_back(through);
                }
            }
            // The whole layer at once, for the GPU.
            values(static_cast<int>(children.size()), [&](int i) -> const Deal& { return children[i].d; }, scores);
            floors(start, static_cast<int>(children.size()), [&](int i) -> const Deal& { return children[i].d; }, scores);
            dropped.assign(children.size(), false);
            if (o.alike > 0) {
                order.clear();
                for (size_t i = 0; i < children.size(); ++i)
                    if (children[i].d.phase != Phase::Reveal && children[i].d.phase != Phase::Over && !is_sale(played[i].move)) order.push_back(static_cast<int>(i));
                auto kind = [&](int i) { return std::pair(children[i].step, without_space(played[i].move)); };
                std::sort(order.begin(), order.end(), [&](int a, int b) { return kind(a) != kind(b) ? kind(a) < kind(b) : scores[a] != scores[b] ? scores[a] > scores[b] : a < b; });
                for (size_t k = o.alike; k < order.size(); ++k) dropped[order[k]] = kind(order[k]) == kind(order[k - o.alike]);
            }
            for (size_t i = 0; i < children.size(); ++i) {
                if (dropped[i]) continue;
                const Deal& child = children[i].d;
                const bool leaf = child.phase == Phase::Reveal || child.phase == Phase::Over;
                const double v = scores[i] + (leaf ? jitter() : 0) - (waiting[i] && o.vp > 0 ? o.proof : 0);  // as in full()
                const bool good = tops && leaf && (static_cast<int>(top.size()) < o.lock_tries || v > top.back().value);
                if (leaf && v <= best_value && !good) continue;
                if (!leaf && static_cast<int>(next.size()) >= 4 * o.width) {
                    std::nth_element(next.begin(), next.begin() + o.width, next.end(),
                                     [](const Item& a, const Item& b) { return a.value > b.value; });
                    next.resize(o.width);
                }
                steps.push_back({children[i].step, played[i].move, played[i].sold, drew[i]});
                if (good) {
                    if (static_cast<int>(top.size()) == o.lock_tries) top.pop_back();
                    const auto at = std::find_if(top.begin(), top.end(), [&](const Top& t) { return t.value < v; });
                    top.insert(at, {v, static_cast<int>(steps.size()) - 1, child});
                }
                if (leaf && v > best_value) best_value = v, best_step = static_cast<int>(steps.size()) - 1;
                else if (!leaf) next.push_back({child, static_cast<int>(steps.size()) - 1, v});
            }
            if (static_cast<int>(next.size()) > o.width) {
                std::nth_element(next.begin(), next.begin() + o.width, next.end(),
                                 [](const Item& a, const Item& b) { return a.value > b.value; });
                next.resize(o.width);
            }
            std::swap(layer, next);
        }
        found = best_value;
        // The path to a step, up to the first draw.
        auto path_to = [&](int s) {
            std::vector<int> path;
            for (; steps[s].parent >= 0; s = steps[s].parent) {
                if (steps[s].drew) path.clear();
                back(path, steps[s].move, steps[s].sold);
            }
            std::reverse(path.begin(), path.end());
            return path;
        };
        if (tops) {
            for (const Top& t : top) {
                std::vector<int> path = path_to(t.step);
                Deal end = start;
                for (int m : path) deal_play(end, m);
                tops->push_back({std::move(path), t.value, end});
            }
        }
        return path_to(best_step);
    }

    // Every position up to the next unknown card, each once whatever the order of moves, and without
    // those that another one beats (Amounts). Only the end points (a draw, or the end of the
    // generation) are scored. Empty if there are more than o.full positions.
    std::vector<int> full(const Deal& start) {
        struct Node { int parent; int move; bool waits = false; CardSet sold = {}; bool drew = false; };
        std::vector<Offer> list;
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
            const bool only = offers(at.d, 2, list);
            for (const Offer& f : list) {
                const int m = f.move;
                // Sales come first, in one order: money sooner never hurts, and the hand does not
                // grow before the next draw.
                const bool sale = is_sale(m) && at.d.phase == Phase::Act;
                if (sale && !only && (!at.selling || nodes[at.node].move > m)) continue;
                Deal next = at.d;
                if (!play(next, f)) continue;
                const bool through = drawn_blank(start, next);
                const uint64_t key = hash(next, false);
                const int id = static_cast<int>(nodes.size());
                if (!seen.add(key, Amounts(next))) continue;
                if (id >= o.full) {
                    ++stats.over;
                    stats.grow += clock() - t0;
                    return {};
                }
                nodes.push_back({at.node, m, waits(at.d, moves, m), f.sold, through});
                if (next.phase == Phase::Act || next.phase == Phase::Discard)
                    open.push_back({next, id, at.selling && !through && (sale || only || at.d.phase == Phase::Discard)});
                else
                    ends.add(next, id);
            }
        }
        stats.ends += ends.list.size();
        std::erase_if(ends.list, [&](const Endpoints::End& e) { return seen.beaten[e.node]; });
        const double t1 = clock();
        thread_local std::vector<double> scores;
        values(static_cast<int>(ends.list.size()), [&](int i) -> const Deal& { return ends[i]; }, scores);
        floors(start, static_cast<int>(ends.list.size()), [&](int i) -> const Deal& { return ends[i]; }, scores);
        // The path to a node, up to the first draw.
        auto path_to = [&](int n) {
            std::vector<int> path;
            for (; nodes[n].parent >= 0; n = nodes[n].parent) {
                if (nodes[n].drew) path.clear();
                back(path, nodes[n].move, nodes[n].sold);
            }
            std::reverse(path.begin(), path.end());
            return path;
        };
        for (size_t i = 0; i < ends.list.size(); ++i) if (nodes[ends.list[i].node].waits) scores[i] -= o.vp > 0 ? o.proof : 0;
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
            // Also, for each card in hand that none of these plays (not events), the best end points of three different sets of cards: the net can
            // be wrong about a card, and only plans that are listed get played out.
            order.resize(n);
            std::vector<int> more;
            for (size_t c = start.hand._Find_first(); c < kMaxCards; c = start.hand._Find_next(c)) {
                if (std::any_of(order.begin(), order.end(), [&](int i) { return ends[i].g.played[c]; })) continue;
                std::unordered_map<CardSet, int> by;  // of the cards in play
                for (size_t i = 0; i < ends.list.size(); ++i) {
                    if (!ends[i].g.played[c]) continue;
                    const auto [at, fresh] = by.try_emplace(ends[i].g.played, static_cast<int>(i));
                    if (!fresh && scores[i] > scores[at->second]) at->second = static_cast<int>(i);
                }
                std::vector<int> tops;
                for (const auto& [set, i] : by) tops.push_back(i);
                std::sort(tops.begin(), tops.end(), [&](int a, int b) { return scores[a] > scores[b]; });
                if (tops.size() > 3) tops.resize(3);
                for (int i : tops) if (std::find(more.begin(), more.end(), i) == more.end()) more.push_back(i);
            }
            std::sort(more.begin(), more.end(), [&](int a, int b) { return scores[a] > scores[b]; });
            if (more.size() > 6) more.resize(6);
            order.insert(order.end(), more.begin(), more.end());
            for (size_t k = 0; k < order.size(); ++k) {
                Plan plan{{}, scores[order[k]], ends[order[k]], nodes[ends.list[order[k]].node].waits};
                plan.moves = path_to(ends.list[order[k]].node);
                if (o.blank) {  // where the path really ends: at the draw
                    plan.end = start;
                    for (int m : plan.moves) deal_play(plan.end, m);
                }
                plans->push_back(std::move(plan));
            }
        }
        if (kept_ends) for (size_t i = 0; i < ends.list.size(); ++i) kept_ends->push_back(ends[i]);
        stats.positions += nodes.size(), stats.scored += ends.list.size();
        stats.grow += t1 - t0, stats.score += clock() - t1;
        found = best_value;
        return best < 0 ? std::vector<int>{} : path_to(best);
    }

    // Without the sales whose money the path does not need (user's rule): a card sells for the same next
    // generation, when more is known. Not at the end of the game.
    static bool keep_unsold(const Deal& d, std::vector<int>& path, CardSet* kept = nullptr) {
        auto run = [&](const std::vector<int>& moves, Deal& at) {
            at = d;
            for (int m : moves) {
                if (!deal_legal(at, m)) return false;
                deal_play(at, m);
            }
            return true;
        };
        Deal end;
        if (std::none_of(path.begin(), path.end(), is_sale) || !run(path, end) || end.phase == Phase::Over) return false;
        const Phase phase = end.phase;
        const int heat = end.g.s.heat;  // Helion would pay with heat instead, which a later sale does not bring back
        bool any = false;
        for (size_t i = path.size(); i-- > 0;) {
            if (!is_sale(path[i])) continue;
            std::vector<int> before(path.begin(), path.begin() + i), less = path;
            less.erase(less.begin() + i);
            Deal at;
            run(before, at);
            if (at.phase == Phase::Act && dead(at, path[i] - kSell)) continue;  // sold at once in any case
            if (at.phase != Phase::Act || !run(less, at) || at.phase != phase || at.g.s.heat != heat) continue;  // a discard, or the money is needed
            if (kept) kept->set(path[i] - kSell);
            path = std::move(less), any = true;
        }
        return any;
    }

    // Without Hired Raiders for steel that lies idle until the next generation (user's rule): played then, the
    // card gives the same, and Media Group may have come. Interplanetary Cinematics earns on it now.
    static bool delay_idle(const Deal& d, std::vector<int>& path) {
        static const int raiders = card("Hired Raiders");
        const auto it = std::find(path.begin(), path.end(), kPlay + raiders);
        if (it == path.end() || d.generation() == kLastGeneration) return false;
        std::vector<int> less = path;
        less.erase(less.begin() + (it - path.begin()));
        Deal with = d, without = d;
        for (int m : path) deal_play(with, m);
        for (int m : less) {
            if (!deal_legal(without, m)) return false;
            deal_play(without, m);
        }
        const State &a = with.g.s, &b = without.g.s;
        if (with.generation() == d.generation() || with.phase != without.phase || a.steel - b.steel != 2 || b.money < a.money ||
            b.heat != a.heat || b.titanium != a.titanium || b.plants != a.plants || b.tr != a.tr) return false;
        path = std::move(less);
        return true;
    }

    // In the last generation, plants become greeneries before passing instead of after it (user's rule):
    // the same spaces, but with what the space and other cards give. Never for fewer points.
    static bool plant_before_end(const Deal& d, std::vector<int>& path, bool exact) {
        if (path.empty() || path.back() != kPass || d.generation() != kLastGeneration) return false;
        const int per = d.g.s.corp == Corp::Ecoline ? 7 : 8;
        Deal at = d;
        for (size_t i = 0; i + 1 < path.size(); ++i) deal_play(at, path[i]);
        if (at.phase != Phase::Act || at.generation() != kLastGeneration) return false;
        auto ending = [&](Deal x) {
            Lock::settle_blank(x);
            if (x.phase == Phase::Discard) deal_play(x, kPass);
            deal_play(x, kPass);
            return exact ? best_last_greeneries(x) : std::pair<int, Mask>{deal_vp(x), last_greeneries(x)};
        };
        bool any = false;
        while (at.phase == Phase::Act && at.g.s.plants >= per) {
            const auto [points, spaces] = ending(at);
            int best = -1, top = points - 1;
            Deal after;
            for (Mask m = spaces; m; m &= m - 1) {
                const int move = with_space(kStandard + static_cast<int>(Action::ConvertPlants), std::countr_zero(m));
                if (!deal_legal(at, move)) continue;
                Deal next = at;
                deal_play(next, move);
                const int vp = ending(next).first;
                if (vp > top) top = vp, best = move, after = next;
            }
            if (best < 0) break;
            path.insert(path.end() - 1, best), at = after, any = true;
        }
        if (at.phase != Phase::Act) path.pop_back();  // a card is drawn first
        return any;
    }

    // --lock: a plan that wins whatever comes up, from the position at hand on; empty if none is known.
    std::vector<int> held;
    CardSet held_hand;  // Lock::own of it
    bool ever_held = false;
    void hold() { held = finder.moves, held_hand = finder.own, ever_held = true; }
    struct Set { double value; CardSet take; std::vector<int> then; };
    std::vector<Set> searched;  // by best_choice()
    // Generations' searches whose own choice kept a lock, another choice, only the lock's plan; other sets taken; locks lost (never).
    struct Locks { long kept = 0, other = 0, followed = 0, sets = 0, broken = 0, lost = 0; } locks;
    Lock finder;

    // Whether the position after `path` still has a lock; it is then in finder.moves.
    bool ends_locked(Deal d, const std::vector<int>& path) {
        for (int m : path) deal_play(d, m);
        if (d.phase == Phase::Over) return finder.moves.clear(), finder.own = d.hand, d.terraformed();
        Lock::settle_blank(d);
        return finder.find(d, o.lock);
    }
    // The path to follow from d instead of `path`, so that a lock is kept, or gained if there is one.
    std::vector<int> keep_lock(const Deal& d, std::vector<int> path) {
        if (d.phase != Phase::Act && d.phase != Phase::Discard) return path;
        if (!held.empty()) held = Lock::adapt(d, held, held_hand), held_hand = d.hand, locks.broken += held.empty();
        if (ends_locked(d, path)) {
            hold(), ++locks.kept;
            return path;
        }
        if (held.empty() && !finder.find(d, o.lock)) return path;
        if (held.empty()) hold();
        std::vector<Plan> ends;
        tops = &ends;
        plan(d);
        tops = nullptr;
        for (const Plan& p : ends) {
            if (p.moves == path || !ends_locked(d, p.moves)) continue;
            hold(), ++locks.other;
            return p.moves;
        }
        ++locks.followed;
        Deal at = d;
        path.clear();
        while (!held.empty() && (at.phase == Phase::Act || at.phase == Phase::Discard)) {
            deal_play(at, held.front());
            path.push_back(held.front());
            held.erase(held.begin());
        }
        return path;
    }
    // The set to take: the best one with a lock, if there is any; else the given one. Its worth in `v`:
    // a certain win counts as one, whatever the net says.
    CardSet locked_choice(const Deal& d, CardSet set, double& v) {
        if (d.price != 3) return set;
        std::stable_sort(searched.begin(), searched.end(), [](const Set& a, const Set& b) { return a.value > b.value; });
        if (static_cast<int>(searched.size()) > o.lock_tries) searched.resize(o.lock_tries);
        for (const Set& s : searched) {
            Deal next = d;
            choose(next, s.take);
            Lock::settle_blank(next);
            if (next.phase != Phase::Act || !finder.find(next, o.lock)) continue;
            if (net) {
                auto out = net->evaluate(next);
                out[Win] = 1;
                v = std::max(s.value, combine(next, out));
            }
            if (s.take != set) ++locks.sets, planned.clear();
            hold();
            return s.take;
        }
        return held.empty() ? set : (planned.clear(), CardSet{});
    }

    // Plays a deal to the end; calls see(position) for each position reached that the net scores,
    // and say(text) with what happens.
    template <class See, class Say>
    Deal play_out(uint64_t seed, See see, Say say) {
        const Setup setup = shuffle_setup(seed);
        Deal best;
        CardSet take;
        std::vector<int> first;
        CardSet first_hand;
        double best_value = -1e30;
        for (Corp corp : setup.corps) {
            Deal d = new_deal(setup, corp);
            reveal(d, setup.deck);
            auto [v, cards_taken] = best_choice(d);
            if (o.lock > 0) held.clear(), cards_taken = locked_choice(d, cards_taken, v);
            if (o.random > 0 && corp == setup.corps[1] && rng() % 10 == 0) v = 1e30;  // see every corporation
            if (v > best_value) best_value = v, best = d, take = cards_taken, first = held, first_hand = held_hand;
        }
        held = first, held_hand = first_hand, ever_held = !held.empty();
        Deal d = best;
        auto bought = [&](const Deal& from, const CardSet& set) {
            std::string text = from.price ? "buys" : "keeps";
            for (int i = 0; i < kMaxCards; ++i)
                if (from.offer[i]) text += std::string(set[i] ? "  [" : "  (") + cards()[i].name + (set[i] ? "]" : ")");
            say(d, text);
        };
        if (o.gift > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < o.gift) gift_from = 1 + rng() % 12;
        add_gift(d, take);
        bought(d, take);
        if (acts) acts(&take, 0);
        choose(d, take);
        see(d);
        finish(d, setup.deck, see, say, bought);
        return d;
    }

    // --explore: now and then plays the move with its tile on a random legal space. A known lock is kept.
    bool wander(Deal& d, int move) {
        if (d.phase != Phase::Act || is_sale(move) || std::uniform_real_distribution<double>(0, 1)(rng) >= o.explore) return false;
        const Mask at = tile_spaces(d, without_space(move));
        if (!at) return false;
        int skip = static_cast<int>(rng() % std::popcount(at));
        Mask m = at;
        while (skip--) m &= m - 1;
        Deal next = d;
        deal_play(next, with_space(without_space(move), std::countr_zero(m)));
        if (!held.empty()) {
            Deal blank = next;
            Lock::settle_blank(blank);
            if (blank.phase == Phase::Over ? !blank.terraformed() : !finder.find(blank, o.lock)) return false;
            if (blank.phase == Phase::Over) held.clear(); else hold();
        }
        d = next;
        ++wandered;
        return true;
    }
    long wandered = 0;

    // Plays on from any position to the end.
    std::function<void(const Deal&)> decides;  // called where a new plan is made, and once a generation is over
    template <class See, class Say, class Bought>
    void finish(Deal& d, const std::array<uint8_t, kMaxCards>& deck, See see, Say say, Bought bought) {
        while (d.phase != Phase::Over) {
            if (decides && (d.phase != Phase::Reveal || d.price)) decides(d);
            if (d.phase == Phase::Reveal) {
                reveal(d, deck);
                continue;
            }
            if (d.phase == Phase::Choose) {
                auto [v, set] = best_choice(d);
                if (o.lock > 0) set = locked_choice(d, set, v);
                add_gift(d, set);
                bought(d, set);
                if (acts) acts(&set, 0);
                choose(d, set);
                see(d);
                continue;
            }
            std::vector<int> path;
            if (!planned.empty() && planned_for == key(d)) path = std::move(planned);
            planned.clear();
            if (path.empty() && o.full > 0) path = full(d);
            if (path.empty() && o.width > 0) path = plan(d);
            else if (path.empty()) path = {greedy(d)};
            if (o.lock > 0) path = keep_lock(d, std::move(path));
            if (o.hold && (o.full > 0 || o.width > 0)) {  // a single greedy move does not show what a sale is for
                const std::vector<int> whole = path;
                const CardSet before = held_hand;
                plant_before_end(d, path, false);
                delay_idle(d, path);
                CardSet kept;
                keep_unsold(d, path, &kept);
                held_hand &= ~kept;  // the lock's plan counts on their money
                if (!held.empty() && path != whole) {  // never at the price of the lock
                    Deal at = d;
                    for (int m : path) deal_play(at, m);
                    Lock::settle_blank(at);
                    if (at.phase == Phase::Over ? !at.terraformed() : Lock::adapt(at, held, held_hand).empty()) path = whole, held_hand = before;
                }
            }
            for (int m : path) {
                say(d, deal_move_name(m));
                if (acts) acts(nullptr, m);
                const bool stray = o.explore > 0 && wander(d, m);
                if (!stray) deal_play(d, m);
                see(d);
                if (stray) break;  // the rest is planned anew
            }
        }
    }
};

uint64_t position_hash(const Deal& d) { return Player::hash(d); }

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
    std::atomic<long> missing{0}, points{0}, strayed{0}, rescued{0}, rescued_points{0}, failed{0};
    parallel(o.games, o.threads, [&](int i) {
        thread_local int id = thread_id++;
        thread_local Features x;
        Table& t = tables[id];
        const uint64_t seed = o.seed + i;
        Options own = o;
        if (std::mt19937_64(seed * 7919 + 15)() < o.spread * 0x1p64) own.spots = 4;
        else own.explore = 0;
        Player p(net, own, seed * 7919 + 13);
        std::mt19937 pick(static_cast<unsigned>(seed));
        auto record = [&](const Deal& at) {
            if (at.phase == Phase::Over || pick() > o.keep * 4294967295.0) return;
            features(at, x);
            t.index.insert(t.index.end(), x.index.begin(), x.index.begin() + x.count);
            for (int k = 0; k < x.count; ++k) t.value.push_back(_cvtss_sh(x.value[k], 0));
            t.end.push_back(static_cast<int32_t>(t.index.size()));
            t.done.push_back(at.terraformed());
            t.game.push_back(static_cast<int32_t>(seed & 0x7fffffff));
        };
        auto label = [&](size_t upto, const Result& r) {
            t.missing.resize(upto, r.missing), t.points.resize(upto, r.vp), t.money.resize(upto, std::min(r.money, 300));
        };
        struct Moment { Deal d; size_t positions; };
        std::vector<Moment> moments;
        if (o.rescue > 0) p.decides = [&](const Deal& at) { if (at.phase != Phase::Choose) moments.push_back({at, t.end.size()}); };
        const Result r = result(p.play_out(seed, record, [](const Deal&, const std::string&) {}));
        // A lost game that had a lock (user's idea): from its last one on, it is played again on the same deck without
        // giving the lock up. Both endings are learned; what came before the lock was worth the win.
        if (o.rescue > 0 && r.missing)
            for (size_t k = moments.size(); k-- > 0;) {
                Options keeps = own;
                keeps.lock = std::max(o.lock, 10), keeps.rescue = 0, keeps.gift = 0;
                Player q(net, keeps, seed * 7919 + 14);
                Deal d = moments[k].d;
                Lock::settle_blank(d);
                if (!q.finder.find(d, o.rescue)) continue;
                q.hold();
                d = moments[k].d;
                const size_t lost = t.end.size();
                q.finish(d, shuffle_setup(seed).deck, record, [](const Deal&, const std::string&) {}, [](const Deal&, const CardSet&) {});
                const Result again = result(d);
                if (again.missing) ++failed;
                else ++rescued, rescued_points += again.vp, label(moments[k].positions, again);
                label(lost, r);
                label(t.end.size(), again);
                break;
            }
        label(t.end.size(), r);
        won += !r.missing, missing += r.missing, points += r.vp, strayed += p.wandered;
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
    if (o.explore > 0) std::printf("  tiles on random spaces: %ld\n", strayed.load());
    if (o.rescue > 0)
        std::printf("  lost games with a lock, played again: %ld, VP %.1f; lost again (must be 0): %ld\n", rescued.load(), double(rescued_points) / std::max(1l, rescued.load()), failed.load());
#ifdef WITH_GPU
    if (g_gpu) std::printf("  %s\n", g_gpu->report().c_str());
#endif
    return 0;
}

int eval(const Net* net, const Options& o) {
    std::vector<Result> results(o.games);
    std::vector<int> corp(o.games);
    std::vector<std::array<int, 2>> gift(o.games);
    std::atomic<long> evaluations{0};
    Player::Stats all;
    Player::Locks lk;
    std::mutex lock;
    parallel(o.games, o.threads, [&](int i) {
        Player p(net, o, o.seed + i);
        const Deal d = p.play_out(o.seed + i, [](const Deal&) {}, [](const Deal&, const std::string&) {});
        results[i] = result(d);
        corp[i] = static_cast<int>(d.g.s.corp);
        gift[i] = {p.gift_card, p.gift_gen};
        evaluations += p.evaluations;
        std::lock_guard<std::mutex> hold(lock);
        lk.kept += p.locks.kept, lk.other += p.locks.other, lk.followed += p.locks.followed, lk.sets += p.locks.sets, lk.broken += p.locks.broken, lk.lost += p.ever_held && !d.terraformed();
        if (p.ever_held && !d.terraformed()) std::fprintf(stderr, "lost after a lock: %llu\n", static_cast<unsigned long long>(o.seed + i));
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
    if (o.lock > 0)
        std::printf("  locks per 1000 games: kept by the first choice %.0f, by another %.0f, by the lock's own plan %.0f; other cards bought %.0f; broken %.1f; games lost after a lock %ld\n",
                    1e3 * lk.kept / o.games, 1e3 * lk.other / o.games, 1e3 * lk.followed / o.games, 1e3 * lk.sets / o.games, 1e3 * lk.broken / o.games, lk.lost);
    if (!o.out.empty()) {
        std::ofstream out(o.out);
        for (int i = 0; i < o.games; ++i)
            out << o.seed + i << ' ' << corp[i] << ' ' << results[i].missing << ' ' << results[i].vp << ' ' << results[i].money << ' '
                << gift[i][0] << ' ' << gift[i][1] << '\n';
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
                deal_moves(d, all, o.spots);
                q.narrow(d, all);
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

// Is it right to wait where must_convert() leaves it open? Whenever a generation ends with such a
// conversion undone, the game is played on from there both ways, on the same shuffles of the cards
// not seen yet. Lines of --out: seed, 0 heat or 1 plants, whether the exception is a card in hand,
// generation, temperature, oxygen, what the net thinks waiting gains, and what it did gain (points).
int delays(const Net* net, const Options& o) {
    constexpr int kShuffles = 8;
    FILE* f = std::fopen(o.out.c_str(), "w");
    if (!f) return std::perror("--out"), 1;
    std::mutex lock;
    parallel(o.games, o.threads, [&](int i) {
        const uint64_t seed = o.seed + i;
        std::vector<Deal> at;
        Deal last;
        last.phase = Phase::Over;
        Player p(net, o, seed);
        p.play_out(seed, [&](const Deal& d) {
            if (last.phase == Phase::Act && d.generation() > last.generation()) at.push_back(last);
            last = d;
        }, [](const Deal&, const std::string&) {});
        for (const Deal& from : at) for (int kind : {0, 1}) {
            const int bit = 1 << kind, strict = bit << 3;
            std::vector<int> legal;
            deal_moves(from, legal, o.spots);
            if (!Player::must_convert(from, legal, bit | strict) || Player::must_convert(from, legal, bit)) continue;
            Deal known = from;
            known.seen.set();
            const bool held = !Player::must_convert(known, legal, bit);
            Player q(net, o, 1);
            Deal wait = from, now = from;
            deal_play(wait, kPass);
            q.o.convert |= strict, q.o.proof = 0;
            for (int m : q.plan(from)) deal_play(now, m);
            const double claimed = q.value(wait) - q.found;
            double gained = 0;
            for (int k = 0; k < kShuffles; ++k) {
                std::mt19937_64 rng(seed * 31 + k);
                std::vector<uint8_t> rest;
                for (int c = 0; c < kMaxCards; ++c) if (!from.seen[c]) rest.push_back(static_cast<uint8_t>(c));
                std::shuffle(rest.begin(), rest.end(), rng);
                std::array<uint8_t, kMaxCards> deck{};
                for (size_t c = 0; c < rest.size() && from.top + c < deck.size(); ++c) deck[from.top + c] = rest[c];
                for (int side : {1, -1}) {
                    Deal d = side > 0 ? wait : now;
                    Player play(net, o, 1);
                    play.finish(d, deck, [](const Deal&) {}, [](const Deal&, const std::string&) {}, [](const Deal&, const CardSet&) {});
                    const Result end = result(d);
                    gained += side * (end.missing ? 0.0 : end.vp) / kShuffles;
                }
            }
            std::lock_guard<std::mutex> hold(lock);
            std::fprintf(f, "%llu %d %d %d %d %d %.3f %.3f\n", static_cast<unsigned long long>(seed), kind, held, from.generation(), from.g.s.temp, from.g.s.oxygen, claimed, gained);
        }
    });
    std::fclose(f);
    return 0;
}

// What the beam misses: the full search (up to --limit positions) against beams of several widths at
// the decisions of played games, by the size of the full search. Values are in points with --vp 1.
int beams(const Net* net, const Options& o) {
    constexpr std::array<int, 4> widths{5, 15, 30, 100};
    struct Row { long n = 0, work = 0; std::array<long, 4> same{}, evals{}; std::array<double, 4> gap{}; };
    std::map<int, Row> rows;  // by upper size, 0: over the limit
    std::mutex lock;
    parallel(o.games, o.threads, [&](int i) {
        Player p(net, o, o.seed + i), q(net, o, 1);
        q.o.full = o.limit;
        std::mt19937 pick(static_cast<unsigned>(o.seed + i));
        bool fresh = true;
        p.play_out(o.seed + i, [&](const Deal& at) {
            const bool ask = fresh && at.phase == Phase::Act && pick() % 3 == 0;
            fresh = at.phase != Phase::Act;  // only where a search starts
            if (!ask) return;
            q.stats = {};
            const bool whole = !q.full(at).empty();
            const double best = q.found;
            const long size = q.stats.positions, work = q.stats.scored;
            std::array<double, 4> value;
            std::array<long, 4> evals;
            for (size_t k = 0; k < widths.size(); ++k) {
                q.o.width = widths[k];
                const long before = q.evaluations;
                q.plan(at);
                value[k] = q.found, evals[k] = q.evaluations - before;
            }
            int bucket = 0;
            if (whole) for (bucket = 300; bucket < size; bucket = bucket == 300 ? 3000 : bucket * 3) {}
            const double top = whole ? best : *std::max_element(value.begin(), value.end());
            std::lock_guard<std::mutex> hold(lock);
            Row& row = rows[bucket];
            ++row.n, row.work += work;
            for (size_t k = 0; k < widths.size(); ++k)
                row.same[k] += value[k] > top - 0.1, row.gap[k] += std::max(0.0, top - value[k]), row.evals[k] += evals[k];
        }, [](const Deal&, const std::string&) {});
    });
    std::printf("up to      searches  scored by full |");
    for (int w : widths) std::printf("  width %3d: same, points lost, scored |", w);
    std::printf("\n");
    for (const auto& [size, row] : rows) {
        std::printf("%-9s %8ld  %14ld |", size ? std::to_string(size).c_str() : "(over)", row.n, row.work / row.n);
        for (size_t k = 0; k < widths.size(); ++k) std::printf("  %14.1f%%  %11.3f  %7ld |", 100.0 * row.same[k] / row.n, row.gap[k] / row.n, row.evals[k] / row.n);
        std::printf("\n");
    }
    return 0;
}

#include "advisor.hpp"

// Plays the deals of --seeds (first number of each line; else --games from --seed) and looks for a lock at
// the start of each generation, after buying. Lines of --out: seed, corporation, steps missing at
// the end, points, generation, steps left then, M€ lacking (0: lock), 1 if the plan wins on the real deck, ms.
int locks(const Net* net, const Options& o) {
    std::vector<uint64_t> seeds;
    if (o.seeds.empty()) for (int i = 0; i < o.games; ++i) seeds.push_back(o.seed + i);
    std::ifstream in(o.seeds);
    for (std::string line; std::getline(in, line);) seeds.push_back(std::stoull(line));
    FILE* f = std::fopen(o.out.c_str(), "w");
    if (!f) return std::perror("--out"), 1;
    struct Task { uint64_t seed; Deal d; Result end; };
    std::vector<Task> tasks;
    std::mutex lock;
    parallel(static_cast<int>(seeds.size()), o.threads, [&](int i) {
        std::vector<Deal> at;
        Player p(net, o, seeds[i]);
        const Deal end = p.play_out(seeds[i], [&](const Deal& d) {
            if (d.phase == Phase::Act && (at.empty() || d.generation() > at.back().generation())) at.push_back(d);
        }, [](const Deal&, const std::string&) {});
        std::lock_guard<std::mutex> hold(lock);
        for (const Deal& d : at) tasks.push_back({seeds[i], d, result(end)});
    });
    std::printf("played %zu games\n", seeds.size()), std::fflush(stdout);
    std::atomic<long> found{0}, failed{0}, scored{0};
    parallel(static_cast<int>(tasks.size()), static_cast<int>(std::thread::hardware_concurrency()), [&](int i) {
        const Task& t = tasks[i];
        const auto t0 = std::chrono::steady_clock::now();
        Lock search;
        const bool win = search.find(t.d, o.limit, o.spots);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const bool real = win && Lock::follow(t.d, search.moves, shuffle_setup(t.seed).deck);
        if (win && std::getenv("SHOW_LOCKS")) {
            std::lock_guard<std::mutex> hold(lock);
            Deal d = t.d;
            std::printf("== %llu %s gen %d, game missing %d\n", static_cast<unsigned long long>(t.seed), corp_name(d.g.s.corp), d.generation(), t.end.missing);
            int g = 0;
            for (int m : search.moves) {
                const State& s = d.g.s;
                if (s.generation != g) g = s.generation, std::printf("\n g%d t%d o%d w%d TR%d M%d(%+d) st%d ti%d pl%d(%+d) en%d(%+d) he%d(%+d) hand%zu:", g, s.temp, s.oxygen, s.oceans, s.tr, s.money, s.money_prod, s.steel, s.titanium, s.plants, s.plant_prod, s.energy, s.energy_prod, s.heat, s.heat_prod, d.hand.count());
                std::printf(" %s;", deal_move_name(m).c_str());
                deal_play(d, m), Lock::settle_blank(d);
            }
            std::printf("\n end t%d o%d w%d M%d gen %d\n", d.g.s.temp, d.g.s.oxygen, d.g.s.oceans, d.g.s.money, d.generation());
        }
        found += win, failed += win && !real, scored += search.scored;
        std::lock_guard<std::mutex> hold(lock);
        std::fprintf(f, "%llu %d %d %d %d %d %d %d %.0f\n", static_cast<unsigned long long>(t.seed), static_cast<int>(t.d.g.s.corp), t.end.missing,
                     t.end.vp, t.d.generation(), t.d.g.s.steps_left(), win ? 0 : search.best, real, ms);
    });
    std::fclose(f);
    std::printf("%zu positions, %ld locks, %ld of them fail on the real deck, %ld scored\n", tasks.size(), found.load(), failed.load(), scored.load());
    return 0;
}

#include "hindsight.hpp"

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
    if (argc < 2) return std::fprintf(stderr, "see the top of src/solo/solo.cpp\n"), 2;
    Options o;
    bool gpu = false;
    for (int i = 2; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--games") o.games = std::stoi(v);
        else if (k == "--width") o.width = std::stoi(v);
        else if (k == "--gpu") gpu = v == "1";
        else if (k == "--full") o.full = std::stoi(v);
        else if (k == "--vp") o.vp = std::stod(v);
        else if (k == "--grow") o.grow = std::stoi(v);
        else if (k == "--grow-first") o.grow_first = std::stoi(v);
        else if (k == "--gift") o.gift = std::stod(v);
        else if (k == "--no-sale") o.no_sale = v == "1";
        else if (k == "--base") o.base = std::stod(v);
        else if (k == "--proof") o.proof = std::stod(v);
        else if (k == "--convert") o.convert = std::stoi(v);
        else if (k == "--spots") o.spots = std::stoi(v);
        else if (k == "--alike") o.alike = std::stoi(v);
        else if (k == "--bundle") o.bundle = std::stoi(v);
        else if (k == "--blank") o.blank = std::stoi(v);
        else if (k == "--explore") o.explore = std::stod(v);
        else if (k == "--loan") o.loan = std::stoi(v);
        else if (k == "--spread") o.spread = std::stod(v);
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
        else if (k == "--hold") o.hold = v == "1";
        else if (k == "--lock") o.lock = std::stoi(v);
        else if (k == "--rescue") o.rescue = std::stoi(v);
        else if (k == "--lock-tries") o.lock_tries = std::stoi(v);
        else if (k == "--seeds") o.seeds = v;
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
    if (mode == "beams") return beams(use, o);
    if (mode == "delays") return delays(use, o);
    if (mode == "locks") return locks(use, o);
    if (mode == "hindsight") return hindsight(use, o);
    if (mode == "show") return show(use, o);
    return 2;
}
