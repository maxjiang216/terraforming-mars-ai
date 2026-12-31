// Part of src/solo/solo.cpp (included inside its namespace, after Player).
// How many points better placed tiles would have given in finished games, everything else equal (user's idea): the same cards,
// moves and order, only other spaces, chosen knowing the whole game. No player can reach that; it is an upper limit for
// "where", as far as the search below finds it, and says nothing about "when".
//
// Strict where the change would reach further: every move must stay possible, no card that was drawn may be lost, and a card
// gained counts as the 1 M€ it sells for. Only plants are free: a conversion that lacks plants waits until there are enough,
// and one that becomes possible is made at the end of the generation. M€ left over count for nothing but ties.
struct Hindsight {
    struct Event { enum Kind : uint8_t { Reveal, Take, Move } kind; int move = 0; CardSet take; int draw = 0, top = 0; bool ripe = false; std::vector<int8_t> spots; };
    struct At { Deal d; std::vector<int> waiting; };  // before an event; conversions that still lack plants
    static constexpr int kConvert = kStandard + static_cast<int>(Action::ConvertPlants);

    Setup setup;
    Corp corp{};
    std::vector<Event> events;
    std::vector<At> before;  // each event, for the spaces in `events`
    Deal end;
    long replays = 0;

    static bool can_grow(const Deal& d) { return d.phase == Phase::Act && deal_legal(d, kConvert); }

    // Plays with the tiles of an event on the given spaces (-1: the engine's); false if one is not free.
    template <class F>
    static bool with_spots(const std::vector<int8_t>& spots, std::vector<int8_t>* used, F play) {
        placing = {.active = true};
        placing.script = &spots, placing.log = used;
        play();
        const bool ok = !placing.missed;
        placing = {};
        return ok;
    }
    static void settle(Deal& d) {
        d.phase = d.look || d.search || d.draw ? Phase::Reveal : d.offer.any() ? Phase::Choose : d.university && d.hand.any() ? Phase::Discard : Phase::Act;
        if (d.phase == Phase::Act) d.university = 0;
    }

    // Replays from event `from`. `spots` stands in for the events' own; `keep` stores the positions on the way.
    bool replay(const std::vector<std::vector<int8_t>>& spots, size_t from, Deal& d, std::vector<At>* keep) {
        ++replays;
        d = before[from].d;
        std::vector<int> waiting = before[from].waiting;
        static const std::vector<int8_t> none;
        for (size_t e = from; e < events.size(); ++e) {
            if (keep) (*keep)[e] = {d, waiting};
            const Event& ev = events[e];
            if (ev.kind != Event::Reveal && d.draw) {  // a card the real game did not get here
                d.g.s.money += d.draw, d.draw = 0;
                settle(d);
            }
            if (ev.kind == Event::Reveal) {
                if (d.draw < ev.draw) return false;
                d.g.s.money += d.draw - ev.draw;
                d.draw = ev.draw, d.top = ev.top;
                reveal(d, setup.deck);
            } else if (ev.kind == Event::Take) {
                if (d.phase != Phase::Choose || static_cast<int>(ev.take.count()) > most_choices(d)) return false;
                if (!with_spots(spots[e], nullptr, [&] { choose(d, ev.take); })) return false;
            } else {
                const int m = ev.move;
                while (!waiting.empty() && can_grow(d)) {
                    if (!with_spots(spots[waiting.front()], nullptr, [&] { deal_play(d, kConvert); })) return false;
                    waiting.erase(waiting.begin());
                }
                if (m == kConvert && !can_grow(d)) {
                    if (d.phase != Phase::Act) return false;
                    waiting.push_back(static_cast<int>(e));
                    continue;
                }
                if (m == kPass && d.phase == Phase::Act && !ev.ripe)
                    while (can_grow(d)) if (!with_spots(none, nullptr, [&] { deal_play(d, kConvert); })) return false;
                if (d.draw) d.g.s.money += d.draw, d.draw = 0, settle(d);
                if (!deal_legal(d, m)) return false;
                if (!with_spots(spots[e], nullptr, [&] { deal_play(d, m); })) return false;
            }
        }
        return d.phase == Phase::Over && d.terraformed();
    }
    int loan = 0;  // --loan: M€ lent at the start, so that a small shortage does not rule a change out; what is missing at the end costs a point per 10
    long worth(const Deal& d) const { const int left = d.g.s.money - loan; return 1000L * deal_vp(d) + (left < 0 ? 100L * left : std::min(left, 999)); }

