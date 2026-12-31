// Two-player self-play with a value net: brute force over every turn of one or two actions,
// dominated turns dropped, the net scores what is left. See docs/DUEL.md.
//
//   duel selfplay --out FILE [--weights W] [--pool W1,W2,..] [--games N] [--seed S] ...
//   duel match --a W --b W [--pairs N] ...     (W = "none": the hand-made score)
//   duel show --a W --b W --seed S             one game in words
//   duel replay --a W --b W --out FILE [--games N] games with all scores, for viewer/duel.html
//   duel advise --weights W                   answers questions on stdin for web/duel.html, see duel_advisor.hpp
//   With more than two players (build/table): --players N; selfplay --players 0 plays 2 to 5 in turn, --fewest 3: 3 to 5.
//   duel test [--weights W]                    checks of the inputs, the filter and the net
#include <immintrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <numeric>
#include <set>
#include <span>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <utility>

#include "duel.hpp"
#ifdef WITH_GPU
#include "duel_net.hpp"
#endif

using namespace mars;
using namespace mars::duel;

namespace {

enum Output { Win, Margin, Left, kOutputs };
constexpr float kMarginScale = 20, kLeftScale = 10;  // real value = output * scale; Win is a logit

// ---------------------------------------------------------------- inputs

struct Sparse {
    static constexpr int kMost = kSeats == 2 ? 1700 : 3600;  // more than there are inputs
    int count = 0;
    std::array<int32_t, kMost> at;
    std::array<float, kMost> value;
    void add(int i, float v) { at[count] = i, value[count] = v, count += v != 0; }
};

struct CardKinds {
    Bits plants;                       // events that remove plants
    std::array<Bits, kTags> tag{};
    std::array<int, kHolders> scale{};
    CardKinds() {
        for (int i = 0; i < kMaxCards; ++i) {
            if (plants_removed(i)) plants.set(i);
            for (int t = 0; t < kTags; ++t) if (cards()[i].tags[t]) tag[t].set(i);
        }
    }
};
const CardKinds& kinds() {
    static const CardKinds k;
    return k;
}

Bits unseen_cards(const Duel& d, int me) {
    Bits seen = d.p[me].hand | d.gone[me];
    for (const Side& s : d.sides()) seen = seen | s.played | s.events;
    return (d.corporate ? all_cards() : base_cards()).minus(seen);
}

// More than two seats: a block of inputs for each opponent, in turn order, empty where nobody sits, then some
// that only matter with several opponents. Their strength is divided by the number of opponents, so that a
// two-player net can be taken over (train/widen.py); tiles are not, the map being shared by all.
constexpr int kSideNumbers = 54, kExtra = kSeats == 2 ? 0 : 86;
float share(const Duel& d, int seat) { return seat ? 1.f / (d.n() - 1) : 1.f; }

struct Prefix {
    static constexpr int size = 272 + (kSeats - 2) * kSideNumbers + kExtra;
    alignas(32) float value[size]{};
    Bits unseen;
    const Duel* root = nullptr;
    void add(int i, float v) { value[i] = v; }
};

// What player `me` can see of the position. Of the other hand only the number of cards.
// Both encoders use the same arithmetic and feature order. The short numeric prefix
// ends just before the first card bit. Everything after it is a bit set or counter.
template <class Row>
int numbers(const Duel& d, int me, Row& x, const Prefix* reuse = nullptr) {
    // The per-opponent features below need the same scores and standings as the summaries.
    std::array<int, kSeats> scores;
    std::array<std::array<int, 5>, kSeats> progress, standing;
    const int best = rival(d, me, scores);
    const Side &mine = d.p[me], &other = d.p[best];  // the strongest of the others
    int i = 0;
    auto num = [&](float v) { x.add(i++, v); };
    auto one = [&](int at, int size) { if (at >= 0 && at < size) x.add(i + at, 1); i += size; };
    num(d.corporate), num(d.generation / 14.f), num(d.temp / 19.f), num(d.oxygen / 14.f), num(d.oceans / 9.f), num(d.steps_left() / 42.f);
    num(d.terraformed()), num(std::min(d.steps_left(), 6) / 6.f);
    one(d.generation, 20), one(d.temp, 20), one(d.oxygen, 15), one(d.oceans, 10);
    const bool act = d.turn == me;
    num(act), num(act && d.left == 2), num(act && d.left == 1), num(act && d.left == 0), num(d.starter == me);
    num(d.to_buy >> me & 1), num((d.to_buy & ~(1 << me)) != 0);
    num(act ? d.draw / 3.f : 0), num(act && d.price ? d.look / 1.f : 0), num(act && !d.price ? d.look / 4.f : 0), num(act && d.search);
    num(act ? 0 : (d.draw + d.look) / 3.f);
    const int mine_now = points(d, me), other_now = scores[best];
    num((mine_now - other_now) / 20.f), num(mine_now / 60.f), num(other_now / 60.f);
    const int money_diff = mine.stock[MC] - other.stock[MC];
    num(std::clamp(money_diff / 50.f, -2.f, 2.f));
    // Milestones and awards.
    const int n_claimed = claimed(d), n_funded = funded(d);
    num(n_claimed / 3.f), num(n_claimed == 3), num(n_funded / 3.f), num(n_funded == 3);
    for (int k = 0; k < 5; ++k) {
        const bool open = !d.milestone[k] && n_claimed < 3;
        const float goal = static_cast<float>(milestone_goal(k));
        const int a = milestone_progress(d, me, k);
        standing[me][k] = award_standing(d, me, k);
        int b = 0, most = -1000;  // of the others
        for (int q = d.after(me); q != me; q = d.after(q)) {
            progress[q][k] = milestone_progress(d, q, k);
            standing[q][k] = award_standing(d, q, k);
            b = std::max(b, progress[q][k]), most = std::max(most, standing[q][k]);
        }
        num(d.milestone[k] == me + 1), num(d.milestone[k] && d.milestone[k] != me + 1);
        num(open ? std::min(1.f, a / goal) : 0), num(open ? std::min(1.f, b / goal) : 0), num(open && a >= goal), num(open && b >= goal);
        const bool on = d.award[k], may = !on && n_funded < 3;
        const int lead = standing[me][k] - most;
        const float by = std::clamp(lead / (k == Thermalist || k == Miner || k == Banker ? 10.f : 4.f), -1.5f, 1.5f);
        num(on), num(on ? by : 0), num(on && lead > 0), num(on && lead < 0), num(may ? by : 0);
    }
    const Bits unseen = unseen_cards(d, me);
    if (reuse && unseen == reuse->unseen) {
        std::copy_n(reuse->value + i, 2 + kTags, &x.value[i]);
        i += 2 + kTags;
    } else {
        const CardKinds& k = kinds();
        num(unseen.count() / 100.f), num((unseen & k.plants).count() / 6.f);
        for (int t = 0; t < kTags; ++t) num((unseen & k.tag[t]).count() / 30.f);
    }
    const Mask land = spaces(d, me, Spot::Land);
    Mask green = 0;
    for (const Side& s : d.sides()) green |= s.green;
    for (int seat = 0; seat < kSeats; ++seat) {
        if (seat >= d.n()) { i += kSideNumbers; continue; }
        const int q = (me + seat) % d.n();
        const Side* s = &d.p[q];
        const float part = share(d, seat);
        auto num = [&](float v) { x.add(i++, v * part); };
        auto one = [&](int at, int size) { if (at >= 0 && at < size) x.add(i + at, part); i += size; };
        // Only the last two city numbers depend on other seats or the shared board.
        // Even an unchanged opponent can gain a city neighbour or lose a free space.
        if (kSeats > 2 && reuse && seat && std::memcmp(s, &reuse->root->p[q], sizeof(Side)) == 0) {
            constexpr int local = kSideNumbers - 2 - 12;  // before city neighbours and corporation
            std::copy_n(reuse->value + i, local, &x.value[i]);
            i += local;
        } else {
            const float scale[] = {50, 10, 10, 10, 8, 16}, made[] = {20, 5, 5, 8, 8, 10};
            for (int r = 0; r < kResources; ++r) num(s->stock[r] / scale[r]);
            for (int r = 0; r < kResources; ++r) num(s->prod[r] / made[r]);
            num(s->tr / 40.f), num((s->tr + s->prod[MC]) / 50.f), num(s->hand.count() / 10.f), num(s->n_events() / 10.f);
            for (int t = 0; t < kTags; ++t) num(s->tags[t] / 6.f);
            const int per = s->corp == static_cast<int>(Corp::Ecoline) ? 7 : 8;
            num(s->stock[PL] / per / 2.f), num(s->stock[HE] / 8 / 3.f);
            num(std::popcount(s->green) / 8.f), num(s->n_cities() / 4.f), num(std::popcount(s->special) / 4.f);
            num(s->passed), num(s->tr_raised), num(s->corp_used), num(s->indentured), num(s->special_design), num(s->first_action);
            num((steel_value(*s) - 2) / 2.f), num((titanium_value(*s) - 3) / 2.f), num(slack(*s) / 4.f);
        }
        int beside = 0;
        Mask room = 0;
        for (Mask m = s->city; m; m &= m - 1) beside += std::popcount(board()[std::countr_zero(m)].neighbours & green), room |= board()[std::countr_zero(m)].neighbours;
        num(beside / 6.f), num(std::popcount(room & land) / 8.f);
        one(s->corp, 12);
    }
    // Hand by how soon it can be played, and what it costs.
    const int give = slack(mine);
    int now = 0, soon = 0, late = 0, cost = 0;
    mine.hand.each([&](int c) {
        const Card& card = cards()[c];
        cost += price(mine, c);
        if (requirements(d, me, c, give)) ++now;
        else if (d.temp > card.max_temp + give || d.oxygen > card.max_oxygen + give || d.oceans > card.max_oceans + give) ++late;
        else soon += requirements(d, me, c, give + 2);
    });
    num(now / 10.f), num(soon / 10.f), num(late / 10.f), num(cost / 100.f);
    if constexpr (kSeats > 2) {
        one(d.n() - 2, 4);
        for (int k = 0; k < 5; ++k) {  // what each award gives us, and would give
            const float vp = award_points(d, me, k) / 5.f;
            num(d.award[k] ? vp : 0), num(!d.award[k] && n_funded < 3 ? vp : 0);
        }
        for (int seat = 1; seat < kSeats; ++seat) {
            if (seat >= d.n()) { i += 18; continue; }
            const int q = (me + seat) % d.n();
            num(d.turn == q), num(d.starter == q), num((mine_now - scores[q]) / 20.f);
            for (int k = 0; k < 5; ++k) num(d.milestone[k] == q + 1);
            for (int k = 0; k < 5; ++k) num(!d.milestone[k] && n_claimed < 3 ? std::min(1.f, progress[q][k] / static_cast<float>(milestone_goal(k))) : 0);
            for (int k = 0; k < 5; ++k)
                num(d.award[k] || n_funded < 3 ? std::clamp((standing[me][k] - standing[q][k]) / (k == Thermalist || k == Miner || k == Banker ? 10.f : 4.f), -1.5f, 1.5f) : 0);
        }
    }
    return i;
}

// Visit just the differing bits, in input order. An empty reference yields a full row.
template <class Emit>
int card_and_map_inputs(int i, const Duel& d, const Duel& root, int me, Emit emit) {
    float part = 1;
    auto bits = [&](const Bits& now, const Bits& old) {
        for (int k = 0; k < 4; ++k)
            for (uint64_t m = now.w[k] ^ old.w[k]; m; m &= m - 1) {
                const int c = k * 64 + std::countr_zero(m);
                emit(i + c, now[c] * part, old[c] * part);
            }
        i += kMaxCards;
    };
    auto layer = [&](Mask now, Mask old, int width) {
        for (Mask m = now ^ old; m; m &= m - 1) {
            const int k = std::countr_zero(m);
            emit(i + k, static_cast<float>(now >> k & 1) * part, static_cast<float>(old >> k & 1) * part);
        }
        i += width;
    };
    bits(d.p[me].hand, root.p[me].hand);
    for (int seat = 0; seat < kSeats; ++seat) {
        if (seat >= d.n()) { i += kMaxCards + kHolders + kActionCards; continue; }
        const int q = (me + seat) % d.n();
        const Side &s = d.p[q], &r = root.p[q];
        part = share(d, seat);
        bits(s.played, r.played);
        if (s.counter != r.counter)
            for (int h = 0; h < kHolders; ++h)
                if (s.counter[h] != r.counter[h]) emit(i + h, s.counter[h] / 4.f * part, r.counter[h] / 4.f * part);
        i += kHolders;
        layer(s.acted, r.acted, kActionCards);
    }
    part = 1;
    for (int seat = 0; seat < kSeats; ++seat) {
        if (seat >= d.n()) { i += 4 * kSpaces; continue; }
        const int q = (me + seat) % d.n();
        const Side &s = d.p[q], &r = root.p[q];
        layer(s.green, r.green, kSpaces), layer(s.city, r.city, kSpaces);
        layer(s.special, r.special, kSpaces), layer(s.claim, r.claim, kSpaces);
    }
    layer(d.ocean, root.ocean, kSpaces);
    return i;
}

int inputs(const Duel& d, int me, Sparse& x) {
    static constexpr Duel empty{};
    x.count = 0;
    return card_and_map_inputs(numbers(d, me, x), d, empty, me, [&](int i, float v, float) { x.add(i, v); });
}

#ifdef WITH_GPU
struct Differences {
    const Duel& root;
    int me;
    Prefix base;
    // Removals come last, in root order, to preserve the GPU summation order.
    std::array<int, Sparse::kMost> removed;
    std::array<float, Sparse::kMost> previous;

