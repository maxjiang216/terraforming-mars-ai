// Locks (user's idea): positions from which a fixed plan terraforms Mars by the end of the last
// generation whatever cards come up. The plan uses the cards in hand and in play and the standard
// projects; new cards are never counted on (reveal_blank()). Included by solo.cpp.
//
// Finding a plan is a proof (follow() replays it on real decks); finding none proves nothing.

uint64_t position_hash(const Deal& d);  // Player::hash()

struct Lock {
    static constexpr int move_of(Action a) { return kStandard + static_cast<int>(a); }
    static int purse(const State& s) { return s.money + (s.corp == Corp::Helion ? s.heat : 0); }

    // Plays on with conversions and standard projects only, cheapest steps first, after selling the
    // hand. Returns the M€ still lacking at the end; 0 or less is a win. The moves go to `moves`.
    static int debt(const Deal& d, std::vector<int>* moves = nullptr) {
        State s = d.g.s;
        for (size_t i = d.hand._Find_first(); i < kMaxCards; i = d.hand._Find_next(i)) {
            ++s.money;
            if (moves) moves->push_back(kSell + static_cast<int>(i));
        }
        s.hand = 0;
        auto act = [&](Action a) {
            if (!apply(s, a)) return false;
            s.money += s.hand, s.hand = 0;  // drawn from a space
            if (moves) moves->push_back(move_of(a));
            return true;
        };
        for (;; ) {
            const int left = kLastGeneration - s.generation;  // productions still to come
            const int per = s.corp == Corp::Ecoline ? 7 : 8;
            auto grow = [&] { while (s.oxygen < kMaxOxygen && s.plants >= per && act(Action::ConvertPlants)) {} };
            auto warm = [&] { while (s.temp < kTempSteps && s.heat >= 8 && act(Action::ConvertHeat)) {} };
            grow(), warm();
            for (;;) {
                // Steps that production will still pay for are not bought.
                const int heat = left ? s.heat + s.energy + left * s.heat_prod + (left - 1) * s.energy_prod + (left ? s.energy_prod : 0) : s.heat;
                const int cold = kTempSteps - s.temp - heat / 8;
                const int thin = kMaxOxygen - s.oxygen - (s.plants + left * s.plant_prod) / per;
                if (s.oceans < kMaxOceans && purse(s) >= 18 && act(Action::Aquifer)) { grow(), warm(); continue; }
                if (cold > 0 && purse(s) >= 14 && act(Action::Asteroid)) { warm(); continue; }
                if (thin > 0 && purse(s) >= 23 && act(Action::Greenery)) { grow(), warm(); continue; }
                break;
            }
            if (s.terraformed()) return 0;
            if (!left) break;
            if (s.corp == Corp::Unmi && left > 3 && purse(s) >= 3) act(Action::UnmiRaiseTr);
            produce(s);
            s.money += s.hand, s.hand = 0;
            if (moves) moves->push_back(kPass);
        }
        const int back = s.corp == Corp::CrediCor ? 4 : 0;
        return std::max(1, 14 * (kTempSteps - s.temp) + 18 * (kMaxOceans - s.oceans) + (23 - back) * (kMaxOxygen - s.oxygen) - purse(s));
    }

    struct Step { int parent, move; };
    std::vector<Step> steps;
    std::vector<int> moves;  // the plan, if found
    int best = 0;            // least debt seen
    long scored = 0;

    static void settle_blank(Deal& d) {
        while (d.phase == Phase::Reveal) reveal_blank(d);
    }

