// Part of src/solo/solo.cpp (included inside its namespace, after Player).
// Advice for a game played elsewhere. Each line on stdin holds the whole game so far as events
// separated by ';', and is answered by one line of JSON. Events:
//   setup CORP CORP CITY CITY GREENERY GREENERY CARD...   (spaces of the neutral tiles; the first ten cards)
//   begin CORP CARD...     the corporation and cards taken      reveal CARD...   cards turned up
//   take CARD...           cards kept from an offer             move M           a move
//   set NAME VALUE         correct a number                     tile FROM TO     correct where a tile went
//   untile SPACE           take a tile of yours off the map, with what placing it gave
//   hold CARD, drop CARD   correct the hand (hold also takes back a card that was played; numbers and tiles stay)
//   count CARD N           resources on a card in play
// "test GAMES " before the game also plays every plan or set of cards out up to that many times (a few seconds) and ranks by that.
// "plain " before the game leaves out the search: the page then already knows the plan.
// The line "deal SEED" returns a shuffled game, "cards" the card list.
struct Advisor {
    const Net* net;
    Options o;
    int tests = 0;  // games to play out per plan or set of cards
    bool plain = false;  // no search
    static constexpr int kPositions = 3000000, kPositionsPerSet = 200000;  // full search up to so many, then a wide beam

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
    // Which option of a card that has several; a choice of target is already in the move's name.
    static std::string taken(const Deal& d, int move) {
        move = without_space(move);
        if (move < kPlay || move >= kSell) return "";
        static const char* names[] = {"M€", "steel", "titanium", "plant", "energy", "heat"};
        std::string out;
        auto add = [&](const std::string& text) { out += (out.empty() ? "" : ", ") + text; };
        auto amounts = [&](const std::array<int, kResources>& of, const std::string& before, const std::string& after) {
            for (int r = 0; r < kResources; ++r) if (of[r]) add(before + std::to_string(of[r]) + " " + names[r] + after);
        };
        if (move < kUse) {
            const int id = (move - kPlay) % kMaxCards, option = move >= kPlayAlt;
            const Card& c = cards()[id];
            const std::string name = c.name;
            if (!option && (name == "Imported Hydrogen" || name == "Large Convoy" || name == "Local Heat Trapping")) return "take the plants";
            if (option && copies(id)) return "";  // Robotic Workforce, in the move's name
            if (c.alternatives.size() > 1) amounts(c.alternatives[option], "+", " production");
            if (c.other_stock != std::array<int, kResources>{}) amounts(option ? c.other_stock : c.stock, "take ", "");
            if (c.special == Special::Insulation) {
                const int n = option ? (d.g.s.heat_prod + 1) / 2 : d.g.s.heat_prod;
                add("turn " + std::to_string(n) + " heat production into M€ production");
            }
            // Viral Enhancers gives a plant or a resource on the card itself: the engine's choice, seen by leaving it out.
            static const int viral = [] { int i = 0; while (std::string(cards()[i].name) != "Viral Enhancers") ++i; return i; }();
            const int life = c.tags[Plant] + c.tags[Microbe] + c.tags[Animal];
            if (life && d.phase == Phase::Act && d.g.played[viral] && deal_legal(d, move)) {
                Deal with = d, without = d;
                without.g.played.reset(viral);
                deal_play(with, move), deal_play(without, move);
                const int on_card = with.g.counter[id] - without.g.counter[id];
                add("Viral Enhancers: " + (on_card ? std::to_string(on_card) + " on this card" : std::to_string(life) + (life > 1 ? " plants" : " plant")));
            }
            return out;
        }
        const Card& c = cards()[(move - kUse) / 2];
        if (c.actions.size() < 2) return "";
        const CardAction& a = c.actions[(move - kUse) % 2];
        const char* resource = c.tags[Animal] ? " animal" : c.tags[Microbe] ? " microbe" : " resource";
        amounts(a.spend, "spend ", "");
        if (a.need_counter) add("remove " + std::to_string(a.need_counter) + resource + (a.need_counter > 1 ? "s" : ""));
        amounts(a.stock, "take ", "");
        if (a.add_counter) add("add " + std::to_string(a.add_counter) + resource);
        if (a.oxygen) add("oxygen +" + std::to_string(a.oxygen));
        if (a.temperature) add("temperature +" + std::to_string(a.temperature) + " step");
        if (a.tr) add("TR +" + std::to_string(a.tr));
        return out;
    }
    // What to pay with, where it is not simply M€.
    static std::string paid(const Deal& d, int move) {
        const Payment p = deal_payment(d, move);
        if (!p.metal && !p.heat) return "";
        std::string out;
        auto add = [&](int n, const char* what) { if (n) out += (out.empty() ? "pay " : " + ") + std::to_string(n) + " " + what; };
        add(p.titanium, "titanium"), add(p.steel, "steel"), add(p.money, "M€"), add(p.heat, "heat");
        return out;
    }
    // Moves possible from d, or with `in_turn` one after the other.
    static std::string moves_json(const std::vector<int>& v, Deal d, bool in_turn) {
        return list(v, [&](int m) {
            const std::string pay = paid(d, m), option = taken(d, m), note = option + (pay.empty() || option.empty() ? "" : "; ") + pay;
            if (in_turn) deal_play(d, m);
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

    // Certain wins found so far, by the game up to there (see key_of()): the moves that win whatever comes up, and
    // Lock::own of them. The page asks anew after each step, and a new search might miss what was already proved.
    struct Proof { std::vector<int> moves; CardSet own; };
    mutable std::unordered_map<std::string, Proof> proofs = {};
    static std::string key_of(const std::string& kind, const std::string& name, std::vector<int> v) {
        if (kind == "take") std::sort(v.begin(), v.end());
        std::string out = ";" + kind + " " + name;
        for (int x : v) out += " " + std::to_string(x);
        return out;
    }
    void remember(std::string key, Deal at, const Player::Plan& plan) const {
        if (!plan.locked || plan.lock.empty()) return;
        if (proofs.size() > 20000) proofs.clear();
        const CardSet unsold = plan.end.hand & ~plan.own;  // the proof counts on their money
        for (size_t i = 0;; ++i) {
            Proof proof{{plan.moves.begin() + i, plan.moves.end()}, i < plan.moves.size() ? at.hand & ~unsold : plan.own};
            proof.moves.insert(proof.moves.end(), plan.lock.begin(), plan.lock.end());
            proofs[key] = std::move(proof);
            if (i == plan.moves.size()) return;
            deal_play(at, plan.moves[i]);
            key += key_of("move", "", {plan.moves[i]});
        }
    }
    // The proof from d on, if it still holds there; empty if not.
    static std::vector<int> carry(const Deal& d, Proof proof) {
        std::erase_if(proof.moves, [&](int m) { return is_sale(m) && !d.hand[m - kSell]; });  // sold already
        return Lock::adapt(d, proof.moves, proof.own);
    }

    // Heat to temperature and plants to greenery side by side, heat first, wherever the plan ends in the same position
    // (user's flag: they were shown interleaved though the order means nothing). It does when the step to 0 C places an
    // ocean that pays the greenery, or the oxygen at 8% takes the last step of temperature: those plans stay as they are.
    static void group_steps(const Deal& d, std::vector<int>& moves) {
        auto rank = [](int m) {  // 0: heat, 1: plants, 2: anything else
            if (m < 0 || is_sale(m)) return 2;
            const int plain = without_space(m) - kStandard;
            return plain == static_cast<int>(Action::ConvertHeat) ? 0 : plain == static_cast<int>(Action::ConvertPlants) ? 1 : 2;
        };
        auto run = [&](const std::vector<int>& path, uint64_t& end) {
            Deal at = d;
            for (int m : path) {
                if (!deal_legal(at, m)) return false;
                deal_play(at, m);
            }
            end = Player::hash(at);
            return true;
        };
        uint64_t same, now;
        if (!run(moves, same)) return;
        size_t first = 0;
        while (first < moves.size() && rank(moves[first]) == 2) ++first;
        for (size_t i = first + 1; i < moves.size(); ++i) {
            const int move = moves[i], mine = rank(move);
            if (mine == 2) continue;
            for (size_t to = first; to < i; ++to) {
                // Behind a step of the same or an earlier kind, or in front of the first greenery.
                const bool after = to > first && rank(moves[to - 1]) <= mine, before = rank(moves[to]) > mine;
                if (!before || (to > first && !after)) continue;
                std::vector<int> path = moves;
                path.erase(path.begin() + i);
                path.insert(path.begin() + to, move);
                if (!run(path, now) || now != same) continue;
                moves = std::move(path);
                break;
            }
        }
    }

    // Each sale right before the move that needs its money, as long as the plan ends in the same position (user's
    // rule: a card may still be wanted). Dead cards are sold at once.
    static void sell_late(const Deal& d, std::vector<int>& moves) {
        auto run = [&](const std::vector<int>& path, Deal& at) {
            at = d;
            for (int m : path) {
                if (!deal_legal(at, m)) return false;
                deal_play(at, m);
            }
            return true;
        };
        Deal end, at;
        if (std::none_of(moves.begin(), moves.end(), is_sale) || !run(moves, end)) return;
        const uint64_t same = Player::hash(end);
        for (size_t i = moves.size(); i-- > 0;) {
            const int sale = moves[i];
            if (!is_sale(sale)) continue;
            run({moves.begin(), moves.begin() + i}, at);
            if (at.phase != Phase::Act || Player::dead(at, sale - kSell)) continue;
            for (size_t to = moves.size() - 1; to > i; --to) {
                std::vector<int> path = moves;
                path.erase(path.begin() + i);
                path.insert(path.begin() + to, sale);
                if (!run(path, at) || Player::hash(at) != same) continue;
                moves = std::move(path);
                break;
            }
        }
    }

    // `known`: moves that win from d on whatever comes up, if there are any.
    std::vector<Player::Plan> search(const Deal& d, int limit, const std::vector<int>& known = {}) const {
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
        if (o.hold)
            for (Player::Plan& plan : plans) {
                if (!(Player::delay_idle(d, plan.moves) | Player::keep_unsold(d, plan.moves) | Player::plant_before_end(d, plan.moves, true))) continue;
                plan.end = d;
                for (int m : plan.moves) deal_play(plan.end, m);
            }
        for (Player::Plan& plan : plans) group_steps(d, plan.moves), sell_late(d, plan.moves);
        for (size_t i = 1; i < plans.size();) {  // the same once the sales are gone or late
            const bool twice = std::any_of(plans.begin(), plans.begin() + i, [&](const Player::Plan& p) { return p.moves == plans[i].moves; });
            if (twice) plans.erase(plans.begin() + i);
            else ++i;
        }
        // Plans after which a win is certain come first (src/solo/lock.hpp); if none is found but there is one from
        // here, its own moves are added.
        auto certain = [](Player::Plan& plan) {
            Deal at = plan.end;
            if (at.phase == Phase::Over) return at.terraformed();
            Lock::settle_blank(at);
            Lock finder;
            if (!finder.find(at, kLock)) return false;
            plan.lock = finder.moves, plan.own = finder.own;
            return true;
        };
        bool any = false;
        for (Player::Plan& plan : plans) any |= plan.locked = certain(plan);
        if (Lock finder; !any && (finder.find(d, kLock) || !known.empty())) {
            const std::vector<int> proof = finder.moves.empty() ? known : finder.moves;
            Player::Plan plan{{}, 0, d};
            for (int m : proof) {
                if (plan.end.phase != Phase::Act && plan.end.phase != Phase::Discard) break;
                deal_play(plan.end, m), plan.moves.push_back(m);
            }
            plan.lock.assign(proof.begin() + plan.moves.size(), proof.end()), plan.own = plan.end.hand;
            if (std::vector<int> less = plan.moves; Player::keep_unsold(d, less)) {
                Deal end = d;
                for (int m : less) deal_play(end, m);
                Deal at = end;
                Lock::settle_blank(at);
                if (at.phase == Phase::Over ? at.terraformed() : !Lock::adapt(at, plan.lock, plan.own).empty()) plan.moves = less, plan.end = end;
            }
            plan.value = p.value(plan.end), plan.locked = true;
            plans.push_back(std::move(plan));
        }
        std::stable_partition(plans.begin(), plans.end(), [](const Player::Plan& plan) { return plan.locked; });
        return plans;
    }
    static constexpr int kLock = 40;

    // Results when the engine plays on from each position, on the same shuffles of the cards not seen
    // yet for all, so that plans compare fairly. The net's own guess can be far off. Stops at `tests`
    // shuffles or after kSeconds, but not before kLeast.
    struct Test {
        double win = 0, missing = 0, vp = 0;  // vp: when won
        int games = 0;
        // Points if won, else 0 (the user's goal); the steps only separate plans that never win.
        double owed = 0;  // Options::proof, for a plan that waits with a conversion
        double score() const { return win * vp - 0.01 * missing - owed; }
    };
    static constexpr double kSeconds = 4;
    static constexpr int kLeast = 20;
    // Each plan's certain win is known to the play-outs too: they would not always find it again.
    std::vector<Test> test(const std::vector<const Player::Plan*>& from, double seconds = kSeconds, int least = kLeast) const {
        const int n = static_cast<int>(from.size());
        std::vector<Result> results(static_cast<size_t>(n) * tests);
        std::atomic<int> started{0};
        Options with = o;
        with.width = 20, with.full = 1, with.buy = 0, with.spots = 1, with.lock = 10;  // quick play, as in training but for the purchases
        const auto stop = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
        parallel(o.threads, o.threads, [&](int) {
            // Jobs are handed out in order and always finished, so every shuffle but the last is complete.
            while (started < least * n || std::chrono::steady_clock::now() < stop) {
                const int job = started++;
                if (job >= n * tests) return;
                const Player::Plan& plan = *from[job % n];
                const Deal& at = plan.end;
                const int i = job / n;
                std::mt19937_64 rng(i + 1);
                std::vector<uint8_t> rest;
                for (int c = 0; c < kMaxCards; ++c) if (!at.seen[c]) rest.push_back(static_cast<uint8_t>(c));
                std::shuffle(rest.begin(), rest.end(), rng);
                std::array<uint8_t, kMaxCards> deck{};
                for (size_t k = 0; k < rest.size() && at.top + k < deck.size(); ++k) deck[at.top + k] = rest[k];
                Player p(net, with, i + 1);
                if (!plan.lock.empty()) p.held = plan.lock, p.held_hand = plan.own, p.ever_held = true;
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
    std::string choices(const Deal& d, double& top, const std::string& key = "", const Proof& held = {}) const {
        const std::vector<int> cards_ = ids(d.offer);
        const int n = static_cast<int>(cards_.size()), most = most_choices(d);
        struct Choice { CardSet take; double value; Deal after; Test test; std::vector<int> then; bool locked = false; std::vector<Player::Plan> plans; };
        std::vector<Choice> all;
        Player p(net, o, 1);
        for (unsigned bits = 0; bits < 1u << n; ++bits) {
            if (std::popcount(bits) > most || (!d.price && std::popcount(bits) < most)) continue;
            Choice c{{}, 0, d, {}, {}, false, {}};
            for (int i = 0; i < n; ++i) if (bits >> i & 1) c.take.set(cards_[i]);
            if (Player::pointless(d, c.take)) continue;
            choose(c.after, c.take);
            c.value = p.value(c.after);
            all.push_back(c);
        }
        const auto better = [](const Choice& a, const Choice& b) { return a.locked != b.locked ? a.locked : a.value > b.value; };
        const size_t few = std::min<size_t>(all.size(), 16);  // every set of four cards
        std::partial_sort(all.begin(), all.begin() + few, all.end(), better);
        all.resize(few);
        parallel(static_cast<int>(all.size()), o.threads, [&](int k) {
            Choice& c = all[k];
            if (c.after.phase == Phase::Act) {
                auto plans = search(c.after, kPositionsPerSet, carry(c.after, held));
                c.value = plans[0].value, c.after = plans[0].end, c.then = plans[0].moves, c.locked = plans[0].locked, c.plans = std::move(plans);
                if (d.price && Player::sells_any(c.then, c.take)) c.value = -100, c.locked = false;  // the smaller set is better
            }
        });
        std::sort(all.begin(), all.end(), better);
        while (all.size() > 1 && all.back().value == -100) all.pop_back();
        if (all.size() > 8) all.resize(8);
        if (tests) {
            if (d.generation() == 1 && all.size() > 4) all.resize(4);  // two corporations, whole games
            // The net's favourite plan after a set can be a bad one, so the best few of each set are played out (the user's
            // flag about Fish): all of them a little, then the best of all sets more.
            struct Entry { size_t set; const Player::Plan* plan; Test test; };
            std::vector<Entry> tried;
            std::vector<Player::Plan> bare;
            bare.reserve(all.size());
            for (size_t k = 0; k < all.size(); ++k) {
                size_t n = 0;
                for (const Player::Plan& plan : all[k].plans)
                    if (n < (d.generation() == 1 ? 2 : 3) && plan.locked == all[k].locked && !(d.price && Player::sells_any(plan.moves, all[k].take))) tried.push_back({k, &plan, {}}), ++n;
                if (!n) bare.push_back({all[k].then, 0, all[k].after}), tried.push_back({k, &bare.back(), {}});
            }
            auto play = [&](size_t n, double seconds, int least) {
                std::vector<const Player::Plan*> from;
                for (size_t i = 0; i < n; ++i) from.push_back(tried[i].plan);
                const std::vector<Test> results = test(from, seconds, least);
                for (size_t i = 0; i < n; ++i) tried[i].test = results[i], tried[i].test.owed = tried[i].plan->waits ? o.proof : 0;
                std::stable_sort(tried.begin(), tried.begin() + n, [](const Entry& x, const Entry& y) {
                    return x.plan->locked != y.plan->locked ? x.plan->locked : x.test.score() > y.test.score();
                });
            };
            play(tried.size(), 3, 8);
            if (tried.size() > 6) play(6, kSeconds, kLeast);
            std::vector<Choice> sorted;  // by the best plan of each; those played out more come first
            std::vector<bool> done(all.size());
            for (const Entry& e : tried) {
                if (done[e.set]) continue;
                done[e.set] = true;
                Choice c = all[e.set];
                c.then = e.plan->moves, c.after = e.plan->end, c.test = e.test, c.value = e.test.score(), c.locked = e.plan->locked;
                sorted.push_back(std::move(c));
            }
            all = std::move(sorted);
            // What to do after the best purchase is shown without another search, so its plans are compared here too.
            if (Choice& c = all[0]; d.generation() > 1 && c.plans.size() > 3) {
                std::vector<const Player::Plan*> ends;
                for (const Player::Plan& p : c.plans) ends.push_back(&p);
                std::vector<Test> played = test(ends);
                for (size_t k = 0; k < played.size(); ++k) played[k].owed = c.plans[k].waits ? o.proof : 0;
                size_t best = 0;
                for (size_t k = 1; k < played.size(); ++k)
                    if (c.plans[k].locked == c.plans[best].locked && !(d.price && Player::sells_any(c.plans[k].moves, c.take)) && played[k].score() > played[best].score()) best = k;
                c.then = c.plans[best].moves, c.after = c.plans[best].end, c.test = played[best], c.value = played[best].score(), c.locked = c.plans[best].locked;
            }
        }
        for (const Choice& c : all) {
            Deal bought = d;
            choose(bought, c.take);
            for (const Player::Plan& plan : c.plans) remember(key + key_of("take", "", ids(c.take)), bought, plan);
        }
        top = all[0].value;
        return list(all, [&](const Choice& c) {
            Deal bought = d;
            choose(bought, c.take);
            return "{\"take\":" + numbers(ids(c.take)) + ",\"moves\":" + moves_json(c.then, bought, true) + "," + outlook(c.after) + tested(c.test) + (c.locked ? ",\"locked\":true}" : "}");
        });
    }

    static std::vector<int> numbers_of(const std::array<int, 2>& corps, const std::array<int, 4>& neutral, const std::vector<int>& first) {
        std::vector<int> v(corps.begin(), corps.end());
        v.insert(v.end(), neutral.begin(), neutral.end()), v.insert(v.end(), first.begin(), first.end());
        return v;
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
        Mask raised = 0, warmed = 0;  // greeneries that raised the oxygen, and with it (8%) the temperature
        CardSet events_played;
        std::string key;
        Proof held;
        auto shift = [](int16_t& x, int by) { x = static_cast<int16_t>(std::max(0, x + by)); };
        auto more_cards = [&](int by) {  // the card bonus of a space, as long as the cards are not turned up
            if (!by || d.phase == Phase::Over) return;
            d.draw = static_cast<uint8_t>(std::max(0, d.draw + by));
            if (d.draw || d.look || d.search) d.phase = Phase::Reveal;
            else if (d.phase == Phase::Reveal) d.phase = d.offer.any() ? Phase::Choose : Phase::Act;
        };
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
            if (key.empty()) key = key_of("setup", "", numbers_of(corps, neutral, first));
            if (kind == "begin") {
                if (v.empty() || (v[0] != corps[0] && v[0] != corps[1])) return fail("choose one of the two corporations");
                d = start(v[0]);
                begun = true;
                key += key_of("begin", "", {v[0]});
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
                if (v.size() != 1 || !deal_legal(d, v[0])) return fail("that move is not possible");
                const State before = s;
                const CardSet held = d.hand;
                const int events_before = d.g.events;
                deal_play(d, v[0]);
                const Mask grown = s.greeneries & ~before.greeneries;
                if (s.oxygen > before.oxygen) raised |= grown;
                if (s.oxygen >= 8 && before.oxygen < 8 && s.temp > before.temp) warmed |= grown;
                if (d.g.events > events_before) events_played |= held & ~d.hand;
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
                shift(s.plants, b.plants - a.plants), shift(s.steel, b.steel - a.steel), shift(s.titanium, b.titanium - a.titanium);
                shift(s.money, 2 * (std::popcount(b.neighbours & s.ocean_tiles) - std::popcount(a.neighbours & s.ocean_tiles)));
                if (s.corp == Corp::MiningGuild) shift(s.steel_prod, bool(b.steel || b.titanium) - bool(a.steel || a.titanium));
                *layer |= to;
                for (Mask* of : {&raised, &warmed}) if (*of & from) *of = (*of & ~from) | to;
                if (d.capital == v[0]) d.capital = static_cast<int8_t>(v[1]);
                if (d.commercial == v[0]) d.commercial = static_cast<int8_t>(v[1]);
                more_cards(b.cards - a.cards);
            } else if (kind == "untile") {
                // As if it had not been placed: its space's bonus, the M€ for oceans beside it, the step of an ocean or
                // greenery. What cards gave for it (animals, production) is for the user to correct.
                if (v.size() != 1 || v[0] < 0 || v[0] >= kSpaces) return fail("untile needs a space");
                const Mask from = bit(v[0]);
                const Space& a = board()[v[0]];
                if (s.ocean_tiles & from) --s.oceans, --s.tr;
                else if (s.greeneries & from) {
                    if (raised & from && s.oxygen) --s.oxygen, --s.tr;
                    if (warmed & from && s.temp) --s.temp, --s.tr;
                }
                else if (s.cities & from) { if (s.corp == Corp::TharsisRepublic) --s.money_prod, shift(s.money, -3); }
                else if (!(s.special_tiles & from)) return fail("no tile of yours there");
                for (Mask* layer : {&s.ocean_tiles, &s.greeneries, &s.cities, &s.special_tiles}) *layer &= ~from;
                raised &= ~from, warmed &= ~from;
                shift(s.plants, -a.plants), shift(s.steel, -a.steel), shift(s.titanium, -a.titanium);
                shift(s.money, -2 * std::popcount(a.neighbours & s.ocean_tiles));
                if (s.corp == Corp::MiningGuild && (a.steel || a.titanium)) shift(s.steel_prod, -1);
                if (d.capital == v[0]) d.capital = -1;
                if (d.commercial == v[0]) d.commercial = -1;
                more_cards(-a.cards);
            } else if (kind == "count") {
                if (v.size() != 2 || v[0] < 0 || v[0] >= kMaxCards || !d.g.played[v[0]] || v[1] < 0 || v[1] > 99) return fail("count needs a card in play and a number");
                d.g.counter[v[0]] = static_cast<uint8_t>(v[1]);
            } else if (kind == "hold" || kind == "drop") {
                if (v.size() != 1 || v[0] < 0 || v[0] >= kMaxCards) return fail("which card?");
                if (const Card& c = cards()[v[0]]; kind == "hold" && (d.g.played[v[0]] || events_played[v[0]])) {
                    if (d.g.played[v[0]]) for (int t = 0; t < kTags; ++t) d.g.tags[t] = static_cast<uint8_t>(std::max(0, d.g.tags[t] - c.tags[t]));
                    else --d.g.events;
                    d.g.card_vp -= c.vp;
                    d.g.played.reset(v[0]), d.g.acted.reset(v[0]), events_played.reset(v[0]);
                    d.g.counter[v[0]] = 0;
                    if (c.special == Special::MiningRights || c.special == Special::MiningArea) d.g.mined[c.special == Special::MiningArea] = 0;
                    if (c.special == Special::IndenturedWorkers) d.g.indentured = false;
                    if (c.special == Special::SpecialDesign) d.g.special_design = false;
                    if (std::string(c.name) == "Capital") d.capital = -1;
                    if (std::string(c.name) == "Commercial District") d.commercial = -1;
                }
                d.hand.set(v[0], kind == "hold");
                d.seen.set(v[0]);
                refresh();
            } else {
                return fail("unknown event " + kind);
            }
            key += key_of(kind, name, v);
            if (const auto it = proofs.find(key); it != proofs.end()) held = it->second;
            else if (kind == "move" && !held.moves.empty() && held.moves.front() == v[0]) held.moves.erase(held.moves.begin());
        }
        if (!set_up) return "{\"phase\":\"empty\"}";
        if (!begun) {
            std::string out = "{\"phase\":\"corporation\",\"offer\":" + numbers(first) + ",\"corps\":[";
            for (int i = 0; i < 2; ++i) {
                const Deal deal = start(corps[i]);
                double top = 0;
                const std::string sets = choices(deal, top, key_of("setup", "", numbers_of(corps, neutral, first)) + key_of("begin", "", {corps[i]}));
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
        field("points", d.phase == Phase::Over ? best_last_greeneries(d).first : deal_vp(d)), field("won", d.terraformed());
        out += ",\"tags\":" + list(d.g.tags, [](uint8_t t) { return std::to_string(t); });
        out += ",\"hand\":" + numbers(ids(d.hand)) + ",\"offer\":" + numbers(ids(d.offer)) + ",\"played\":" + numbers(ids(d.g.played)) + ",\"seen\":" + numbers(ids(d.seen));
        out += ",\"counters\":{";
        bool any = false;
        for (int id : ids(d.g.played)) if (d.g.counter[id]) out += (any ? ",\"" : "\"") + std::to_string(id) + "\":" + std::to_string(d.g.counter[id]), any = true;
        out += "},\"acted\":" + numbers(ids(d.g.acted));
        out += ",\"ocean_tiles\":" + spaces(s.ocean_tiles) + ",\"greeneries\":" + spaces(s.greeneries) + ",\"cities\":" + spaces(s.cities) +
               ",\"special\":" + spaces(s.special_tiles) + ",\"neutral_cities\":" + spaces(s.neutral_cities) + ",\"neutral_greeneries\":" + spaces(s.neutral_greeneries);
        if (d.phase == Phase::Over) out += ",\"last\":" + spaces(best_last_greeneries(d).second);
        if (d.phase == Phase::Choose && !plain) {
            double top;
            field("most", most_choices(d));
            out += ",\"choices\":" + choices(d, top, key, held);
        } else {
            out += "," + outlook(d);
        }
        if (d.phase == Phase::Act || d.phase == Phase::Discard) {
            std::vector<int> legal;
            deal_moves(d, legal);
            out += ",\"legal\":" + moves_json(legal, d, false);
            // For moves that place a tile: the spaces it may go to, each with the move that puts it there.
            out += ",\"places\":{";
            bool first_place = true;
            for (int m : legal) {
                int engines = -1;
                const Mask allowed = deal_spaces(d, m, &engines);
                if (std::popcount(allowed) < 2) continue;
                out += std::string(first_place ? "" : ",") + "\"" + std::to_string(m) + "\":{\"usual\":" + std::to_string(engines) + ",\"at\":{";
                first_place = false;
                bool first_space = true;
                for (Mask at = allowed; at; at &= at - 1) {
                    const int i = std::countr_zero(at);
                    out += std::string(first_space ? "" : ",") + "\"" + std::to_string(i) + "\":" + std::to_string(with_space(m, i));
                    first_space = false;
                }
                out += "}}";
            }
            out += "}";
            std::vector<std::pair<Test, Player::Plan>> plans;
            if (!plain) for (const Player::Plan& p : search(d, kPositions, carry(d, held))) plans.push_back({Test{}, p}), remember(key, d, p);
            if (tests && !plain) {
                std::vector<const Player::Plan*> from;
                for (const auto& p : plans) from.push_back(&p.second);
                const std::vector<Test> results = test(from);
                for (size_t k = 0; k < plans.size(); ++k) plans[k].first = results[k], plans[k].first.owed = plans[k].second.waits ? o.proof : 0;
            }
            if (tests) std::stable_sort(plans.begin(), plans.end(), [](const auto& a, const auto& b) { return a.second.locked != b.second.locked ? a.second.locked : a.first.score() > b.first.score(); });
            out += ",\"plans\":" + list(plans, [&](const auto& p) {
                return "{\"moves\":" + moves_json(p.second.moves, d, true) + "," + outlook(p.second.end) + tested(p.first) + (p.second.locked ? ",\"locked\":true}" : "}");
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
        advisor.plain = line.rfind("plain ", 0) == 0;
        if (advisor.plain) line.erase(0, 6);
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