    Differences(const Duel& d, int player, const Sparse& full) : root(d), me(player) {
        base.root = &d;
        base.unseen = unseen_cards(d, player);
        for (int k = 0; k < full.count && full.at[k] < Prefix::size; ++k) base.add(full.at[k], full.value[k]);
    }

    void append(const Duel& d, DuelRequest& r) {
        Prefix row;
        numbers(d, me, row, &base);
        int n = 0;
        auto put = [&](int i, float v) { r.at.push_back(i), r.value.push_back(_cvtss_sh(v, 0)); };
        auto change = [&](int i, float now, float old) {
            if (now != 0) put(i, now - old);
            else removed[n] = i, previous[n++] = old;
        };
        static_assert(Prefix::size % 8 == 0);
        for (int k = 0; k < Prefix::size; k += 8) {
            const auto a = _mm256_load_ps(row.value + k), b = _mm256_load_ps(base.value + k);
            for (unsigned m = _mm256_movemask_ps(_mm256_cmp_ps(a, b, _CMP_NEQ_OQ)); m; m &= m - 1) {
                const int i = k + std::countr_zero(m);
                change(i, row.value[i], base.value[i]);
            }
        }
        card_and_map_inputs(Prefix::size, d, root, me, change);
        for (int k = 0; k < n; ++k) put(removed[k], -previous[k]);
    }
};

// Compare the actual ordered fp16 entries to subtracting two complete sparse rows.
// Both the order and subtractions before conversion matter for the embedding sum.
bool same_differences(const Sparse& base, const Sparse& row, const DuelRequest& r, size_t at) {
    std::array<float, Sparse::kMost> old{}, now{};
    for (int k = 0; k < base.count; ++k) old[base.at[k]] = base.value[k];
    for (int k = 0; k < row.count; ++k) now[row.at[k]] = row.value[k];
    auto match = [&](int i) {
        if (at == r.at.size() || r.at[at] != i || r.value[at] != _cvtss_sh(now[i] - old[i], 0)) return false;
        ++at;
        return true;
    };
    for (int k = 0; k < row.count; ++k)
        if (row.value[k] != old[row.at[k]] && !match(row.at[k])) return false;
    for (int k = 0; k < base.count; ++k)
        if (!now[base.at[k]] && !match(base.at[k])) return false;
    return at == r.at.size();
}
#endif

int hand_input() {
    static const int n = [] {
        Sparse x;
        return numbers(new_duel(true, kSeats), 0, x);
    }();
    return n;
}
int input_count() {
    static const int n = [] {
        Sparse x;
        const int all = inputs(new_duel(true, kSeats), 0, x);
        if (hand_input() != Prefix::size || all >= Sparse::kMost) std::abort();
        return all;
    }();
    return n;
}

// ---------------------------------------------------------------- net

struct Value { float win = 0.5f, margin = 0, left = 0; };

struct Net {
    int inputs = 0, hidden = 0;
    std::vector<float> w1, b1, w2, b2, w3, b3;  // [from][to]
#ifdef WITH_GPU
    std::unique_ptr<DuelGpu> gpu;
#endif
    explicit Net(const std::string& path, bool use_gpu) {
        std::ifstream in(path, std::ios::binary);
        int32_t head[4];
        if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[0] != -5 || head[3] != kOutputs || head[1] != input_count()) {
            std::fprintf(stderr, "%s: not a net for this program (%d inputs)\n", path.c_str(), input_count());
            std::exit(1);
        }
        inputs = head[1], hidden = head[2];
        auto read = [&](std::vector<float>& v, size_t n) { v.resize(n), in.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(n * 4)); };
        read(w1, size_t(inputs) * hidden), read(b1, hidden), read(w2, size_t(hidden) * hidden), read(b2, hidden), read(w3, size_t(hidden) * kOutputs), read(b3, kOutputs);
        if (!in) std::fprintf(stderr, "%s: cut short\n", path.c_str()), std::exit(1);
#ifdef WITH_GPU
        if (use_gpu) gpu = std::make_unique<DuelGpu>(path);
#endif
        (void)use_gpu;
    }
    static Value value(const float* out) { return {1 / (1 + std::exp(-out[Win])), out[Margin] * kMarginScale, out[Left] * kLeftScale}; }
    Value evaluate(const Sparse& x) const {  // on the CPU
        std::vector<float> h1(b1), h2(b2);
        for (int k = 0; k < x.count; ++k) {
            const float v = x.value[k], *w = &w1[size_t(x.at[k]) * hidden];
            for (int j = 0; j < hidden; ++j) h1[j] += v * w[j];
        }
        for (int i = 0; i < hidden; ++i) {
            if (h1[i] <= 0) continue;
            const float v = h1[i], *w = &w2[size_t(i) * hidden];
            for (int j = 0; j < hidden; ++j) h2[j] += v * w[j];
        }
        std::array<float, kOutputs> out;
        for (int k = 0; k < kOutputs; ++k) out[k] = b3[k];
        for (int i = 0; i < hidden; ++i) if (h2[i] > 0) for (int k = 0; k < kOutputs; ++k) out[k] += h2[i] * w3[size_t(i) * kOutputs + k];
        return value(out.data());
    }
};

// Before there is a net: points now, and what is held and made until the likely end in M€, 7 M€ a point.
Value rough(const Duel& d, int me) {
    const float left = std::max(1.f, std::min(d.steps_left() / 5.f, 15.f - d.generation));
    auto worth = [&](int q) {
        const Side& s = d.p[q];
        const float unit[] = {1, 2, 3, 2.3f, 1, 1.2f}, made[] = {1, 1.8f, 2.7f, 2.3f, 1.3f, 1.1f};
        float money = 3.f * s.hand.count() + left * s.tr;
        // More than can be spent in a generation or two is worth little.
        for (int r = 0; r < kResources; ++r) money += unit[r] * (std::min<float>(s.stock[r], 60) + 0.1f * std::max(0, s.stock[r] - 60)) + made[r] * left * s.prod[r];
        for (int slot = 0; slot < kActionCards && action_card(slot) >= 0; ++slot) money += s.played[action_card(slot)] ? 2 * left : 0;
        return points(d, q) + money / 7;
    };
    float most = -1e9f;
    for (int q = d.after(me); q != me; q = d.after(q)) most = std::max(most, worth(q));
    const float margin = worth(me) - most;
    return {1 / (1 + std::exp(-margin / 10)), margin, left};
}

#include "duel_solo.hpp"

// ---------------------------------------------------------------- choosing

struct Options {
    int games = 1000, pairs = 500, threads = 128, limit = 3000, sets = 5, corporate = -1, gpu = 1, finish_a = 2, limit_b = 0, sets_b = 0, metal = 1, metal_b = 1, peek = 1, peek_b = 1, players = 2, fewest = 2;
    uint64_t seed = 1;
    double bonus = 100, noise = 0, random = 0, any_corp = 0, keep = 0.2, lambda = 1, pool_share = 0.2;
    double bonus_a = -1, bonus_b = -1;
    std::string weights = "none", a = "none", b = "none", pool, out;
};

struct Brain {
    const Net* net = nullptr;  // null: rough()
    double bonus = 100, noise = 0, random = 0, any_corp = 0;
    int limit = 3000, sets = 5;
    const SoloNet* solo = nullptr;  // without net: judges instead of rough()
    int finish = 2;  // once the others have passed: 1: stopping after one action means passing; 2: also a turn is worth at least what passing after it gives, not only in the last generation; 0: neither
    int metal = 1;  // 0: always pay with metal first
    int peek = 1;  // 0: a draw before another action is judged by the net alone, see draws_first
};

constexpr int kPath = 20;
struct Candidate {
    Duel d;
    std::array<Move, kPath> path;
    uint8_t steps = 0;
};

