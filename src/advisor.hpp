// Part of src/solo.cpp (included inside its namespace, after Player).
// Advice for a game played elsewhere. Each line on stdin holds the whole game so far as events
// separated by ';', and is answered by one line of JSON. Events:
//   setup CORP CORP CITY CITY GREENERY GREENERY CARD...   (spaces of the neutral tiles; the first ten cards)
//   begin CORP CARD...     the corporation and cards taken      reveal CARD...   cards turned up
//   take CARD...           cards kept from an offer             move M           a move
//   set NAME VALUE         correct a number                     tile FROM TO     correct where a tile went
//   hold CARD, drop CARD   correct the hand             count CARD N    resources on a card in play
// "test GAMES " before the game also plays every plan or set of cards out up to that many times (a few seconds) and ranks by that.
// The line "deal SEED" returns a shuffled game, "cards" the card list.
struct Advisor {
    const Net* net;
    Options o;
    int tests = 0;  // games to play out per plan or set of cards

    static std::string quoted(const std::string& s) {
        std::string out = "\"";
        for (char c : s) (c == '"' || c == '\\' ? out += '\\' : out) += c;
        return out + "\"";
    }
    template <class List, class F>
    static std::string list(const List& items, F f) {
        std::string out = "[";
        for (const auto& x : items) out += (out.size() > 1 ? "," : "") + f(x);
        return out + "]";
    }
    static std::vector<int> ids(const CardSet& set) {
        std::vector<int> out;
        for (size_t i = set._Find_first(); i < kMaxCards; i = set._Find_next(i)) out.push_back(static_cast<int>(i));
        return out;
    }
    static std::string numbers(const std::vector<int>& v) { return list(v, [](int x) { return std::to_string(x); }); }
    // Cards that give plants or something else: the plain move takes the plants.
    static std::string taken(int move) {
        const std::string name = move >= kPlay && move < kPlayAlt ? cards()[move - kPlay].name : "";
        return name == "Imported Hydrogen" || name == "Large Convoy" || name == "Local Heat Trapping" ? "take the plants" : "";
    }
    static std::string moves_json(const std::vector<int>& v) {
        return list(v, [](int m) {
            const std::string note = taken(m);
            return "{\"m\":" + std::to_string(m) + ",\"name\":" + quoted(deal_move_name(m)) + (note.empty() ? "" : ",\"note\":" + quoted(note)) + "}";
        });
    }
    static std::string spaces(Mask m) {
        std::vector<int> v;
        for (; m; m &= m - 1) v.push_back(std::countr_zero(m));
        return numbers(v);
    }
    // What the net expects from here (exact once the game is over).
    std::string outlook(const Deal& d) const {
        std::array<float, kOutputs> out;
        if (d.phase == Phase::Over) out = {float(d.terraformed()), float(d.g.s.steps_left()), float(deal_vp(d)), float(d.g.s.money)};
        else out = net->evaluate(d);
        if (d.terraformed()) out[Win] = 1, out[Missing] = 0;
        char text[120];
        std::snprintf(text, sizeof text, "\"win\":%.4f,\"missing\":%.2f,\"vp\":%.1f", out[Win], std::max(out[Missing], 0.f), out[Points]);
        return text;
    }

    std::vector<Player::Plan> search(const Deal& d, int limit) const {
        std::vector<Player::Plan> plans;
        Options with = o;
        with.full = limit, with.width = 300;
        Player p(net, with, 1);
        p.plans = &plans;
        if (p.full(d).empty() && plans.empty()) {  // too many positions
            Player::Plan plan{p.plan(d), 0, d};
            for (int m : plan.moves) deal_play(plan.end, m);
            plan.value = p.value(plan.end);
            plans.push_back(plan);
        }
        return plans;
    }