    // Plays a game and notes it down. False if it was lost.
    bool record(const Net* net, const Options& o, uint64_t seed) {
        setup = shuffle_setup(seed), events.clear();
        Player p(net, o, seed);
        std::vector<Event> moves;
        p.acts = [&](const CardSet* take, int m) { moves.push_back({take ? Event::Take : Event::Move, m, take ? *take : CardSet{}, 0, 0, false, {}}); };
        const Deal real = p.play_out(seed, [](const Deal&) {}, [](const Deal&, const std::string&) {});
        if (!real.terraformed()) return false;
        corp = real.g.s.corp;
        Deal d = new_deal(setup, corp);
        before.clear();
        for (Event& ev : moves) {
            while (d.phase == Phase::Reveal) {
                events.push_back({Event::Reveal, 0, {}, d.draw, d.top, false, {}}), before.push_back({d, {}});
                reveal(d, setup.deck);
            }
            before.push_back({d, {}});
            std::vector<int8_t> first;
            if (ev.kind == Event::Move && space_of(ev.move) >= 0) first.push_back(static_cast<int8_t>(space_of(ev.move)));
            ev.move = without_space(ev.move);
            ev.ripe = can_grow(d);
            with_spots(first, &ev.spots, [&] { ev.kind == Event::Take ? choose(d, ev.take) : deal_play(d, ev.move); });
            events.push_back(ev);
        }
        end = d;
        return d.phase == Phase::Over && worth(d) == worth(real) && Player::hash(d) == Player::hash(real);
    }

    struct Slot { int event, tile; };
    std::vector<Slot> slots() const {
        std::vector<Slot> out;
        for (size_t e = 0; e < events.size(); ++e) for (size_t t = 0; t < events[e].spots.size(); ++t) out.push_back({static_cast<int>(e), static_cast<int>(t)});
        return out;
    }
    // Best other space for one tile; a tile that stands there now takes this one's place.
    long best_for(const std::vector<Slot>& all, size_t k, std::vector<std::vector<int8_t>>& spots, long least, std::vector<std::vector<int8_t>>& found) {
        const int8_t old = spots[all[k].event][all[k].tile];
        Deal d;
        for (int8_t to = 0; to < kSpaces; ++to) {
            if (to == old || board()[to].ocean_area != board()[old].ocean_area) continue;
            auto next = spots;
            int from = all[k].event;
            for (const Slot& s : all) if (next[s.event][s.tile] == to) next[s.event][s.tile] = old, from = std::min(from, s.event);
            next[all[k].event][all[k].tile] = to;
            if (!replay(next, from, d, nullptr)) continue;
            if (const long w = worth(d); w > least) least = w, found = std::move(next);
        }
        return least;
    }
    // One tile at a time until nothing helps; then `kicks` times again after two random changes.
    Deal improve(std::mt19937& rng, int kicks) {
        const std::vector<Slot> all = slots();
        std::vector<std::vector<int8_t>> spots;
        for (const Event& e : events) spots.push_back(e.spots);
        const std::vector<At> start = before;
        Deal d, best = end;
        long top = worth(end);
        auto best_spots = spots;
        for (int kick = 0; kick <= kicks && !all.empty(); ++kick) {
            long now = top;
            spots = best_spots;
            if (kick) {
                for (int i = 0; i < 2; ++i) {
                    auto next = spots;
                    const Slot &a = all[rng() % all.size()], &b = all[rng() % all.size()];
                    std::swap(next[a.event][a.tile], next[b.event][b.tile]);
                    const Slot& c = all[rng() % all.size()];
                    next[c.event][c.tile] = static_cast<int8_t>(rng() % kSpaces);
                    before = start;
                    if (replay(next, 0, d, nullptr)) spots = next;
                }
            }
            before = start;
            std::vector<At> path(events.size());
            if (!replay(spots, 0, d, &path)) continue;
            before = path, now = worth(d);
            for (bool better = true; better;) {
                better = false;
                for (size_t k = 0; k < all.size(); ++k) {
                    std::vector<std::vector<int8_t>> found;
                    const long w = best_for(all, k, spots, now, found);
                    if (w <= now) continue;
                    spots = found, now = w, better = true;
                    replay(spots, 0, d, &path);
                    before = path;
                }
            }
            replay(spots, 0, d, nullptr);
            if (now > top) top = now, best = d, best_spots = spots;
        }
        before = start;
        return best;
    }
};