struct HashSet {
    std::vector<uint64_t> slot = std::vector<uint64_t>(1 << 12);
    size_t used = 0;
    void clear() { if (used) std::fill(slot.begin(), slot.end(), 0); used = 0; }
    bool insert(uint64_t h) {
        h += !h;
        if (used * 2 >= slot.size()) {
            std::vector<uint64_t> old(slot.size() * 2);
            old.swap(slot), used = 0;
            for (uint64_t x : old) if (x) insert(x);
        }
        for (size_t k = h & (slot.size() - 1);; k = (k + 1) & (slot.size() - 1)) {
            if (slot[k] == h) return false;
            if (!slot[k]) { slot[k] = h, ++used; return true; }
        }
    }
};

// What may differ between a turn and one that dominates it, more being better for its owner.
constexpr int kAmounts = 2 * kResources + 2 + kHolders;
void amounts(Side& s, int16_t* to, bool take) {
    for (int r = 0; r < kResources; ++r) *to++ = s.stock[r], *to++ = s.prod[r];
    *to++ = s.tr, *to++ = s.card_vp;
    for (int h = 0; h < kHolders; ++h) *to++ = s.counter[h];
    if (take) s.stock.fill(0), s.prod.fill(0), s.tr = s.card_vp = 0, s.counter.fill(0);
}
bool no_worse(const Duel& a, const Duel& b, int me) {  // a dominates b, the rest being equal
    std::array<int16_t, kAmounts> x, y;
    for (int q = 0; q < a.n(); ++q) {
        Side s = a.p[q], t = b.p[q];
        amounts(s, x.data(), false), amounts(t, y.data(), false);
        for (int k = 0; k < kAmounts; ++k) if (q == me ? x[k] < y[k] : x[k] > y[k]) return false;
    }
    // Events played by b that a sold instead: all an event does later is 1 M€ for Media Archives.
    const Bits &u = a.p[me].events, &v = b.p[me].events;
    return u == v || (!u.minus(v).any() && a.p[me].stock[MC] >= b.p[me].stock[MC] + v.count() - u.count());
}
uint64_t rest_of(Duel d, int me) {  // everything but the amounts, and whether an event was played or sold
    d.gone[me] = d.gone[me] | d.p[me].events, d.p[me].events = {};
    std::array<int16_t, kAmounts> x;
    for (Side& s : d.sides()) amounts(s, x.data(), true);
    return hash_of(d);
}
void drop_dominated(std::vector<Candidate>& all, int me, size_t first = 0) {
    const auto list = std::span(all).subspan(first);
    thread_local std::vector<std::pair<uint64_t, int>> order;
    thread_local std::vector<uint8_t> dead;
    order.clear(), dead.assign(list.size(), 0);
    for (size_t i = 0; i < list.size(); ++i) order.emplace_back(rest_of(list[i].d, me), static_cast<int>(i));
    std::sort(order.begin(), order.end());
    size_t n_dead = 0;
    for (size_t from = 0, to; from < order.size(); from = to) {
        for (to = from + 1; to < order.size() && order[to].first == order[from].first;) ++to;
        for (size_t i = from; i < to; ++i)
            for (size_t j = from; j < to && !dead[order[i].second]; ++j)
                if (i != j && !dead[order[j].second] && no_worse(list[order[j].second].d, list[order[i].second].d, me)) dead[order[i].second] = 1, ++n_dead;
    }
    if (!n_dead) return;
    size_t to = 0;
    for (size_t i = 0; i < list.size(); ++i) if (!dead[i]) { if (to != i) list[to] = list[i]; ++to; }
    all.resize(first + to);
}

struct Record { std::vector<int16_t> at; std::vector<uint16_t> value; Value guess; uint8_t player, generation; };

// What a choice looked like, for the replay page. `played`: score of the best first turn after buying.
constexpr double kNotPlayed = -1e9;  // not NaN: -ffast-math
struct Option {
    Candidate turn, next;
    Value value;
    double score = 0, played = kNotPlayed;
};
struct Trace {
    std::vector<Option> options;
    long count = 0;
    bool cut = false;
};

struct Chooser {
    Brain brain;
    Trace* trace = nullptr;
    std::mt19937_64 rng;
    long positions = 0, turns = 0, cut = 0;  // cut: turns with more second actions than the limit
    std::vector<Move> list;
    HashSet known;

    // Values on the scale of the score: bonus * P(win) + margin; exact once the game is over.
    double score(const Value& v) const { return brain.bonus * v.win + v.margin; }
    Value exact(const Duel& d, int me) const { return {static_cast<float>(result(d, me)), static_cast<float>(margin(d, me)), 0}; }
    // M€ break a tie of points, so of two equal endings the richer one is better. Too small to outweigh a point.
    double score(const Value& v, const Duel& d, int me) const {
        return score(v) + (d.over ? 1e-4 * std::clamp(d.p[me].stock[MC] - d.p[rival(d, me)].stock[MC], -1000, 1000) : 0);
    }
    // Once all others have passed we may pass after this turn too, so a turn is worth at least what passing after it
    // gives. That is scored like the turns that end in a pass, on the other side of the production; in the last
    // generation it is exact. We are asked again before passing, so more can still be done.
    void floors(const std::vector<Candidate>& list, std::vector<Value>& values, std::vector<double>& scores, int me) {
        thread_local std::vector<Duel> passed;
        thread_local std::vector<int> of;
        thread_local std::vector<Value> sure;
        passed.clear(), of.clear();
        for (size_t i = 0; brain.finish && i < list.size(); ++i) {
            const Duel& d = list[i].d;
            if (d.over || d.turn != me || !d.others_passed(me) || d.to_buy || phase(d) != Phase::Act || d.p[me].first_action) continue;
            Duel e = d;
            duel::play(e, {Kind::Pass});
            if (brain.finish < 2 && !e.over) continue;
            passed.push_back(e), of.push_back(static_cast<int>(i));
        }
        if (of.empty()) return;
        evaluate(static_cast<int>(of.size()), [&](int k) -> const Duel& { return passed[k]; }, passed[0], me, sure);
        for (size_t k = 0; k < of.size(); ++k)
            if (const double least = score(sure[k], passed[k], me); least > scores[of[k]]) scores[of[k]] = least, values[of[k]] = sure[k];
    }

    template <class At> void evaluate(int n, At at, [[maybe_unused]] const Duel& root, int me, std::vector<Value>& values, size_t first = 0) {
        values.resize(first + n), positions += n;
        auto out = std::span(values).subspan(first);
        thread_local Sparse x, base;
        if (!brain.net) {
            for (int i = 0; i < n; ++i) out[i] = at(i).over ? exact(at(i), me) : brain.solo ? brain.solo->value(at(i), me) : rough(at(i), me);
            return;
        }
#ifdef WITH_GPU
        if (brain.net->gpu) {
            thread_local DuelRequest r;
            thread_local std::vector<int> asked;
            ::inputs(root, me, base);
            Differences diff(root, me, base);
            auto put = [&](int i, float v) { r.at.push_back(i), r.value.push_back(_cvtss_sh(v, 0)); };
            for (int i = 0; i < n;) {
                r.clear(), asked.clear(), r.bases = 1;
                for (int k = 0; k < base.count; ++k) put(base.at[k], base.value[k]);
                r.start.push_back(static_cast<int32_t>(r.at.size()));
                for (; i < n && r.rows() < 4096 && r.at.size() < size_t(DuelGpu::kMaxEntries / 2); ++i) {
                    const Duel& d = at(i);
                    if (d.over) { out[i] = exact(d, me); continue; }
                    diff.append(d, r);
                    r.start.push_back(static_cast<int32_t>(r.at.size())), r.base.push_back(0), asked.push_back(i);
                }
                if (asked.empty()) continue;
                brain.net->gpu->run(r);
                for (size_t k = 0; k < asked.size(); ++k) out[asked[k]] = Net::value(&r.out[k * kOutputs]);
            }
            return;
        }
#endif
        for (int i = 0; i < n; ++i) {
            if (at(i).over) { out[i] = exact(at(i), me); continue; }
            ::inputs(at(i), me, x);
            out[i] = brain.net->evaluate(x);
        }
    }

    // Ends the turn. If all others have passed we would only move again, so stopping then means that the
    // generation is over for us: anything else we want could have been the second action.
    void stop(Candidate& c) const {
        const int me = c.d.turn;
        c.path[c.steps++] = {Kind::EndTurn}, duel::play(c.d, {Kind::EndTurn});
        if (brain.finish && c.d.turn == me && c.d.others_passed(me)) c.path[c.steps++] = {Kind::Pass}, duel::play(c.d, {Kind::Pass});
    }

    // Adds the position after each whole action from `from` (its tiles and discards settled) to `out`.
    void actions(const Candidate& from, std::vector<Candidate>& out) {
        thread_local std::vector<Candidate> open, next;
        const int me = from.d.turn;
        // Expand breadth first. The source is always separate from the output.
        std::span<const Candidate> level(&from, 1);
        while (!level.empty()) {
            next.clear();
            for (const Candidate& c : level) {
                moves(c.d, list);
                for (const Move& m : list) {
                    if (m.save && !brain.metal) continue;
                    // Most moves finish the action. Build those directly in their final slot.
                    Candidate& to = out.emplace_back(c);
                    if (to.steps + 1 >= kPath) std::abort();
                    if (m.kind == Kind::EndTurn) stop(to);
                    else to.path[to.steps++] = m, duel::play(to.d, m);
                    if (known.insert(hash_of(to.d))) {
                        const Phase at = phase(to.d);
                        if (to.d.turn != me || (at != Phase::Place && at != Phase::Discard)) continue;
                        next.push_back(to);
                    }
                    out.pop_back();
                }
            }
            open.swap(next);
            level = open;
        }
    }

    struct Choice { Candidate turn; Value value; double score = -1e9; };