    // Results when the engine plays on from each position, on the same shuffles of the cards not seen
    // yet for all, so that plans compare fairly. The net's own guess can be far off. Stops at `tests`
    // shuffles or after kSeconds, but not before kLeast.
    struct Test {
        double win = 0, missing = 0, vp = 0;  // vp: when won
        int games = 0;
        // Points if won, else 0 (the user's goal); the steps only separate plans that never win.
        double score() const { return win * vp - 0.01 * missing; }
    };
    static constexpr double kSeconds = 4;
    static constexpr int kLeast = 20;
    std::vector<Test> test(const std::vector<const Deal*>& from) const {
        const int n = static_cast<int>(from.size());
        std::vector<Result> results(static_cast<size_t>(n) * tests);
        std::atomic<int> started{0};
        Options with = o;
        with.width = 30, with.full = 3000, with.buy = 0;  // quick play
        const auto stop = std::chrono::steady_clock::now() + std::chrono::duration<double>(kSeconds);
        parallel(o.threads, o.threads, [&](int) {
            // Jobs are handed out in order and always finished, so every shuffle but the last is complete.
            while (started < kLeast * n || std::chrono::steady_clock::now() < stop) {
                const int job = started++;
                if (job >= n * tests) return;
                const Deal& at = *from[job % n];
                const int i = job / n;
                std::mt19937_64 rng(i + 1);
                std::vector<uint8_t> rest;
                for (int c = 0; c < kMaxCards; ++c) if (!at.seen[c]) rest.push_back(static_cast<uint8_t>(c));
                std::shuffle(rest.begin(), rest.end(), rng);
                std::array<uint8_t, kMaxCards> deck{};
                for (size_t k = 0; k < rest.size() && at.top + k < deck.size(); ++k) deck[at.top + k] = rest[k];
                Player p(net, with, i + 1);
                Deal d = at;
                p.finish(d, deck, [](const Deal&) {}, [](const Deal&, const std::string&) {}, [](const Deal&, const CardSet&) {});
                results[job] = result(d);
            }
        });
        const int games = std::min<int>(started / std::max(n, 1), tests);
        std::vector<Test> out(n);
        for (int k = 0; k < n; ++k) {
            Test& t = out[k];
            for (int i = 0; i < games; ++i) {
                const Result& r = results[static_cast<size_t>(i) * n + k];
                t.win += !r.missing, t.missing += r.missing, t.vp += r.missing ? 0 : r.vp;
            }
            t.vp /= std::max(t.win, 1.0), t.win /= games, t.missing /= games, t.games = games;
        }
        return out;
    }
    std::string tested(const Test& t) const {
        if (!tests) return "";
        char text[120];
        std::snprintf(text, sizeof text, ",\"tested\":{\"games\":%d,\"win\":%.4f,\"missing\":%.2f,\"vp\":%.1f}", t.games, t.win, t.missing, t.vp);
        return text;
    }

    // The best sets to take: all are scored by the net, the best few by a search of what follows,
    // and the best of those by playing on (if tests are asked for).
    std::string choices(const Deal& d, double& top) const {
        const std::vector<int> cards_ = ids(d.offer);
        const int n = static_cast<int>(cards_.size()), most = most_choices(d);
        struct Choice { CardSet take; double value; Deal after; Test test; };
        std::vector<Choice> all;
        Player p(net, o, 1);
        for (unsigned bits = 0; bits < 1u << n; ++bits) {
            if (std::popcount(bits) > most) continue;
            Choice c{{}, 0, d, {}};
            for (int i = 0; i < n; ++i) if (bits >> i & 1) c.take.set(cards_[i]);
            choose(c.after, c.take);
            c.value = p.value(c.after);
            all.push_back(c);
        }
        const auto better = [](const Choice& a, const Choice& b) { return a.value > b.value; };
        const size_t few = std::min<size_t>(all.size(), 16);  // every set of four cards
        std::partial_sort(all.begin(), all.begin() + few, all.end(), better);
        all.resize(few);
        parallel(static_cast<int>(all.size()), o.threads, [&](int k) {
            Choice& c = all[k];
            if (c.after.phase == Phase::Act) {
                auto plans = search(c.after, 20000);
                c.value = plans[0].value, c.after = plans[0].end;
                if (Player::sells_any(plans[0].moves, c.take)) c.value = -100;  // the smaller set is better
            }
        });
        std::sort(all.begin(), all.end(), better);
        while (all.size() > 1 && all.back().value == -100) all.pop_back();
        if (all.size() > 8) all.resize(8);
        if (tests) {
            if (d.generation() == 1 && all.size() > 4) all.resize(4);  // two corporations, whole games
            std::vector<const Deal*> from;
            for (const Choice& c : all) from.push_back(&c.after);
            const std::vector<Test> results = test(from);
            for (size_t k = 0; k < all.size(); ++k) all[k].test = results[k], all[k].value = results[k].score();
            std::sort(all.begin(), all.end(), better);
        }
        top = all[0].value;
        return list(all, [&](const Choice& c) { return "{\"take\":" + numbers(ids(c.take)) + "," + outlook(c.after) + tested(c.test) + "}"; });
    }