    // Beam search, `width` positions after each move and at the start of each generation.
    bool find(const Deal& start, int width, int spots = 0) {
        struct Item { Deal d; int step; int debt; };
        steps.assign(1, {-1, 0}), moves.clear(), own = start.hand;
        std::vector<Item> beam{{start, 0, debt(start)}}, layer, next, ends;
        std::vector<int> legal;
        std::unordered_set<uint64_t> seen;
        best = beam[0].debt;
        auto win = [&](const Item& it) {
            for (int s = it.step; steps[s].parent >= 0; s = steps[s].parent) moves.push_back(steps[s].move);
            std::reverse(moves.begin(), moves.end());
            debt(it.d, &moves);
            return true;
        };
        if (best <= 0) return win(beam[0]);
        auto cut = [&](std::vector<Item>& v, size_t n) {
            if (v.size() <= n) return;
            std::nth_element(v.begin(), v.begin() + n, v.end(), [](const Item& a, const Item& b) { return a.debt < b.debt; });
            v.resize(n);
        };
        for (int g = start.generation(); g <= kLastGeneration; ++g) {
            seen.clear(), ends.clear();
            std::swap(layer, beam);
            while (!layer.empty()) {
                next.clear();
                for (const Item& at : layer) {
                    deal_moves(at.d, legal, spots);
                    for (int m : legal) {
                        if (is_sale(m) && at.d.phase == Phase::Act) continue;  // debt() sells them; see below
                        Deal child = at.d;
                        deal_play(child, m);
                        settle_blank(child);
                        if (child.phase == Phase::Over || !seen.insert(position_hash(child)).second) continue;
                        const int lacks = debt(child);
                        ++scored;
                        steps.push_back({at.step, m});
                        const Item item{child, static_cast<int>(steps.size()) - 1, lacks};
                        best = std::min(best, lacks);
                        if (lacks <= 0) return win(item);
                        auto& to = child.generation() > g ? ends : next;
                        to.push_back(item);
                        if (to.size() >= size_t(8 * width)) cut(to, width);
                    }
                }
                cut(next, width);
                std::swap(layer, next);
            }
            cut(ends, width);
            std::swap(beam, ends);
        }
        return false;
    }

    // Follows the plan on a real deck, buying nothing and selling what is drawn.
    static bool follow(Deal d, const std::vector<int>& plan, const std::array<uint8_t, kMaxCards>& deck) {
        const CardSet own = d.hand;
        auto settle = [&] {
            while (d.phase == Phase::Reveal || d.phase == Phase::Choose) {
                if (d.phase == Phase::Reveal) {
                    reveal(d, deck);
                } else {
                    CardSet take;
                    if (!d.price) for (int i = 0; i < kMaxCards && static_cast<int>(take.count()) < most_choices(d); ++i) if (d.offer[i]) take.set(i);
                    choose(d, take);
                }
            }
            if (d.phase == Phase::Act)
                for (int i = 0; i < kMaxCards; ++i) if (d.hand[i] && !own[i]) deal_play(d, kSell + i);
        };
        settle();
        for (int m : plan) {
            if (d.phase == Phase::Discard && m != kPass && !is_sale(m)) return false;
            if (!deal_legal(d, m)) return false;
            deal_play(d, m);
            settle();
        }
        return d.terraformed();
    }

    CardSet own;  // the hand that the plan of the last find() starts with

    // The same plan from d, where cards may have come up since it was made: those outside `own` are
    // sold first, as the plan counted them. Empty if it no longer works.
    static std::vector<int> adapt(const Deal& d, const std::vector<int>& plan, const CardSet& own) {
        if (plan.empty() || (d.phase != Phase::Act && d.phase != Phase::Discard)) return {};
        std::vector<int> all;
        if (d.phase == Phase::Discard && plan.front() != kPass) all.push_back(kPass);
        for (int i = 0; i < kMaxCards; ++i) if (d.hand[i] && !own[i]) all.push_back(kSell + i);
        all.insert(all.end(), plan.begin(), plan.end());
        Deal at = d;
        for (int m : all) {
            if (at.phase == Phase::Over || !deal_legal(at, m)) return {};
            deal_play(at, m), settle_blank(at);
        }
        return at.terraformed() ? all : std::vector<int>{};
    }
};