    // The best turn (or rest of a turn) from a position in Phase::Act or Phase::Discard.
    Choice turn(const Duel& root, int limit, bool explore) {
        thread_local std::vector<Candidate> ends, mids;
        thread_local std::vector<Value> values;
        thread_local std::vector<std::pair<double, int>> order;
        const int me = root.turn;
        ++turns;
        known.clear(), ends.clear(), mids.clear();
        actions({root, {}, 0}, ends);
        // Turns not over yet: with an action left they may also stop there.
        const auto unfinished = [&](const Duel& d) { return !d.over && d.turn == me && phase(d) == Phase::Act && d.left == 1 && !d.p[me].first_action; };
        auto split = [&](std::vector<Candidate>& list, size_t from) {
            for (size_t i = from; i < list.size(); ++i)
                if (unfinished(list[i].d)) {
                    mids.push_back(list[i]);
                    stop(list[i]);
                }
        };
        // Several cards sold as one action: the cards the net gives up most gladly, together.
        const bool sells = phase(root) == Phase::Act && !root.p[me].first_action && root.p[me].hand.count() > 1;
        drop_dominated(ends, me);
        // `mids` in the order of `ends`: rank them by the score of stopping there.
        std::vector<int> mid_of;
        for (size_t i = 0; i < ends.size(); ++i) if (unfinished(ends[i].d)) mid_of.push_back(static_cast<int>(i));
        split(ends, 0);
        evaluate(static_cast<int>(ends.size()), [&](int i) -> const Duel& { return ends[i].d; }, root, me, values);
        if (explore && brain.random > 0 && std::uniform_real_distribution<>()(rng) < brain.random) {
            const size_t k = rng() % ends.size();
            return {ends[k], values[k], score(values[k])};
        }
        order.clear();
        for (size_t k = 0; k < mid_of.size(); ++k) order.emplace_back(-score(values[mid_of[k]]), static_cast<int>(k));
        if (sells) {
            std::vector<std::pair<double, Move>> sold;
            for (size_t i = 0; i < ends.size(); ++i) if (ends[i].path[0].kind == Kind::Sell) sold.emplace_back(-score(values[i]), ends[i].path[0]);
            std::sort(sold.begin(), sold.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (size_t n = 2; n <= std::min<size_t>(sold.size(), kPath - 8); ++n) {
                Candidate c{root, {}, 0};
                for (size_t k = 0; k < n; ++k) {
                    Move m = sold[k].second;
                    m.option = k + 1 < n;
                    c.path[c.steps++] = m;
                    duel::play(c.d, m);
                }
                ends.push_back(c);
                if (unfinished(c.d)) {
                    order.emplace_back(sold[0].first, static_cast<int>(mids.size()));
                    split(ends, ends.size() - 1);
                }
            }
        }
        std::sort(order.begin(), order.end());
        const size_t scored = values.size();
        for (const auto& [_, k] : order) {
            if (ends.size() >= size_t(limit)) { ++cut; if (trace) trace->cut = true; break; }
            actions(mids[k], ends);
        }
        if (ends.size() > scored) {
            // Only the suffix competes in this second filter. Keep the scored prefix intact.
            drop_dominated(ends, me, scored);
            evaluate(static_cast<int>(ends.size() - scored), [&](int i) -> const Duel& { return ends[scored + i].d; }, root, me, values, scored);
        }
        return pick(ends, values, explore, me, &root);
    }
    // Where the second action of a path begins; its number of steps if there is none.
    static int second_action(const Candidate& c) {
        int k = 1;
        while (k < c.steps && (c.path[k].kind == Kind::Place || c.path[k].kind == Kind::Discard || (c.path[k - 1].kind == Kind::Sell && c.path[k - 1].option))) ++k;
        return k;
    }
    // Drawing or looking at a card first and then doing something else is worth at least as much as the other way round,
    // as the card is known when the other action is chosen. A turn is cut off at the draw, so the net alone does not see
    // that. Only if the other order is possible and ends in the same position.
    void draws_first(const std::vector<Candidate>& list, std::vector<Value>& values, std::vector<double>& scores, const Duel& root, int me) {
        const auto waits = [&](const Duel& d, int left) { return !d.over && d.turn == me && d.left == left && phase(d) == Phase::Reveal; };
        thread_local std::vector<int> firsts;
        thread_local std::vector<Move> can;
        firsts.clear();
        for (size_t i = 0; i < list.size(); ++i) if (waits(list[i].d, 1)) firsts.push_back(static_cast<int>(i));
        if (firsts.empty()) return;
        for (size_t i = 0; i < list.size(); ++i) {
            const Candidate& c = list[i];
            const int second = second_action(c);
            if (!waits(c.d, 0) || second >= c.steps) continue;
            Duel d = root;
            const auto steps = [&](int from, int to) {
                for (int k = from; k < to; ++k) {
                    Move m = c.path[k];
                    if (m.kind == Kind::Sell) m.option = 0;
                    moves(d, can);
                    if (std::find(can.begin(), can.end(), m) == can.end()) return false;
                    duel::play(d, c.path[k]);
                }
                return true;
            };
            if (!steps(second, c.steps) || !waits(d, 1)) continue;
            const auto first = std::find_if(firsts.begin(), firsts.end(), [&](int k) { return list[k].d == d; });
            if (first == firsts.end()) continue;
            d.draw = d.look = d.search = d.keep = d.price = 0;  // the card is no help for the other action
            if (phase(d) != Phase::Act || !steps(0, second) || d.over) continue;
            Duel same = c.d;
            same.draw = same.look = same.search = same.keep = same.price = 0, same.turn = d.turn, same.left = d.left;  // here the turn has ended
            if (!(same == d)) continue;
            if (scores[i] > scores[*first]) scores[*first] = scores[i], values[*first] = values[i];
            scores[i] -= 1000;  // the same turn in the worse order
        }
    }
    Choice pick(const std::vector<Candidate>& list, std::vector<Value>& values, bool explore, int me, const Duel* root = nullptr) {
        thread_local std::vector<double> scores;
        scores.resize(list.size());
        for (size_t i = 0; i < list.size(); ++i) scores[i] = score(values[i], list[i].d, me);
        floors(list, values, scores, me);
        if (root && brain.peek) draws_first(list, values, scores, *root, me);
        std::normal_distribution<> noise(0, 1);
        Choice best;
        size_t at = 0;
        for (size_t i = 0; i < list.size(); ++i) {
            const double s = scores[i] + (explore && brain.noise > 0 ? brain.noise * noise(rng) : 0);
            if (s > best.score) best.score = s, at = i;
        }
        best.turn = list[at], best.value = values[at];
        if (trace) {
            trace->count = static_cast<long>(list.size()), trace->options.clear();
            for (size_t i = 0; i < list.size(); ++i) trace->options.push_back({list[i], {}, values[i], scores[i]});
            std::stable_sort(trace->options.begin(), trace->options.end(), [](const Option& a, const Option& b) { return a.score > b.score; });
        }
        return best;
    }

    // Sets of cards: positions after taking each; `next`: with our own turn right after, the best sets are played on.
    Choice set(std::vector<Candidate>& list, const Duel& root, int me, bool next) {
        thread_local std::vector<Value> values;
        evaluate(static_cast<int>(list.size()), [&](int i) -> const Duel& { return list[i].d; }, root, me, values);
        if (!next || brain.sets < 2) return pick(list, values, true, me);
        std::vector<std::pair<double, int>> order;
        for (size_t i = 0; i < list.size(); ++i) order.emplace_back(-score(values[i]), static_cast<int>(i));
        std::sort(order.begin(), order.end());
        const std::vector<Value> first(values);
        Trace* const mine = std::exchange(trace, nullptr);  // not the turns looked at below
        if (mine) {
            mine->count = static_cast<long>(list.size()), mine->options.clear();
            for (const auto& [minus, i] : order) mine->options.push_back({list[i], {}, first[i], -minus});
        }
        Choice best;
        for (int k = 0; k < std::min<int>(brain.sets, static_cast<int>(order.size())); ++k) {
            const Choice c = turn(list[order[k].second].d, brain.limit / 4, true);
            if (c.score > best.score) best.score = c.score, best.turn = list[order[k].second], best.value = first[order[k].second];
            if (mine) mine->options[k].next = c.turn, mine->options[k].played = c.score;
        }
        if (mine) std::stable_sort(mine->options.begin(), mine->options.end(), [](const Option& a, const Option& b) { return a.played > b.played; });
        trace = mine;
        return best;
    }
    static void subsets(const Bits& from, int most, std::vector<Bits>& out) {
        out.assign(1, Bits{});
        from.each([&](int c) {
            for (size_t k = 0, n = out.size(); k < n; ++k) if (out[k].count() < most) { Bits b = out[k]; b.set(c), out.push_back(b); }
        });
    }
};

// ---------------------------------------------------------------- games

// Extra targets for training (train/duel_net.py, --aux), in a file beside the games.
constexpr int kAhead = 3, kFuture = 14;  // generations; production and TR of both sides
struct Snapshot {
    std::array<std::array<float, kFuture / 2>, kSeats> side{};
    explicit Snapshot(const Duel& d) {
        for (int q = 0; q < d.n(); ++q) { for (int r = 0; r < kResources; ++r) side[q][r] = d.p[q].prod[r]; side[q][kResources] = d.p[q].tr; }
    }
};
// With more than two players "theirs" is the best of the others, but on the map any of them.
// A finished game as player q sees it: point parts, awards and milestones (ours, then theirs), each award funded or not:
// 2 we are ahead, 1 level, 0 behind, and by how much (user's idea: what is worth funding); what is on each space
// (0 nothing, 1 ocean, 2 3 greenery, 4 5 city, 6 7 special; ours, theirs), points of the city there (theirs negative), cards q played.
constexpr int kEndSize = 12 + 10 + 10 + 10 + 2 * kSpaces + kMaxCards;
void end_targets(const Duel& d, int q, std::vector<int8_t>& out) {
    const size_t from = out.size();
    const int best = rival(d, q);
    for (int s : {q, best}) for (int v : point_parts(d, s)) out.push_back(static_cast<int8_t>(std::min(v, 127)));
    for (int s : {q, best}) for (int k = 0; k < 5; ++k) out.push_back(d.award[k] && award_points(d, s, k) == 5);
    for (int s : {q, best}) for (int k = 0; k < 5; ++k) out.push_back(d.milestone[k] == s + 1);
    std::array<int, 5> lead;
    for (int k = 0; k < 5; ++k) {
        int most = -1000;
        for (int s = 0; s < d.n(); ++s) if (s != q) most = std::max(most, award_standing(d, s, k));
        lead[k] = award_standing(d, q, k) - most;
    }
    for (int v : lead) out.push_back(static_cast<int8_t>((v > 0) - (v < 0) + 1));
    for (int v : lead) out.push_back(static_cast<int8_t>(std::clamp(v, -127, 127)));
    const Side& m = d.p[q];
    Side o;  // the tiles of all others
    for (int s = 0; s < d.n(); ++s) if (s != q) o.green |= d.p[s].green, o.city |= d.p[s].city, o.special |= d.p[s].special;
    const Mask green = m.green | o.green;
    for (int i = 0; i < kSpaces; ++i) {
        int kind = d.ocean >> i & 1, k = 2;
        for (Mask layer : {m.green, o.green, m.city, o.city, m.special, o.special}) { if (layer >> i & 1) kind = k; ++k; }
        out.push_back(static_cast<int8_t>(kind));
    }
    for (int i = 0; i < kSpaces; ++i) out.push_back(static_cast<int8_t>(((m.city >> i & 1) - int(o.city >> i & 1)) * std::popcount(board()[i].neighbours & green)));
    for (int c = 0; c < kMaxCards; ++c) out.push_back(m.played[c] || m.events[c]);
    if (out.size() - from != kEndSize) std::abort();
}

using Seats = std::array<Chooser*, kSeats>;  // who plays which seat
struct Played {
    Duel end;
    std::vector<Snapshot> starts;  // of each generation, after production
    std::vector<Record> records;
    std::array<int, kSeats> bought{}, sold{};
    std::array<int, kSeats> corp{};
};

// One game as a line of JSON for viewer/duel.html: every choice with its scores, and the position after it.
struct Story {
    std::string text;
    bool first = true;
    const Duel* from = nullptr;  // advice for a person: the position the turns begin at; adds notes and a tidy order
    // Two actions in the order a person wants, if the turn ends the same: sales last (new cards may change your mind),
    // heat to temperature before plants to greenery, and that before other greeneries.
    static void tidy(const Duel& root, Candidate& c) {
        const auto rank = [](const Move& m) { return m.kind == Kind::Heat ? 0 : m.kind == Kind::Plants ? 1 : m.kind == Kind::Sell ? 3 : 2; };
        int second = 1, end = c.steps;
        if (end > 1 && c.path[end - 1].kind == Kind::Pass) --end;
        if (end && c.path[end - 1].kind == Kind::EndTurn) --end;
        while (second < end && (c.path[second].kind == Kind::Place || c.path[second].kind == Kind::Discard || (c.path[second - 1].kind == Kind::Sell && c.path[second - 1].option))) ++second;
        if (second >= end || rank(c.path[second]) >= rank(c.path[0])) return;
        // Heat and plants only move in front of each other, of sales and of the greenery for M€.
        const bool greenery = c.path[0].kind == Kind::Project && c.path[0].id == GreeneryProject;
        if (rank(c.path[0]) == 2 && !(greenery && c.path[second].kind == Kind::Plants)) return;
        Candidate to{root, c.path, c.steps};
        std::rotate(to.path.begin(), to.path.begin() + second, to.path.begin() + end);
        std::vector<Move> can;
        for (int k = 0; k < to.steps; ++k) {
            Move m = to.path[k];
            if (m.kind == Kind::Sell) m.option = 0;
            moves(to.d, can);
            if (std::find(can.begin(), can.end(), m) == can.end()) return;
            duel::play(to.d, to.path[k]);
        }
        if (to.d == c.d) c = to;
    }
    void notes(const char* key, Duel d, const Candidate& c) {
        list(key, std::vector<Move>(c.path.begin(), c.path.begin() + c.steps), [&](const Move& m) { add("\"%s\"", note(d, m).c_str()), duel::play(d, m); });
    }
    template <class... A> void add(const char* format, A... a) {
        char part[400];
        std::snprintf(part, sizeof part, format, a...);
        text += part;
    }
    template <class V, class F> void list(const char* key, const V& v, F f) {
        add("\"%s\":[", key);
        bool comma = false;
        for (const auto& e : v) { if (comma) text += ','; comma = true; f(e); }
        text += ']';
    }
    void cards_of(const char* key, const Bits& b) {
        std::vector<int> v;
        b.each([&](int c) { v.push_back(c); });
        list(key, v, [&](int c) { add("\"%s\"", cards()[c].name); });
    }
    void tiles(const char* key, Mask m) {
        std::vector<int> v;
        for (; m; m &= m - 1) v.push_back(std::countr_zero(m));
        list(key, v, [&](int i) { add("%d", i); });
    }
    void path(const char* key, const Candidate& c) {
        list(key, std::vector<Move>(c.path.begin(), c.path.begin() + c.steps), [&](const Move& m) { add("\"%s\"", name(m).c_str()); });
    }
    Bits late;  // cards of our hand that are not known yet
    void state(const Duel& d) {
        add("\"state\":{\"gen\":%d,\"temp\":%d,\"oxygen\":%d,\"turn\":%d,\"starter\":%d,", d.generation, -30 + 2 * d.temp, d.oxygen, d.turn, d.starter);
        tiles("ocean", d.ocean), text += ',';
        list("milestone", d.milestone, [&](int v) { add("%d", v); }), text += ',';
        list("award", d.award, [&](int v) { add("%d", v); }), text += ",\"p\":[";
        for (int q = 0; q < d.n(); ++q) {
            const Side& s = d.p[q];
            add("%s{\"corp\":\"%s\",\"tr\":%d,\"points\":%d,\"passed\":%d,\"off\":%d,", q ? "," : "", s.corp == kNoCorp ? "" : corp_name(static_cast<Corp>(s.corp)), s.tr, points(d, q), s.passed, s.off_cities);
            list("stock", s.stock, [&](int v) { add("%d", v); }), text += ',';
            list("prod", s.prod, [&](int v) { add("%d", v); }), text += ',';
            list("tags", s.tags, [&](int v) { add("%d", v); }), text += ',';
            list("goals", std::array{0, 1, 2, 3, 4}, [&](int k) { add("[%d,%d]", milestone_progress(d, q, k), award_standing(d, q, k)); }), text += ',';
            Bits used;
            for (uint64_t m = s.acted; m; m &= m - 1) used.set(action_card(std::countr_zero(m)));
            cards_of("used", used), text += ',', cards_of("hand", q ? s.hand : s.hand.minus(late)), text += ',', cards_of("played", s.played), text += ',', cards_of("events", s.events), text += ',';
            tiles("green", s.green), text += ',', tiles("city", s.city), text += ',', tiles("special", s.special), text += ',', tiles("claim", s.claim), text += ",\"on\":{";
            bool comma = false;
            for (int h = 0; h < kHolders; ++h) if (s.counter[h]) add("%s\"%s\":%d", comma ? "," : "", cards()[holder_card(h)].name, s.counter[h]), comma = true;
            text += "}}";
        }
        text += "]}";
    }
    // Positions within a turn, each after a whole action; `to` is the number of steps of the path done.
    void between(Duel d, const Candidate& c) {
        const int me = d.turn;
        bool comma = false;
        text += "\"mid\":[";
        for (int k = 0; k + 1 < c.steps; ++k) {
            const Move& m = c.path[k];
            duel::play(d, m);
            if ((m.kind == Kind::Sell && m.option) || d.turn != me || phase(d) != Phase::Act || c.path[k + 1].kind == Kind::EndTurn || m.kind == Kind::EndTurn) continue;
            add("%s{\"to\":%d,", comma ? "," : "", k + 1), state(d), text += '}', comma = true;
        }
        text += "],";
    }
    void raw(const Move& m) {
        add("[%d,%d,%d,%d,%d", static_cast<int>(m.kind), m.id, m.option, m.a, m.b);
        if (m.target != kNoCard || m.save) add(",%d", m.target);
        if (m.save) add(",%d", m.save);
        text += ']';
    }
    void raw(const char* key, const Candidate& c) {
        list(key, std::vector<Move>(c.path.begin(), c.path.begin() + c.steps), [&](const Move& m) { raw(m); });
    }
    // `views`: what each player's net thinks of the position afterwards.
    void open(const char* kind, int me) { add("%s{\"kind\":\"%s\",\"p\":%d,", first ? "" : ",\n", kind, me), first = false; }
    void close(const Duel& d, const Seats& who) {
        std::vector<Value> v(d.n());
        std::vector<Value> out;
        for (int q = 0; q < d.n(); ++q) who[q]->evaluate(1, [&](int) -> const Duel& { return d; }, d, q, out), v[q] = out[0];
        list("views", v, [&](const Value& x) { add("[%.4f,%.2f,%.1f]", x.win, x.margin, x.left); });
        text += ',', state(d), text += '}';
    }
    // The options worth showing: turns that differ only in the spaces of their tiles are one line.
    void options(const Trace& t, int me, const Bits* offered) {
        add("\"count\":%ld,\"cut\":%s,", t.count, t.cut ? "true" : "false");
        struct Group { const Option* best; std::vector<const Option*> spaces; };
        std::vector<Group> groups;
        std::map<std::string, int> known;
        std::map<std::string, bool> seen;
        for (const Option& o : t.options) {
            std::string key;
            bool fresh = false;
            for (int k = 0; k < o.turn.steps; ++k)
                if (o.turn.path[k].kind != Kind::Place) {
                    const std::string step = name(o.turn.path[k]);
                    key += step + '|';
                    if (!seen[step]) fresh = true;
                }
            if (offered) key = std::to_string(o.turn.d.p[me].corp), (o.turn.d.p[me].hand & *offered).each([&](int c) { key += ' ' + std::to_string(c); });
            if (const auto at = known.find(key); at != known.end()) {
                if (groups[at->second].spaces.size() < 6) groups[at->second].spaces.push_back(&o);
                continue;
            }
            // The best 20, then only turns with an action not shown so far.
            if (groups.size() >= 20 && !fresh) continue;
            for (int k = 0; k < o.turn.steps; ++k) if (o.turn.path[k].kind != Kind::Place) seen[name(o.turn.path[k])] = true;
            known[key] = static_cast<int>(groups.size()), groups.push_back({&o, {}});
        }
        list("options", groups, [&](const Group& g) {
            Option o = *g.best;
            if (from && !offered) tidy(*from, o.turn);
            const Side& s = o.turn.d.p[me];
            text += '{';
            if (offered) add("\"corp\":\"%s\",", corp_name(static_cast<Corp>(s.corp))), cards_of("take", s.hand & *offered);
            else path("path", o.turn), text += ',', raw("moves", o.turn);
            if (from && !offered) text += ',', notes("notes", *from, o.turn);
            add(",\"win\":%.4f,\"margin\":%.2f,\"left\":%.1f,\"score\":%.2f,\"money\":%d", o.value.win, o.value.margin, o.value.left, o.score, s.stock[MC]);
            if (o.played > kNotPlayed) {
                if (from) tidy(o.turn.d, o.next);
                add(",\"played\":%.2f,", o.played), path("next", o.next);
                if (from) text += ',', notes("next_notes", o.turn.d, o.next);
            }
            if (!g.spaces.empty()) {
                text += ',';
                list("spaces", g.spaces, [&](const Option* x) {
                    std::string at;
                    Candidate turn = x->turn;
                    if (from && !offered) tidy(*from, turn);
                    for (int k = 0; k < turn.steps; ++k) if (turn.path[k].kind == Kind::Place) at += (at.empty() ? "" : ",") + std::to_string(turn.path[k].id);
                    add("[[%s],%.2f]", at.c_str(), x->score);
                });
            }
            text += '}';
        });
        text += ',';
    }
};
thread_local Story* g_story = nullptr;

struct Log { bool on = false; } g_log;
#define SAY(...) do { if (g_log.on) std::printf(__VA_ARGS__); } while (0)

Played game(uint64_t seed, bool corporate, const Seats& who, double keep, std::mt19937_64* sample, int players = 2) {
    Table t(seed, corporate);
    Played out;
    Duel d = new_duel(corporate, players);
    auto record = [&](const Duel& at, int me, const Value& guess) {
        if (!keep || at.over) return;
        Record r;
        // Every position is kept until the end of the game (for the later scores), inputs only of some.
        if (std::uniform_real_distribution<>()(*sample) < keep) {
            thread_local Sparse x;
            inputs(at, me, x);
            r.at.assign(x.at.begin(), x.at.begin() + x.count), r.value.resize(x.count);
            for (int k = 0; k < x.count; ++k) r.value[k] = _cvtss_sh(x.value[k], 0);
        }
        r.guess = guess, r.player = static_cast<uint8_t>(me), r.generation = at.generation;
        out.records.push_back(std::move(r));
    };
    auto deal = [&](int n) {
        Bits b;
        for (int k = 0; k < n; ++k) if (const int c = t.next(d); c >= 0) b.set(c);
        return b;
    };
    auto throw_away = [&](const Bits& b) { b.each([&](int i) { t.discard.push_back(static_cast<uint8_t>(i)); }); };
    auto collect = [&](const Duel& before) {
        const int q = before.turn;
        const Side &a = before.p[q], &b = d.p[q];
        const Bits gone = (a.hand | before.offer).minus(b.hand | b.played | b.events | d.offer);
        out.sold[q] += a.hand.minus(b.hand | b.played | b.events).count();
        throw_away(gone);
    };
    std::vector<Candidate> list;
    std::vector<Bits> sets;
    // The players choose without seeing what the other takes.
    auto research = [&](bool first) {
        std::array<Bits, kSeats> offered;
        for (int p = 0; p < players; ++p) offered[p] = deal(first ? 10 : 4);
        const Duel before = d;
        std::array<Side, kSeats> side{};
        std::array<Bits, kSeats> gone{};
        std::array<Trace, kSeats> trace;
        for (int p = 0; p < players; ++p) {
            list.clear();
            Chooser& c = *who[p];
            if (g_story) c.trace = &trace[p];
            const bool any = first && c.brain.any_corp > 0 && std::uniform_real_distribution<>()(c.rng) < c.brain.any_corp;
            const int only = any ? static_cast<int>(c.rng() % 2) : -1;
            for (int k = 0; k < (first ? 2 : 1); ++k) {
                if (only >= 0 && k != only) continue;
                Duel e = before;
                if (first) take_corporation(e, p, t.corps[p][k]);
                Chooser::subsets(offered[p], most_bought(e, p), sets);
                for (const Bits& take : sets) {
                    list.push_back({e, {}, 0});
                    buy(list.back().d, p, offered[p], take);
                }
            }
            const Chooser::Choice best = c.set(list, before, p, before.starter == p);
            c.trace = nullptr;
            side[p] = best.turn.d.p[p], gone[p] = best.turn.d.gone[p];
            record(best.turn.d, p, best.value);
            const Bits took = side[p].hand & offered[p];
            out.bought[p] += took.count();
            throw_away(offered[p].minus(took));
            if (g_log.on) {
                SAY("  player %d%s%s buys %d:", p + 1, first ? " " : "", first ? corp_name(static_cast<Corp>(side[p].corp)) : "", took.count());
                took.each([](int i) { SAY(" %s;", cards()[i].name); });
                SAY("   [win %.0f%%, margin %+.1f]\n", 100 * best.value.win, best.value.margin);
            }
        }
        d.p = side, d.gone = gone, d.to_buy = 0;
        if (g_story)
            for (int p = 0; p < players; ++p) {
                g_story->open(first ? "start" : "buy", p), g_story->cards_of("offered", offered[p]), g_story->text += ',', g_story->cards_of("took", side[p].hand & offered[p]), g_story->text += ',';
                g_story->options(trace[p], p, &offered[p]), g_story->close(d, who);
            }
    };
    research(true);
    out.starts.emplace_back(d);
    while (!d.over) {
        const Duel before = d;
        const int me = d.turn;
        switch (phase(d)) {
            case Phase::Research:
                SAY("generation %d: temperature %d, oxygen %d, oceans %d, points", d.generation, -30 + 2 * d.temp, d.oxygen, d.oceans);
                for (int p = 0; p < players; ++p) SAY("%s %d", p ? " :" : "", points(d, p));
                SAY("\n");
                research(false);
                out.starts.emplace_back(d);
                break;
            case Phase::Reveal:
                reveal(d, t);
                if (g_story) g_story->open("draw", me), g_story->cards_of("drew", d.p[me].hand.minus(before.p[me].hand)), g_story->text += ',', g_story->cards_of("turned", d.offer), g_story->text += ',', g_story->cards_of("searched", before.search ? d.gone[0].minus(before.gone[0]) : Bits{}), g_story->text += ',', g_story->close(d, who);
                break;
            case Phase::Choose: {
                Chooser::subsets(d.offer, most_choices(d), sets);
                list.clear();
                for (const Bits& take : sets) list.push_back({d, {}, 0}), choose(list.back().d, take);
                Trace trace;
                if (g_story) who[me]->trace = &trace;
                const Chooser::Choice best = who[me]->set(list, before, me, false);
                who[me]->trace = nullptr;
                d = best.turn.d;
                if (g_story) g_story->open("choose", me), g_story->cards_of("offered", before.offer), g_story->text += ',', g_story->cards_of("took", d.p[me].hand & before.offer), g_story->text += ',', g_story->options(trace, me, &before.offer), g_story->close(d, who);
                record(d, me, best.value);
                collect(before);
                break;
            }
            default: {
                Trace trace;
                if (g_story) who[me]->trace = &trace;
                const Chooser::Choice best = who[me]->turn(d, who[me]->brain.limit, true);
                who[me]->trace = nullptr;
                if (g_story) g_story->open("turn", me), g_story->path("path", best.turn), g_story->text += ',', g_story->between(d, best.turn), g_story->options(trace, me, nullptr), g_story->close(best.turn.d, who);
                if (g_log.on) {
                    SAY("  player %d (%d M€):", me + 1, d.p[me].stock[MC]);
                    for (int k = 0; k < best.turn.steps; ++k) SAY(" %s%s", k ? "| " : "", name(best.turn.path[k]).c_str());
                    SAY("   [win %.0f%%, margin %+.1f, %.1f left]\n", 100 * best.value.win, best.value.margin, best.value.left);
                }
                d = best.turn.d;
                record(d, me, best.value);
                collect(before);
            }
        }
    }
    out.end = d;
    for (int p = 0; p < players; ++p) out.corp[p] = d.p[p].corp;
    return out;
}

template <class F> void parallel(int n, int threads, F f) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t) pool.emplace_back([&, t] { for (int i; (i = next++) < n;) f(i, t); });
    for (auto& t : pool) t.join();
}