    std::string answer(const std::string& line) const {
        std::istringstream events(line);
        std::string event;
        bool begun = false, set_up = false;
        std::array<int, 2> corps{};
        std::array<int, 4> neutral{};
        std::vector<int> first;
        Deal d;
        auto fail = [](const std::string& why) { return "{\"error\":" + quoted(why) + "}"; };
        auto start = [&](int corp) {
            Setup setup = shuffle_setup(1);
            Deal deal = new_deal(setup, static_cast<Corp>(corp));
            deal.g.s.neutral_cities = bit(neutral[0]) | bit(neutral[1]);
            deal.g.s.neutral_greeneries = bit(neutral[2]) | bit(neutral[3]);
            for (size_t i = 0; i < first.size(); ++i) setup.deck[deal.top + i] = static_cast<uint8_t>(first[i]);
            reveal(deal, setup.deck);
            return deal;
        };
        auto to_set = [](const std::vector<int>& v, size_t from = 0) {
            CardSet s;
            for (size_t i = from; i < v.size(); ++i) if (v[i] >= 0 && v[i] < kMaxCards) s.set(v[i]);
            return s;
        };
        auto refresh = [&] { d.g.used = ~d.hand, d.g.s.hand = static_cast<uint8_t>(d.hand.count()); };
        while (std::getline(events, event, ';')) {
            std::istringstream in(event);
            std::string kind, name;
            if (!(in >> kind)) continue;
            if (kind == "set") in >> name;
            std::vector<int> v;
            for (int x; in >> x;) v.push_back(x);
            if (kind == "setup") {
                if (v.size() != 16 || to_set(v, 6).count() != 10) return fail("setup needs two corporations, four tiles and ten different cards");
                corps = {v[0], v[1]};
                for (int c : corps) if (c < 0 || c >= static_cast<int>(Corp::Count)) return fail("unknown corporation");
                for (int i = 0; i < 4; ++i) {
                    if (v[2 + i] < 0 || v[2 + i] >= kSpaces) return fail("no such space");
                    neutral[i] = v[2 + i];
                }
                first.assign(v.begin() + 6, v.end());
                set_up = true;
                continue;
            }
            if (!set_up) return fail("the game must begin with setup");
            if (kind == "begin") {
                if (v.empty() || (v[0] != corps[0] && v[0] != corps[1])) return fail("choose one of the two corporations");
                d = start(v[0]);
                begun = true;
                v.erase(v.begin());
                kind = "take";
            }
            if (!begun) return fail("choose a corporation first");
            State& s = d.g.s;
            if (kind == "take") {
                const CardSet take = to_set(v);
                if (d.phase != Phase::Choose) return fail("nothing to take now");
                if ((take & ~d.offer).any()) return fail("a card that was not offered");
                if (static_cast<int>(take.count()) > most_choices(d)) return fail("too many cards");
                choose(d, take);
            } else if (kind == "reveal") {
                const size_t need = d.draw + d.look + d.search;
                const CardSet turned = to_set(v);
                if (d.phase != Phase::Reveal) return fail("no cards are due now");
                if (v.size() != need || turned.count() != need) return fail("needs " + std::to_string(need) + " different cards");
                if ((turned & d.seen).any()) return fail("that card was already seen in this game");
                std::array<uint8_t, kMaxCards> deck{};
                for (size_t i = 0; i < need && d.top + i < deck.size(); ++i) deck[d.top + i] = static_cast<uint8_t>(v[i]);
                reveal(d, deck);
            } else if (kind == "move") {
                std::vector<int> legal;
                deal_moves(d, legal);
                if (v.size() != 1 || std::find(legal.begin(), legal.end(), v[0]) == legal.end()) return fail("that move is not possible");
                deal_play(d, v[0]);
            } else if (kind == "set") {
                if (v.size() != 1) return fail("set needs a number");
                std::map<std::string, int16_t*> wide{{"money", &s.money}, {"steel", &s.steel}, {"titanium", &s.titanium}, {"plants", &s.plants},
                    {"energy", &s.energy}, {"heat", &s.heat}, {"money_prod", &s.money_prod}, {"steel_prod", &s.steel_prod},
                    {"titanium_prod", &s.titanium_prod}, {"plants_prod", &s.plant_prod}, {"energy_prod", &s.energy_prod}, {"heat_prod", &s.heat_prod}};
                if (wide.count(name)) {
                    if (v[0] < (name == "money_prod" ? -5 : 0) || v[0] > 999) return fail("out of range");
                    *wide[name] = static_cast<int16_t>(v[0]);
                } else if (name == "tr" && v[0] >= 0 && v[0] < 200) s.tr = static_cast<uint8_t>(v[0]);
                else if (name == "temp" && v[0] >= 0 && v[0] <= kTempSteps) s.temp = static_cast<uint8_t>(v[0]);
                else if (name == "oxygen" && v[0] >= 0 && v[0] <= kMaxOxygen) s.oxygen = static_cast<uint8_t>(v[0]);
                else return fail("cannot set " + name);
            } else if (kind == "tile") {
                if (v.size() != 2 || v[0] < 0 || v[1] < 0 || v[0] >= kSpaces || v[1] >= kSpaces) return fail("tile needs two spaces");
                const Mask from = bit(v[0]), to = bit(v[1]);
                if ((s.ocean_tiles | s.greeneries | s.cities | s.special_tiles | s.neutral_cities | s.neutral_greeneries) & to) return fail("that space is taken");
                Mask* layer = s.ocean_tiles & from ? &s.ocean_tiles : s.greeneries & from ? &s.greeneries : s.cities & from ? &s.cities
                              : s.special_tiles & from ? &s.special_tiles : nullptr;
                if (!layer) return fail("no tile of yours there");
                *layer &= ~from;
                const Space &a = board()[v[0]], &b = board()[v[1]];
                auto shift = [](int16_t& x, int by) { x = static_cast<int16_t>(std::max(0, x + by)); };
                shift(s.plants, b.plants - a.plants), shift(s.steel, b.steel - a.steel), shift(s.titanium, b.titanium - a.titanium);
                shift(s.money, 2 * (std::popcount(b.neighbours & s.ocean_tiles) - std::popcount(a.neighbours & s.ocean_tiles)));
                if (s.corp == Corp::MiningGuild) shift(s.steel_prod, bool(b.steel || b.titanium) - bool(a.steel || a.titanium));
                *layer |= to;
                if (d.capital == v[0]) d.capital = static_cast<int8_t>(v[1]);
                if (d.commercial == v[0]) d.commercial = static_cast<int8_t>(v[1]);
                const int cards_more = b.cards - a.cards;
                if (cards_more && (d.phase == Phase::Act || d.phase == Phase::Reveal)) {
                    d.draw = static_cast<uint8_t>(std::max(0, d.draw + cards_more));
                    d.phase = d.draw || d.look || d.search ? Phase::Reveal : Phase::Act;
                }
            } else if (kind == "count") {
                if (v.size() != 2 || v[0] < 0 || v[0] >= kMaxCards || !d.g.played[v[0]] || v[1] < 0 || v[1] > 99) return fail("count needs a card in play and a number");
                d.g.counter[v[0]] = static_cast<uint8_t>(v[1]);
            } else if (kind == "hold" || kind == "drop") {
                if (v.size() != 1 || v[0] < 0 || v[0] >= kMaxCards) return fail("which card?");
                if (kind == "hold" && d.g.played[v[0]]) return fail("that card is already played");
                d.hand.set(v[0], kind == "hold");
                d.seen.set(v[0]);
                refresh();
            } else {
                return fail("unknown event " + kind);
            }
        }
        if (!set_up) return "{\"phase\":\"empty\"}";
        if (!begun) {
            std::string out = "{\"phase\":\"corporation\",\"offer\":" + numbers(first) + ",\"corps\":[";
            for (int i = 0; i < 2; ++i) {
                const Deal deal = start(corps[i]);
                double top = 0;
                const std::string sets = choices(deal, top);
                out += std::string(i ? "," : "") + "{\"corp\":" + std::to_string(corps[i]) + ",\"value\":" + std::to_string(top) +
                       ",\"most\":" + std::to_string(most_choices(deal)) + ",\"choices\":" + sets + "}";
            }
            return out + "]}";
        }
        const State& s = d.g.s;
        static const char* phases[] = {"reveal", "choose", "discard", "act", "over"};
        std::string out = std::string("{\"phase\":\"") + phases[static_cast<int>(d.phase)] + "\",\"corp\":" + std::to_string(static_cast<int>(s.corp));
        auto field = [&](const char* name, int v) { out += std::string(",\"") + name + "\":" + std::to_string(v); };
        field("generation", std::min<int>(s.generation, kLastGeneration)), field("temp", s.temp), field("oxygen", s.oxygen), field("oceans", s.oceans), field("tr", s.tr);
        field("money", s.money), field("steel", s.steel), field("titanium", s.titanium), field("plants", s.plants), field("energy", s.energy), field("heat", s.heat);
        field("money_prod", s.money_prod), field("steel_prod", s.steel_prod), field("titanium_prod", s.titanium_prod);
        field("plants_prod", s.plant_prod), field("energy_prod", s.energy_prod), field("heat_prod", s.heat_prod);
        field("draw", d.draw), field("look", d.look), field("search", d.search), field("price", d.price), field("keep", d.keep);
        field("points", deal_vp(d)), field("won", d.terraformed());
        out += ",\"tags\":" + list(d.g.tags, [](uint8_t t) { return std::to_string(t); });
        out += ",\"hand\":" + numbers(ids(d.hand)) + ",\"offer\":" + numbers(ids(d.offer)) + ",\"played\":" + numbers(ids(d.g.played)) + ",\"seen\":" + numbers(ids(d.seen));
        out += ",\"counters\":{";
        bool any = false;
        for (int id : ids(d.g.played)) if (d.g.counter[id]) out += (any ? ",\"" : "\"") + std::to_string(id) + "\":" + std::to_string(d.g.counter[id]), any = true;
        out += "},\"acted\":" + numbers(ids(d.g.acted));
        out += ",\"ocean_tiles\":" + spaces(s.ocean_tiles) + ",\"greeneries\":" + spaces(s.greeneries) + ",\"cities\":" + spaces(s.cities) +
               ",\"special\":" + spaces(s.special_tiles) + ",\"neutral_cities\":" + spaces(s.neutral_cities) + ",\"neutral_greeneries\":" + spaces(s.neutral_greeneries);
        if (d.phase == Phase::Choose) {
            double top;
            field("most", most_choices(d));
            out += ",\"choices\":" + choices(d, top);
        } else {
            out += "," + outlook(d);
        }
        if (d.phase == Phase::Act || d.phase == Phase::Discard) {
            std::vector<int> legal;
            deal_moves(d, legal);
            out += ",\"legal\":" + moves_json(legal);
            std::vector<std::pair<Test, Player::Plan>> plans;
            for (const Player::Plan& p : search(d, 100000)) plans.push_back({Test{}, p});
            if (tests) {
                std::vector<const Deal*> from;
                for (const auto& p : plans) from.push_back(&p.second.end);
                const std::vector<Test> results = test(from);
                for (size_t k = 0; k < plans.size(); ++k) plans[k].first = results[k];
            }
            if (tests) std::stable_sort(plans.begin(), plans.end(), [](const auto& a, const auto& b) { return a.first.score() > b.first.score(); });
            out += ",\"plans\":" + list(plans, [&](const auto& p) {
                return "{\"moves\":" + moves_json(p.second.moves) + "," + outlook(p.second.end) + tested(p.first) + "}";
            });
        }
        return out + "}";
    }
};

