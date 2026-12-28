// Part of duel_play.cpp: a net of the solo game (src/solo.cpp, 1118 inputs) as a two-player player.
//
// Each side is looked at as if it played alone, the other's tiles being the neutral ones: the margin is the points
// the solo net expects for us minus those for them, plus milestones and awards as they stand. The solo game always
// ends after generation 14, knows no attacks, and the other hand is unseen: there only its size counts.
struct SoloNet {
    static constexpr int kIn = 128 + 3 * kMaxCards + 6 * kSpaces, kOut = 4;  // win, missing, points / 50, M€
    static constexpr float kCard = 0.4f;                                     // points for an unseen card: about its 3 M€
    int hidden = 0;
    std::vector<float> w1, b1, w2, b2, w3, b3;  // [from][to]
    explicit SoloNet(const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        int32_t head[4];
        if (!in.read(reinterpret_cast<char*>(head), sizeof head) || head[0] != -4 || head[1] != kIn || head[3] != kOut) {
            std::fprintf(stderr, "%s: not a solo net with %d inputs\n", path.c_str(), kIn);
            std::exit(1);
        }
        hidden = head[2];
        auto read = [&](std::vector<float>& v, size_t n) { v.resize(n), in.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(n * 4)); };
        const size_t h = hidden;
        read(w1, kIn * h), read(b1, h), read(w2, h * h), read(b2, h), read(w3, h * kOut), read(b3, kOut);
        if (!in) std::fprintf(stderr, "%s: cut short\n", path.c_str()), std::exit(1);
    }

    // The inputs in the order of features() in src/solo.cpp.
    static void features(const Duel& d, int q, bool known, Sparse& x) {
        const Side &m = d.p[q], &o = d.p[1 - q];
        x.count = 0;
        int i = 0;
        auto add = [&](float v) { x.add(i++, v); };
        State s;
        s.temp = d.temp, s.oxygen = d.oxygen, s.oceans = d.oceans, s.corp = static_cast<Corp>(m.corp);
        s.ocean_tiles = d.ocean, s.greeneries = m.green, s.cities = m.city, s.special_tiles = m.special | o.special;
        s.neutral_greeneries = o.green, s.neutral_cities = o.city;
        const int gen = std::min<int>(d.generation, 14);
        const bool act = d.turn == q;
        add(d.temp / 19.f), add(d.oxygen / 14.f), add(d.oceans / 9.f), add(d.steps_left() / 42.f), add((15 - gen) / 14.f), add(m.tr / 60.f);
        add(m.stock[MC] / 50.f), add(m.stock[ST] / 10.f), add(m.stock[TI] / 10.f), add(m.stock[PL] / 10.f), add(m.stock[EN] / 8.f), add(m.stock[HE] / 16.f);
        add(m.prod[MC] / 20.f), add(m.prod[ST] / 5.f), add(m.prod[TI] / 5.f), add(m.prod[PL] / 8.f), add(m.prod[EN] / 8.f), add(m.prod[HE] / 10.f);
        add(std::popcount(m.green) / 12.f), add(std::popcount(m.city) / 6.f), add(known ? m.hand.count() / 10.f : 0), add(m.n_events() / 10.f);
        add(m.indentured), add(m.special_design), add(m.tr_raised), add(m.corp_used);
        add(act && (d.draw || d.look || d.search)), add(act && d.university);
        add(act ? d.draw / 4.f : 0), add(act && d.price ? d.look / 4.f : 0), add(act && !d.price ? d.look / 4.f : 0), add(act ? d.university / 2.f : 0);
        add(m.first_action), add(act && d.search);
        const int green = ranked_space(s, Tile::Greenery, 0), ocean = ranked_space(s, Tile::Ocean, 0);
        add(green < 0 ? 0 : board()[green].plants / 2.f), add(green < 0 ? 0 : std::popcount(board()[green].neighbours & d.ocean) / 3.f);
        add(ocean < 0 ? 0 : board()[ocean].plants / 2.f);
        const int per = is_corp(m, Corp::Ecoline) ? 7 : 8;
        add(m.stock[PL] / per / 3.f), add(m.stock[HE] / 8 / 5.f);
        i = 40;
        for (int t = 0; t < kTags; ++t) add(m.tags[t] / 6.f);
        x.add(50 + m.corp, 1), x.add(64 + gen, 1), x.add(88 + d.temp / 2, 1), x.add(98 + d.oxygen / 2, 1), x.add(106 + d.oceans, 1);
        int now = 0, soon = 0, late = 0;
        const int give = slack(m);
        if (known) m.hand.each([&](int c) {
            const Card& card = cards()[c];
            if (requirements(d, q, c, give)) ++now;
            else if (d.temp > card.max_temp + give || d.oxygen > card.max_oxygen + give || d.oceans > card.max_oceans + give) ++late;
            else soon += requirements(d, q, c, give + 2);
        });
        i = 116;
        add(now / 10.f), add(soon / 10.f), add(late / 10.f);
        const Mask greens = m.green | o.green, empty = ~(d.ocean | greens | m.city | o.city | m.special | o.special);
        static const Mask land = [] { Mask l = 0; for (int k = 0; k < kSpaces; ++k) if (!board()[k].ocean_area && !board()[k].noctis) l |= bit(k); return l; }();
        int beside = 0;
        Mask room = 0;
        for (Mask c = m.city; c; c &= c - 1) { const Mask a = board()[std::countr_zero(c)].neighbours; beside += std::popcount(a & greens), room |= a & land & empty; }
        auto most = [&](Tile tile, Mask by) {
            int top = 0;
            if (by) for (Mask l = legal_spaces(s, tile); l; l &= l - 1) top = std::max(top, std::popcount(board()[std::countr_zero(l)].neighbours & by));
            return top;
        };
        add(beside / 10.f), add(std::popcount(room) / 10.f), add(most(Tile::Greenery, m.city) / 3.f), add(most(Tile::City, greens) / 3.f);
        add((d.gone[q].count() + m.n_events()) / 30.f);
        i = 128;
        m.played.each([&](int c) { x.add(i + c, 1); }), i += kMaxCards;
        if (known) m.hand.each([&](int c) { x.add(i + c, 1); });
        i += kMaxCards;
        m.played.each([&](int c) {
            const int a = action_slot(c), h = holder_slot(c);
            x.add(i + c, a >= 0 && m.acted >> a & 1 ? 1.f : h >= 0 ? m.counter[h] / 4.f : 0);
        });
        i += kMaxCards;
        for (Mask layer : {m.green, m.city, d.ocean, m.special, o.city, o.green}) {
            for (; layer; layer &= layer - 1) x.add(i + std::countr_zero(layer), 1);
            i += kSpaces;
        }
    }
    static bool is_corp(const Side& s, Corp c) { return s.corp == static_cast<int>(c); }

    float expected(const Duel& d, int q, bool known) const {
        thread_local Sparse x;
        thread_local std::vector<float> h1, h2;
        features(d, q, known, x);
        const int h = hidden;
        h1 = b1, h2 = b2;
        for (int k = 0; k < x.count; ++k) { const float v = x.value[k], *w = &w1[size_t(x.at[k]) * h]; for (int j = 0; j < h; ++j) h1[j] += v * w[j]; }
        for (int i = 0; i < h; ++i) if (h1[i] > 0) { const float v = h1[i], *w = &w2[size_t(i) * h]; for (int j = 0; j < h; ++j) h2[j] += v * w[j]; }
        float out = b3[2];
        for (int i = 0; i < h; ++i) if (h2[i] > 0) out += h2[i] * w3[size_t(i) * kOut + 2];
        return 50 * out + (known ? 0 : kCard * d.p[q].hand.count());
    }
    static int goals(const Duel& d, int q) {
        int v = 0;
        for (int k = 0; k < 5; ++k) v += 5 * (d.milestone[k] == q + 1) + 5 * (d.award[k] && award_standing(d, q, k) >= award_standing(d, 1 - q, k));
        return v;
    }
    Value value(const Duel& d, int me) const {
        const float margin = expected(d, me, true) + goals(d, me) - expected(d, 1 - me, false) - goals(d, 1 - me);
        return {1 / (1 + std::exp(-margin / 8)), margin, std::max(1.f, 15.f - d.generation)};
    }
};