std::unique_ptr<Net> load(const std::string& path, const Options& o) {
    return path == "none" || path.starts_with("solo:") ? nullptr : std::make_unique<Net>(path, o.gpu);
}
std::unique_ptr<SoloNet> load_solo(const std::string& path) {  // solo:FILE
    return path.starts_with("solo:") ? std::make_unique<SoloNet>(path.substr(5)) : nullptr;
}
void report(const Net* net) {
#ifdef WITH_GPU
    if (net && net->gpu) std::printf("  %s\n", net->gpu->report().c_str());
#endif
    (void)net;
}

// File: rows, entries, inputs (int64), then per row: end of its entries, game, target win, margin
// and generations left, final win and margin, mode; then the entries.
int selfplay(const Options& o) {
    const auto net = load(o.weights, o);
    std::vector<std::unique_ptr<Net>> old;
    for (size_t from = 0; from < o.pool.size();) {
        const size_t to = std::min(o.pool.find(',', from), o.pool.size());
        old.push_back(load(o.pool.substr(from, to - from), o)), from = to + 1;
    }
    std::mutex lock;
    std::vector<int64_t> end;
    std::vector<int32_t> game_of;
    std::vector<float> win, margins, left, final_win, final_margin;
    std::vector<uint8_t> mode;
    std::vector<int16_t> at;
    std::vector<uint16_t> value;
    std::vector<uint8_t> player;
    std::vector<uint16_t> future;                                 // a row each
    std::vector<int8_t> ends(size_t(o.games) * kSeats * kEndSize);  // game, player
    std::array<std::atomic<long>, 2 * (kSeats + 1)> games{}, generations{}, points_sum{}, first_wins{};  // mode + 2 * players
    std::atomic<long> positions{0}, turns{0}, cut{0}, capped{0}, decisions{0};
    const Brain mine{net.get(), o.bonus, o.noise, o.random, o.any_corp, o.limit, o.sets, nullptr, 2, o.metal, o.peek};
    parallel(o.games, o.threads, [&](int g, int) {
        std::mt19937_64 rng((o.seed + g) * 0x9E3779B97F4A7C15ull + 99);
        const int n = o.players ? o.players : o.fewest + g / 2 % (kSeats + 1 - o.fewest);
        std::vector<Chooser> choosers;
        for (int q = 0; q < n; ++q) choosers.push_back({mine, nullptr, std::mt19937_64(rng()), 0, 0, 0, {}, {}});
        const bool corporate = o.corporate < 0 ? g & 1 : o.corporate;
        int stranger = -1;
        if (!old.empty() && std::uniform_real_distribution<>()(rng) < o.pool_share) {
            stranger = static_cast<int>(rng() % n);
            choosers[stranger].brain.net = old[rng() % old.size()].get();
        }
        Seats who{};
        for (int q = 0; q < n; ++q) who[q] = &choosers[q];
        Played p = game(o.seed + g, corporate, who, o.keep * 2 / n, &rng, n);  // as many positions from every number of players
        const int kind = corporate + 2 * n;
        ++games[kind], generations[kind] += p.end.generation - 1;
        for (int q = 0; q < n; ++q) points_sum[kind] += points(p.end, q);
        first_wins[kind] += result(p.end, 0) > 0.5;
        capped += !p.end.terraformed(), decisions += static_cast<long>(p.records.size());
        for (const Chooser& c : choosers) positions += c.positions, turns += c.turns, cut += c.cut;
        // Targets from the end backwards: lambda 1 is the final result alone.
        std::array<std::array<float, 2>, kSeats> later{};
        for (int q = 0; q < n; ++q) later[q] = {static_cast<float>(result(p.end, q)), static_cast<float>(margin(p.end, q))};
        const auto last = later;
        std::vector<std::array<float, 2>> target(p.records.size());
        const float l = static_cast<float>(o.lambda);
        for (size_t i = p.records.size(); i-- > 0;) {
            const Record& r = p.records[i];
            auto& next = later[r.player];
            target[i] = next;
            next = {l * next[0] + (1 - l) * r.guess.win, l * next[1] + (1 - l) * r.guess.margin};
        }
        std::vector<int8_t> seen;
        std::array<int, kSeats> best{};
        for (int q = 0; q < n; ++q) end_targets(p.end, q, seen), best[q] = rival(p.end, q);
        std::copy(seen.begin(), seen.end(), ends.begin() + static_cast<long>(size_t(g) * kSeats * kEndSize));
        const Snapshot final(p.end);
        std::lock_guard<std::mutex> hold(lock);
        for (size_t i = 0; i < p.records.size(); ++i) {
            const Record& r = p.records[i];
            if (r.at.empty() || r.player == stranger) continue;  // an old net's choices are not learned from
            at.insert(at.end(), r.at.begin(), r.at.end()), value.insert(value.end(), r.value.begin(), r.value.end());
            end.push_back(static_cast<int64_t>(at.size())), game_of.push_back(g);
            win.push_back(target[i][0]), margins.push_back(target[i][1]), left.push_back(static_cast<float>(p.end.generation - r.generation));
            final_win.push_back(last[r.player][0]), final_margin.push_back(last[r.player][1]), mode.push_back(corporate);
            player.push_back(r.player);
            const size_t ahead = size_t(r.generation) - 1 + kAhead;
            const Snapshot& then = ahead < p.starts.size() ? p.starts[ahead] : final;
            for (int q : {int(r.player), best[r.player]}) for (float v : then.side[q]) future.push_back(_cvtss_sh(v, 0));
        }
    });
    {  // first the extra targets, so that games are never there without them
        std::ofstream f(o.out + ".aux", std::ios::binary);
        const int64_t head[] = {static_cast<int64_t>(end.size()), o.games, kEndSize, kFuture, hand_input()};
        f.write(reinterpret_cast<const char*>(head), sizeof head);
        f.write(reinterpret_cast<const char*>(player.data()), static_cast<std::streamsize>(player.size()));
        f.write(reinterpret_cast<const char*>(future.data()), static_cast<std::streamsize>(future.size() * 2));
        f.write(reinterpret_cast<const char*>(ends.data()), static_cast<std::streamsize>(ends.size()));
        f.close();
        if (!f) return std::fprintf(stderr, "cannot write %s.aux\n", o.out.c_str()), 1;
    }
    std::ofstream f(o.out + ".tmp", std::ios::binary);
    const int64_t head[] = {static_cast<int64_t>(end.size()), static_cast<int64_t>(at.size()), input_count()};
    f.write(reinterpret_cast<const char*>(head), sizeof head);
    auto write = [&](const auto& v) { f.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size() * sizeof v[0])); };
    write(end), write(game_of), write(win), write(margins), write(left), write(final_win), write(final_margin), write(mode), write(at), write(value);
    f.close();
    if (!f || std::rename((o.out + ".tmp").c_str(), o.out.c_str())) return std::fprintf(stderr, "cannot write %s\n", o.out.c_str()), 1;
    for (size_t m = 0; m < games.size(); ++m) if (games[m])
        std::printf("selfplay %s: %ld games of %zu, %.1f generations, %.1f points a player, first player wins %.1f%%\n", m % 2 ? "corporate" : "base", games[m].load(), m / 2, double(generations[m]) / games[m],
                    double(points_sum[m]) / (m / 2) / games[m], 100. * first_wins[m] / games[m]);
    std::printf("  %zu positions saved of %ld decisions, %.0f scored a game, %.0f a turn, %.1f%% of turns cut, %ld games stopped at the limit\n", end.size(), decisions.load(), double(positions) / o.games,
                double(positions) / turns, 100. * cut / turns, capped.load());
    report(net.get());
    return 0;
}