int hindsight(const Net* net, const Options& o) {
    auto deal_vp_of = [](long w) { return w / 1000.0; };
    std::ofstream out(o.out);
    std::mutex lock;
    std::atomic<int> won{0}, broken{0};
    std::atomic<long> replays{0};
    parallel(o.games, o.threads, [&](int i) {
        Hindsight h;
        const uint64_t seed = o.seed + i;
        if (!h.record(net, o, seed)) { if (!h.events.empty()) ++broken; return; }
        ++won;
        Deal same;
        std::vector<std::vector<int8_t>> spots;
        for (const auto& e : h.events) spots.push_back(e.spots);
        const bool ok = h.replay(spots, 0, same, nullptr) && Player::hash(same) == Player::hash(h.end);  // the game itself
        if (!ok) { ++broken; return; }
        const int money = h.end.g.s.money;
        if (o.loan) {
            h.loan = o.loan;
            for (auto& at : h.before) at.d.g.s.money += o.loan;
            std::vector<Hindsight::At> path(h.events.size());
            if (!h.replay(spots, 0, same, &path)) { ++broken; return; }
            h.before = path, h.end = same;
        }
        std::ostringstream text;
        const State& a = h.end.g.s;
        const auto all = h.slots();
        for (size_t k = 0; k < all.size(); ++k) {  // each tile alone
            std::vector<std::vector<int8_t>> found;
            const long base = h.worth(h.end), w = h.best_for(all, k, spots, base, found);
            const int at = spots[all[k].event][all[k].tile], to = found.empty() ? at : found[all[k].event][all[k].tile];
            const char* kind = a.ocean_tiles >> at & 1 ? "ocean" : a.greeneries >> at & 1 ? "greenery" : a.cities >> at & 1 ? "city" : "special";
            text << "T " << seed << ' ' << kind << ' ' << h.before[all[k].event].d.generation() << ' ' << deal_vp_of(w) - deal_vp_of(base) << ' ' << at << ' ' << to << '\n';
        }
        std::mt19937 rng(static_cast<unsigned>(seed));
        const Deal d = h.improve(rng, 0);
        const Deal best = o.limit > 0 && o.limit < 1000 ? h.improve(rng, o.limit) : d;
        const State& b = best.g.s;
        text << "G " << seed << ' ' << static_cast<int>(h.corp) << ' ' << all.size() << ' ' << deal_vp(h.end) << ' ' << deal_vp(d) << ' ' << deal_vp(best) << ' ' << money << ' ' << b.money - h.loan << ' '
             << std::popcount(a.greeneries) << ' ' << std::popcount(b.greeneries) << ' ' << int(a.tr) << ' ' << int(b.tr) << ' ' << a.plants << ' ' << b.plants << '\n';
        replays += h.replays;
        std::lock_guard<std::mutex> hold(lock);
        out << text.str() << std::flush;
    });
    std::printf("hindsight: %d games won, %d not reproduced, %ld replays\n", won.load(), broken.load(), replays.load());
    return 0;
}