int advise(const Net* net, const Options& o) {
    if (!net) return std::fprintf(stderr, "needs --weights\n"), 2;
    Advisor advisor{net, o};
    std::string line;
    char buffer[1 << 16];
    while (std::fgets(buffer, sizeof buffer, stdin)) {
        line = buffer;
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
        std::string out;
        advisor.tests = 0;
        if (line.rfind("test ", 0) == 0) {  // test GAMES then the game: also plays every plan out
            char* rest;
            advisor.tests = static_cast<int>(std::clamp(std::strtol(line.c_str() + 5, &rest, 10), 0L, 10000L));
            line = rest;
        }
        if (line == "cards") {
            out = "{\"cards\":[";
            for (int i = 0; i < kMaxCards; ++i) out += (i ? "," : "") + Advisor::quoted(cards()[i].name);
            out += "],\"corps\":[";
            for (int i = 0; i < static_cast<int>(Corp::Count); ++i) out += (i ? "," : "") + Advisor::quoted(corp_name(static_cast<Corp>(i)));
            out += "],\"board\":[";
            for (int i = 0; i < kSpaces; ++i) {
                const Space& a = board()[i];
                char text[200];
                std::snprintf(text, sizeof text, "%s{\"row\":%d,\"x\":%d,\"ocean\":%d,\"noctis\":%d,\"volcano\":%d,\"plants\":%d,\"steel\":%d,\"titanium\":%d,\"cards\":%d}",
                              i ? "," : "", a.row, a.x, a.ocean_area, a.noctis, a.volcanic, a.plants, a.steel, a.titanium, a.cards);
                out += text;
            }
            out += "]}";
        } else if (line.rfind("deal ", 0) == 0) {
            const Setup setup = shuffle_setup(std::strtoull(line.c_str() + 5, nullptr, 10));
            std::array<int, 4> costs;
            for (int i = 0; i < 4; ++i) costs[i] = cards()[setup.deck[i]].cost;
            const NeutralLayout layout = place_neutrals(costs);
            out = "{\"corps\":[" + std::to_string(static_cast<int>(setup.corps[0])) + "," + std::to_string(static_cast<int>(setup.corps[1])) + "],\"cities\":" +
                  Advisor::spaces(layout.cities) + ",\"greeneries\":" + Advisor::spaces(layout.greeneries) + ",\"deck\":" +
                  Advisor::numbers(std::vector<int>(setup.deck.begin() + 4, setup.deck.end())) + "}";
        } else {
            out = advisor.answer(line);
        }
        std::printf("%s\n", out.c_str());
        std::fflush(stdout);
    }
    return 0;
}