int match(const Options& o) {
    const auto a = load(o.a, o), b = load(o.b, o);
    struct Sum { std::mutex lock; double wins = 0, squares = 0, margin = 0, margins = 0; long pairs = 0, generations = 0;
        double seat[kSeats] = {}; std::map<int, std::array<double, 2>> corp; long bought[2] = {}, sold[2] = {}, left[2] = {}, played[2] = {}, points[2] = {}; };
    std::array<Sum, 2> sums;
    const auto solo_a = load_solo(o.a), solo_b = load_solo(o.b);
    const Brain x{a.get(), o.bonus_a < 0 ? o.bonus : o.bonus_a, 0, 0, 0, o.limit, o.sets, solo_a.get(), o.finish_a, o.metal, o.peek}, y{b.get(), o.bonus_b < 0 ? o.bonus : o.bonus_b, 0, 0, 0, o.limit_b ? o.limit_b : o.limit, o.sets_b ? o.sets_b : o.sets, solo_b.get(), 2, o.metal_b, o.peek_b};
    const int modes = o.corporate < 0 ? 2 : 1, n_seats = o.players;
    if (n_seats > 2 && (solo_a || solo_b)) return std::fprintf(stderr, "the solo net plays two-player games only\n"), 1;
    // A set: the same deck with A in each seat in turn, and B in all others.
    parallel(o.pairs * modes * n_seats, o.threads, [&](int k, int) {
        struct Part { int games = 0; double won = 0, by = 0; };
        static std::mutex lock;
        static std::map<int, Part> half;  // sets not finished yet
        const int seat = k % n_seats, id = k / n_seats, corporate = o.corporate < 0 ? id & 1 : o.corporate, deck = id / modes;
        Chooser ca{x, nullptr, std::mt19937_64(k), 0, 0, 0, {}, {}}, cb{y, nullptr, std::mt19937_64(k + 1), 0, 0, 0, {}, {}};
        Seats who;
        who.fill(&cb), who[seat] = &ca;
        const Played p = game(o.seed + deck, corporate, who, 0, nullptr, n_seats);
        const double won = result(p.end, seat), by = margin(p.end, seat);
        Sum& s = sums[corporate];
        {
            std::lock_guard<std::mutex> hold(s.lock);
            s.generations += p.end.generation - 1, s.seat[seat] += won;
            for (int q = 0; q < n_seats; ++q) {
                const int side = q == seat ? 0 : 1;
                s.bought[side] += p.bought[q], s.sold[side] += p.sold[q], s.left[side] += p.end.p[q].hand.count();
                s.played[side] += p.end.p[q].played.count() + p.end.p[q].events.count(), s.points[side] += points(p.end, q);
            }
            auto& c = s.corp[p.corp[seat]];
            c[0] += won, ++c[1];
        }
        Part whole;
        {
            std::lock_guard<std::mutex> hold(lock);
            Part& at = half[id];
            ++at.games, at.won += won, at.by += by;
            if (at.games < n_seats) return;
            whole = at, half.erase(id);
        }
        std::lock_guard<std::mutex> hold(s.lock);
        const double w = whole.won / n_seats, m = whole.by / n_seats;
        ++s.pairs, s.wins += w, s.squares += w * w, s.margin += m, s.margins += m * m;
    });
    for (int m = 0; m < 2; ++m) {
        const Sum& s = sums[m];
        if (!s.pairs) continue;
        const double n = static_cast<double>(s.pairs), w = s.wins / n, d = s.margin / n;
        std::printf("match %s: A wins %.2f%% +- %.2f of %ld games", m ? "corporate" : "base", 100 * w, 100 * std::sqrt(std::max(0., s.squares / n - w * w) / n), n_seats * s.pairs);
        if (n_seats > 2) std::printf(" with %d players (even: %.1f%%)", n_seats, 100. / n_seats);
        std::printf(", margin %+.2f +- %.2f, %.1f generations; A by seat", d, std::sqrt(std::max(0., s.margins / n - d * d) / n), s.generations / n / n_seats);
        for (int q = 0; q < n_seats; ++q) std::printf("%s %.1f%%", q ? "," : "", 100. * s.seat[q] / n);
        std::puts("");
        for (int side = 0; side < 2; ++side) {
            const double games = n * n_seats * (side ? n_seats - 1 : 1);
            std::printf("  %c a game: points %.1f, played %.1f, bought %.1f, sold %.1f, left in hand %.1f;", 'A' + side, s.points[side] / games, s.played[side] / games, s.bought[side] / games, s.sold[side] / games, s.left[side] / games);
        }
        std::printf("\n  A by corporation:");
        for (const auto& [c, v] : s.corp) std::printf(" %s %.0f%% of %.0f,", corp_name(static_cast<Corp>(c)), 100 * v[0] / v[1], v[1]);
        std::puts("");
    }
    report(a.get()), report(b.get());
    return 0;
}

int show(const Options& o) {
    const auto a = load(o.a, o), b = load(o.b, o);
    Chooser x{{a.get(), o.bonus, 0, 0, 0, o.limit, o.sets}, nullptr, std::mt19937_64(1), 0, 0, 0, {}, {}}, y{{b.get(), o.bonus, 0, 0, 0, o.limit, o.sets}, nullptr, std::mt19937_64(2), 0, 0, 0, {}, {}};
    g_log.on = true;
    Seats who;
    who.fill(&y), who[0] = &x;
    const Played p = game(o.seed, o.corporate != 0, who, 0, nullptr, o.players);
    std::printf("end:");
    for (int q = 0; q < p.end.n(); ++q) std::printf("%s %d", q ? " :" : "", points(p.end, q));
    std::printf(" after %d generations\n", p.end.generation - 1);
    return 0;
}

int replay(const Options& o) {
    const auto a = load(o.a, o), b = load(o.b, o);
    std::vector<std::string> games(o.games);
    const auto mode = [&](int g) { return o.corporate < 0 ? g % 2 : o.corporate; };
    parallel(o.games, std::min(o.threads, o.games), [&](int g, int) {
        const Brain x{a.get(), o.bonus, 0, 0, 0, o.limit, o.sets}, y{b.get(), o.bonus, 0, 0, 0, o.limit, o.sets};
        Chooser ca{x, nullptr, std::mt19937_64(1), 0, 0, 0, {}, {}}, cb{y, nullptr, std::mt19937_64(2), 0, 0, 0, {}, {}};
        Story story;
        story.add("{\"seed\":%llu,\"corporate\":%d,\"steps\":[\n", static_cast<unsigned long long>(o.seed + g), mode(g));
        g_story = &story;
        Seats who;
        who.fill(&cb), who[0] = &ca;
        const Played p = game(o.seed + g, mode(g), who, 0, nullptr, o.players);
        g_story = nullptr;
        story.text += "],";
        std::vector<int> all;
        for (int q = 0; q < p.end.n(); ++q) all.push_back(points(p.end, q));
        story.list("points", all, [&](int v) { story.add("%d", v); });
        story.add(",\"result\":%.1f,\"generations\":%d}", result(p.end, 0), p.end.generation - 1);
        games[g] = std::move(story.text);
    });
    std::ofstream f(o.out);
    f << "{\"nets\":[\"" << o.a << "\",\"" << o.b << "\"],\"bonus\":" << o.bonus << ",\"map\":[";
    for (int i = 0; i < kSpaces; ++i) {
        const Space& s = board()[i];
        f << (i ? "," : "") << '[' << s.row << ',' << s.x << ',' << s.ocean_area << ',' << s.noctis << ",\"" << std::string(s.plants, 'P') + std::string(s.steel, 'S') + std::string(s.titanium, 'T') + std::string(s.cards, 'C') << "\"]";
    }
    f << "],\"actions\":[";
    for (int k = 0; k < kActionCards && action_card(k) >= 0; ++k) f << (k ? ",\"" : "\"") << cards()[action_card(k)].name << '"';
    f << "],\"holders\":[";
    for (int k = 0; k < kHolders && holder_card(k) >= 0; ++k) f << (k ? ",\"" : "\"") << cards()[holder_card(k)].name << '"';
    f << "],\"games\":[\n";
    for (int g = 0; g < o.games; ++g) f << (g ? ",\n" : "") << games[g];
    f << "]}\n";
    f.close();
    return f ? 0 : (std::fprintf(stderr, "cannot write %s\n", o.out.c_str()), 1);
}

#include "duel_advisor.hpp"

int advise(const Options& o) {
    const auto net = load(o.weights, o);
    Advisor a{{{net.get(), o.bonus, 0, 0, 0, o.limit, o.sets, nullptr, 2, o.metal, o.peek}, nullptr, std::mt19937_64(1), 0, 0, 0, {}, {}}};
    for (std::string line; std::getline(std::cin, line);) std::cout << a.answer(line) << std::endl;
    return 0;
}

int test(const Options& o) {
    const auto net = load(o.weights, o);
    std::atomic<long> positions{0}, dropped{0}, swapped{0};
    std::atomic<double> worst{0};
    auto fail = [](const char* what) { std::printf("FAILED: %s\n", what), std::exit(1); };
    parallel(o.games, std::min(o.threads, 16), [&](int g, int) {
        std::mt19937_64 rng(o.seed + g);
        Brain brain{net.get(), 100, 3, 0.05, 0.5, 600, 3};
        Chooser a{brain, nullptr, std::mt19937_64(rng()), 0, 0, 0, {}, {}}, b{brain, nullptr, std::mt19937_64(rng()), 0, 0, 0, {}, {}};
        // Positions of a game: those before each turn, taken again from its start.
        Table t(o.seed + g, g & 1);
        Duel d = new_duel(g & 1, o.players);
        for (int p = 0; p < o.players; ++p) {
            Bits offered;
            for (int k = 0; k < 10; ++k) offered.set(t.next(d));
            take_corporation(d, p, t.corps[p][0]);
            Bits take;
            offered.each([&](int c) { if (take.count() < 6) take.set(c); });
            buy(d, p, offered, take);
        }
        std::vector<Candidate> list, kept;
        Sparse x, y;
        for (int step = 0; !d.over && step < 400; ++step) {
            check(d);
            if (phase(d) == Phase::Research) {
                for (int p = 0; p < o.players; ++p) {
                    Bits offered;
                    for (int k = 0; k < 4; ++k) if (const int c = t.next(d); c >= 0) offered.set(c);
                    Bits take;
                    offered.each([&](int c) { if (take.count() < std::min(2, most_bought(d, p))) take.set(c); });
                    buy(d, p, offered, take);
                }
                continue;
            }
            if (phase(d) == Phase::Reveal) { reveal(d, t); continue; }
            if (phase(d) == Phase::Choose) { choose(d, {}); continue; }
            const int me = d.turn;
            ++positions;
            // 1. The inputs must not change with the cards in the other hand.
            for (int q = 0; q < o.players; ++q) {
                Duel e = d;
                const Bits unseen = unseen_cards(d, q);
                std::vector<int> ids;
                unseen.each([&](int c) { ids.push_back(c); });
                std::shuffle(ids.begin(), ids.end(), rng);
                size_t at = 0;
                for (int r = 0; r < o.players; ++r) {
                    if (r == q) continue;
                    const size_t n = d.p[r].hand.count();
                    if (ids.size() < at + n) fail("fewer unseen cards than the other hands hold");
                    e.p[r].hand = {}, e.gone[r] = {};
                    for (size_t k = 0; k < n; ++k) e.p[r].hand.set(ids[at++]);
                }
                inputs(d, q, x), inputs(e, q, y);
                if (x.count != y.count || !std::equal(x.at.begin(), x.at.begin() + x.count, y.at.begin()) || !std::equal(x.value.begin(), x.value.begin() + x.count, y.value.begin())) fail("inputs depend on the other hand");
                ++swapped;
                for (int k = 0; k < x.count; ++k) if (x.at[k] < 0 || x.at[k] >= input_count() || !std::isfinite(x.value[k])) fail("bad input");
            }
            // 2. Every turn that the filter drops has a kept one at least as good, found the slow way.
            a.known.clear(), list.clear();
            a.actions({d, {}, 0}, list);
            kept = list;
            drop_dominated(kept, me);
            for (const Candidate& c : list) {
                bool found = false;
                for (const Candidate& k : kept) {
                    Duel u = k.d, v = c.d;
                    // An event without effect against its sale.
                    const Bits more = v.p[me].events.minus(u.p[me].events);
                    bool fine = !more.any() || u.p[me].stock[MC] - v.p[me].stock[MC] >= more.count();
                    u.p[me].events = u.p[me].events | more, u.gone[me] = u.gone[me].minus(more);
                    for (int q = 0; q < o.players && fine; ++q) {
                        const int sign = q == me ? 1 : -1;
                        Side &s = u.p[q], &w = v.p[q];
                        for (int r = 0; r < kResources; ++r) fine &= sign * (s.stock[r] - w.stock[r]) >= 0 && sign * (s.prod[r] - w.prod[r]) >= 0;
                        for (int h = 0; h < kHolders; ++h) fine &= sign * (s.counter[h] - w.counter[h]) >= 0;
                        fine &= sign * (s.tr - w.tr) >= 0 && sign * (s.card_vp - w.card_vp) >= 0;
                        s.stock = w.stock, s.prod = w.prod, s.counter = w.counter, s.tr = w.tr, s.card_vp = w.card_vp;
                    }
                    if (fine && u == v) { found = true; break; }
                }
                if (!found) fail("a dropped turn has no better one");
            }
            dropped += static_cast<long>(list.size() - kept.size());
            // 3. The GPU agrees with the CPU.
#ifdef WITH_GPU
            inputs(d, me, y);
            Differences diff(d, me, y);
            DuelRequest request;
            for (const Candidate& c : kept) {
                request.clear();
                diff.append(c.d, request);
                inputs(c.d, me, x);
                if (!same_differences(y, x, request, 0)) fail("wrong GPU input differences");
            }
#endif
            if (net) {
                std::vector<Value> fast;
                const int n = std::min<int>(40, static_cast<int>(kept.size()));
                a.evaluate(n, [&](int i) -> const Duel& { return kept[i].d; }, d, me, fast);
                for (int i = 0; i < n; ++i) {
                    if (kept[i].d.over) continue;
                    inputs(kept[i].d, me, x);
                    const Value v = net->evaluate(x);
                    const double off = 100 * std::abs(v.win - fast[i].win) + std::abs(v.margin - fast[i].margin);
                    for (double w = worst; off > w && !worst.compare_exchange_weak(w, off);) {}
                }
            }
            // 4. The path of a turn leads to its position.
            const Chooser::Choice best = (me ? b : a).turn(d, 600, true);
            Duel e = d;
            for (int k = 0; k < best.turn.steps; ++k) {
                moves(e, a.list);
                Move m = best.turn.path[k];
                const bool more = m.kind == Kind::Sell && m.option;
                if (more) m.option = 0;
                if (std::find(a.list.begin(), a.list.end(), m) == a.list.end()) fail("an illegal step in a turn");
                duel::play(e, best.turn.path[k]);
            }
            if (!(e == best.turn.d)) fail("a turn does not lead to its position");
            const Duel before = d;
            d = best.turn.d;
            (before.p[me].hand | before.offer).minus(d.p[me].hand | d.p[me].played | d.p[me].events | d.offer).each([&](int c) { t.discard.push_back(static_cast<uint8_t>(c)); });
        }
    });
    std::printf("ok: %ld positions, %ld swaps of the other hand, %ld turns dropped, %d inputs, largest difference GPU to CPU %.3f points\n", positions.load(), swapped.load(), dropped.load(), input_count(), worst.load());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc < 2) return std::fprintf(stderr, "see the head of src/duel_play.cpp\n"), 1;
    Options o;
    const std::map<std::string, int*> ints{{"--games", &o.games}, {"--pairs", &o.pairs}, {"--threads", &o.threads}, {"--finish-a", &o.finish_a}, {"--limit-b", &o.limit_b}, {"--metal", &o.metal}, {"--metal-b", &o.metal_b}, {"--peek", &o.peek}, {"--peek-b", &o.peek_b}, {"--sets-b", &o.sets_b}, {"--limit", &o.limit}, {"--sets", &o.sets}, {"--corporate", &o.corporate}, {"--gpu", &o.gpu}, {"--players", &o.players}, {"--fewest", &o.fewest}};
    const std::map<std::string, double*> reals{{"--bonus", &o.bonus}, {"--bonus-a", &o.bonus_a}, {"--bonus-b", &o.bonus_b}, {"--noise", &o.noise}, {"--random", &o.random}, {"--any-corp", &o.any_corp},
                                               {"--keep", &o.keep}, {"--lambda", &o.lambda}, {"--pool-share", &o.pool_share}};
    const std::map<std::string, std::string*> texts{{"--weights", &o.weights}, {"--a", &o.a}, {"--b", &o.b}, {"--pool", &o.pool}, {"--out", &o.out}};
    for (int i = 2; i < argc; i += 2) {
        const std::string key = argv[i];
        if (i + 1 >= argc) return std::fprintf(stderr, "%s needs a value\n", key.c_str()), 1;
        if (ints.count(key)) *ints.at(key) = std::atoi(argv[i + 1]);
        else if (reals.count(key)) *reals.at(key) = std::atof(argv[i + 1]);
        else if (texts.count(key)) *texts.at(key) = argv[i + 1];
        else if (key == "--seed") o.seed = std::strtoull(argv[i + 1], nullptr, 10);
        else return std::fprintf(stderr, "unknown option %s\n", key.c_str()), 1;
    }
    const std::string mode = argv[1];
    if ((mode == "selfplay" || mode == "replay") && o.out.empty()) return std::fprintf(stderr, "--out is missing\n"), 1;
    if (o.fewest < 2 || o.fewest > kSeats || o.players > kSeats || (o.players < 2 && (o.players || mode != "selfplay"))) return std::fprintf(stderr, "built for up to %d players\n", kSeats), 1;
    if (mode == "inputs") return std::printf("%d\n", input_count()), 0;
    return mode == "selfplay" ? selfplay(o) : mode == "match" ? match(o) : mode == "show" ? show(o) : mode == "replay" ? replay(o) : mode == "advise" ? advise(o) : mode == "test" ? test(o) : 1;
}
