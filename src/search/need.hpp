// Backward DP for the cardless game: the least money with which a position can
// still terraform with `left` production phases to come. It solves a relaxation
// that is never harder than the real game, so money < need is a proof of failure.
//
// Relaxation: geometry is ignored and the first n land (ocean) tiles together
// pay the most that any such tiles could pay: plants and money apart, plants per
// kind of tile, money for the oceans and land tiles together. A real position
// that has collected less than that gets the difference as credit (see Credit).
// Helion: heat also pays, so converting it is a choice, and up to kHeats - 1 heat
// is tracked; heat beyond that is generous (a temperature step and its money).
// UNMI: the table is for one target generation (horizon). It tracks how often the
// TR action was skipped, and ignores that TR must have risen first (generous).
//
// A position after converting plants and heat is (temp, oxygen, oceans, plants,
// heat, power plants, cities); TR, income and heat production follow from it.
// Positions at the caps for power plants or cities may buy more: those pay out
// everything they would ever yield at once, which is generous.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "../game/game.hpp"

namespace mars {

struct Tiles {  // most that the first n tiles can pay in total
    std::array<int, 60> land_plants{}, land_money{}, ocean_plants{}, ocean_money{};
    // money[w][k]: the most that w oceans and k land tiles can pay together, on
    // one choice of ocean spaces. A tile pays the increase, so the payments add
    // up to this in any order, and no real game has collected more.
    std::array<std::array<int, 60>, 10> money{};
};

// loose: the scheme of bound.cpp (every ocean area counts as an ocean).
// Otherwise: an ocean pair pays once, and only nine areas become oceans.
inline Tiles tile_limits(bool loose) {
    Tiles t;
    std::vector<int> sea, land;
    for (int i = 0; i < kSpaces; ++i)
        if (!board()[i].noctis) (board()[i].ocean_area ? sea : land).push_back(i);
    auto best = [](std::vector<int> v, std::array<int, 60>& out) {
        std::sort(v.rbegin(), v.rend());
        int sum = 0;
        for (size_t n = 1; n < out.size(); ++n) {
            if (n <= v.size()) sum += v[n - 1];
            out[n] = std::max(out[n], sum);
        }
    };
    std::vector<int> v;
    for (int i : sea) v.push_back(board()[i].plants);
    best(v, t.ocean_plants);
    v.clear();
    for (int i : land) v.push_back(board()[i].plants);
    best(v, t.land_plants);
    if (loose) {
        Mask all = 0;
        for (int i : sea) all |= bit(i);
        auto adjacent = [&](int i) { return 2 * std::popcount(board()[i].neighbours & all); };
        std::array<int, 60> cards{}, money{};
        for (auto [list, out] : {std::pair{&sea, &t.ocean_money}, std::pair{&land, &t.land_money}}) {
            cards.fill(0);
            money.fill(0);
            v.clear();
            for (int i : *list) v.push_back(board()[i].cards);
            best(v, cards);
            v.clear();
            for (int i : *list) v.push_back(adjacent(i));
            best(v, money);
            for (int n = 0; n < 60; ++n) (*out)[n] = cards[n] + money[n];
        }
        for (int w = 0; w <= kMaxOceans; ++w)
            for (int k = 0; k < 60; ++k) t.money[w][k] = t.ocean_money[w] + t.land_money[k];
        return t;
    }
    for (int pick = 0; pick < 1 << sea.size(); ++pick) {
        int n = std::popcount(unsigned(pick));
        if (n > kMaxOceans) continue;
        Mask oceans = 0;
        int cards = 0, twice = 0;
        for (size_t k = 0; k < sea.size(); ++k)
            if (pick >> k & 1) oceans |= bit(sea[k]), cards += board()[sea[k]].cards;
        for (size_t k = 0; k < sea.size(); ++k)
            if (pick >> k & 1) twice += std::popcount(board()[sea[k]].neighbours & oceans);
        t.ocean_money[n] = std::max(t.ocean_money[n], cards + twice);  // 2 M€ per pair
        v.clear();
        for (int i : land) v.push_back(board()[i].cards + 2 * std::popcount(board()[i].neighbours & oceans));
        std::array<int, 60> paid{};
        best(v, paid);
        for (int k = 0; k < 60; ++k) t.money[n][k] = std::max(t.money[n][k], cards + twice + paid[k]);
        if (n == kMaxOceans) best(v, t.land_money);
    }
    return t;
}

struct Credit { int money = 0, plants = 0; };

class Need {
public:
    static constexpr int kNever = 20000;

    // Caps on power plants and cities. Past the cap the table is generous, so a
    // low cap is valid but weak: Tharsis would live on cities bought past 6 (and power plants past 6 also flattered others).
    const int kPower, kCities;

    const int kHeats;   // 8, more for Helion
    const int kMissed;  // UNMI: most skipped TR actions told apart
    const int horizon;  // UNMI: the target generation
    int threads = 4;
    // Robinson Industries: what its action raises in each generation, from the
    // first: p plants, m money, h heat (energy counts as heat, one generation
    // early, which is generous), d steel or titanium, - nothing. The table is
    // then for that schedule and `horizon` only, and the lowest-production rule
    // is up to the caller. Only slack at the start of the game makes sense.
    std::string raises;
    bool keep_layers = true;  // false: only the last two, enough for slack at the start

    Need(Corp corp, bool loose, int power = 0, int cities = 0, int target = 14)
        : kPower(power ? power : corp == Corp::Helion || corp == Corp::Unmi ? 9 : 12),
          kCities(cities ? cities : corp == Corp::TharsisRepublic ? 14 : corp == Corp::Helion || corp == Corp::Unmi ? 3 : 7),
          kHeats(corp == Corp::Helion ? 32 : 8), kMissed(corp == Corp::Unmi ? 3 : 0), horizon(target), corp_(corp), tiles_(tile_limits(loose)) {
        State s = new_game(corp);
        per_ = corp == Corp::Ecoline ? 7 : 8;
        plant_prod_ = s.plant_prod;
        first_power_ = s.energy_prod;
        city_income_ = corp == Corp::TharsisRepublic ? 2 : 1;
        base_income_ = corp == Corp::TharsisRepublic ? 1 : s.money_prod;
        for (int k = 0; k < 57; ++k) {
            extra_plants_[k] = extra_money_[k] = 0;
            for (int j = k; j < 58; ++j) {
                extra_plants_[k] = std::max(extra_plants_[k], tiles_.land_plants[j + 1] - tiles_.land_plants[j]);
                for (const auto& m : tiles_.money) extra_money_[k] = std::max(extra_money_[k], m[j + 1] - m[j]);
            }
        }
    }

    // Adds layers until `left` production phases are covered.
    void build(int left) {
        while (static_cast<int>(layers_.size()) <= left) {
            layers_.emplace_back(kSize, int16_t(kNever));
            int r = static_cast<int>(layers_.size()) - 1;
            std::vector<std::thread> crew;
            std::atomic<int> job{0};
            const int jobs = (kPower + 1) * (kMissed + 1);
            for (int t = 0; t < threads; ++t)
                crew.emplace_back([&, r] {
                    for (int j; (j = job++) < jobs;)
                        if (corp_ == Corp::Helion) fill_helion(r, j);
                        else fill(layers_[r], {scheduled(r)}, r, j % (kPower + 1), j / (kPower + 1));
                });
            for (auto& t : crew) t.join();
            if (!keep_layers && r) std::vector<int16_t>().swap(layers_[r - 1]);
        }
    }

    // Robinson Industries with free choice: raises made so far (steel and titanium
    // together, energy and heat together).
    struct Raised {
        int plants = 0, money = 0, heat = 0, metal = 0;
        auto operator<=>(const Raised&) const = default;
    };
    // What may come next, by a rule no stricter than the real one: plants, steel
    // and titanium production rise only by the action, so they show how low the
    // lowest production is.
    static std::vector<Raised> next_raises(Raised a) {
        const int low = std::min(a.plants, a.metal / 2);
        std::vector<Raised> out = {a};
        if (a.plants <= a.metal / 2) out.push_back({a.plants + 1, a.money, a.heat, a.metal});
        if (a.money <= low) out.push_back({a.plants, a.money + 1, a.heat, a.metal});
        if (a.heat < 2 * (low + 1)) out.push_back({a.plants, a.money, a.heat + 1, a.metal});
        if (a.metal < 2 * (a.plants + 1)) out.push_back({a.plants, a.money, a.heat, a.metal + 1});
        return out;
    }
    // Slack at the start for the best schedule of raises, all of them covered.
    int best_schedule_slack() {
        std::vector<std::vector<Raised>> reach = {{Raised{}}};  // before each generation's raise
        while (int(reach.size()) < horizon) {
            std::vector<Raised> next;
            for (Raised a : reach.back())
                for (Raised b : next_raises(a)) next.push_back(b);
            std::sort(next.begin(), next.end());
            next.erase(std::unique(next.begin(), next.end()), next.end());
            reach.push_back(std::move(next));
        }
        std::map<Raised, std::vector<int16_t>> later, now;
        reach.back() = {Raised{}};  // the last generation has no production, so raises made do not matter
        for (int r = 0; r < horizon; ++r) {
            now.clear();
            const std::vector<Raised>& states = reach[horizon - 1 - r];
            std::vector<std::pair<std::vector<int16_t>*, std::vector<Next>>> work;
            for (Raised a : states) {
                auto& table = now[a];
                table.assign(kSize, int16_t(kNever));
                std::vector<Next> nexts;
                if (r > 0)
                    for (Raised b : next_raises(a))
                        nexts.push_back({&later.at(r == 1 ? Raised{} : b), b.plants, b.money, b.heat, b == a ? 0 : 4});
                work.push_back({&table, std::move(nexts)});
            }
            std::atomic<size_t> job{0};
            std::vector<std::thread> crew;
            for (int t = 0; t < threads; ++t)
                crew.emplace_back([&] {
                    for (size_t j; (j = job++) < work.size() * (kPower + 1);)
                        fill(*work[j / (kPower + 1)].first, work[j / (kPower + 1)].second, r, int(j % (kPower + 1)), 0);
                });
            for (auto& t : crew) t.join();
            later.swap(now);
        }
        const State s = new_game(corp_);
        P p = position(s, horizon - 1);
        return s.money - later.at({})[index(p)];
    }

    // Money needed at this moment of a generation, before power plants bought in
    // it count for heat. `credit` is what the tiles placed could have paid more.
    int need(const State& s, int left, Credit credit) const {
        if (!covers(s)) return 0;  // no claim
        P p = position(s, left);
        p.plants += credit.plants;
        int got = settle(p);
        // UNMI: an action already used is undone, with its 3 M€ back.
        return std::max(0, layers_[left][index(p)] - got) - credit.money - s.hand - (s.unmi_used ? 3 : 0);
    }
    bool covers(const State& s) const {
        return std::popcount(s.cities) <= kCities;
    }
    int slack(const State& s, int left, Credit credit) const { return s.money - need(s, left, credit); }

    // The most that the tiles on the board could have paid, minus what they did.
    Credit credit(const State& s, int land_money, int land_plants, int ocean_money, int ocean_plants) const {
        int k = s.oxygen + std::popcount(s.cities), more = std::popcount(s.greeneries) - s.oxygen;
        return {tiles_.money[s.oceans][k] + more * extra_money_[k] - land_money - ocean_money,
                tiles_.land_plants[k] + more * extra_plants_[k] - land_plants + tiles_.ocean_plants[s.oceans] -
                    ocean_plants};
    }

private:
    struct P { int temp, oxygen, oceans, plants, heat, power, cities, missed = 0; };
    const size_t kSize = size_t(kMissed + 1) * (kPower + 1) * 20 * 15 * 10 * (kCities + 1) * 8 * kHeats;
    size_t index(const P& p) const {
        return ((((((size_t(p.missed) * (kPower + 1) + p.power) * 20 + p.temp) * 15 + p.oxygen) * 10 + p.oceans) *
                     (kCities + 1) + p.cities) * 8 + p.plants) * kHeats + p.heat;
    }
    // Power plants past the cap give all their future heat now, which is generous.
    P position(const State& s, int left) const {
        int power = s.energy_prod - first_power_, over = std::max(0, power - kPower);
        int missed = 0;
        if (corp_ == Corp::Unmi) {
            int raised = s.tr - kSoloStartTr - s.temp - s.oxygen - s.oceans - s.unmi_used;
            missed = std::clamp(horizon - left - 1 - raised, 0, kMissed);
        }
        return {s.temp, s.oxygen, s.oceans, s.plants, s.heat + over * left, power - over, std::popcount(s.cities), missed};
    }

    int place_ocean(P& p) const {
        if (p.oceans == kMaxOceans) return 0;
        int n = p.oceans++;
        p.plants += tiles_.ocean_plants[n + 1] - tiles_.ocean_plants[n];
        int k = p.oxygen + p.cities;
        return tiles_.money[n + 1][k] - tiles_.money[n][k];
    }
    int raise_temp(P& p) const {
        if (p.temp == kTempSteps) return 0;
        return ++p.temp == 15 ? place_ocean(p) : 0;
    }
    int place_land(P& p) const {  // call before counting the tile
        int k = p.oxygen + p.cities;
        p.plants += tiles_.land_plants[k + 1] - tiles_.land_plants[k];
        return tiles_.money[p.oceans][k + 1] - tiles_.money[p.oceans][k];
    }
    int greenery(P& p) const {
        int k = p.oxygen + p.cities;
        if (p.oxygen == kMaxOxygen) {
            p.plants += extra_plants_[k];
            return extra_money_[k];
        }
        int got = place_land(p);
        return ++p.oxygen == 8 ? got + raise_temp(p) : got;
    }
    // Converts all it can; returns the money gained.
    int settle(P& p) const {
        int got = 0;
        for (;;) {
            if (corp_ == Corp::Helion) {
                if (p.temp == kTempSteps) got += p.heat, p.heat = 0;
                if (p.heat >= kHeats) {
                    p.heat -= 8;
                    got += 8 + raise_temp(p);
                    continue;
                }
            } else {
                if (p.temp == kTempSteps) p.heat = 0;
                if (p.heat >= 8) {
                    p.heat -= 8;
                    got += raise_temp(p);
                    continue;
                }
            }
            if (p.plants >= per_) p.plants -= per_, got += greenery(p);
            else return got;
        }
    }

    // The table one production later, with the raises of Robinson Industries that
    // production includes and what this generation's raise costs.
    struct Next {
        const std::vector<int16_t>* table = nullptr;
        int plants = 0, money = 0, heat = 0, cost = 0;
    };
    Next scheduled(int r) const {
        Next n;
        n.table = r > 0 ? &layers_[r - 1] : nullptr;
        for (int g = 0; g < horizon - r && g < int(raises.size()); ++g) {
            n.plants += raises[g] == 'p';
            n.money += raises[g] == 'm';
            n.heat += raises[g] == 'h';
            n.cost = g + 1 == horizon - r && raises[g] != '-' ? 4 : 0;
        }
        return n;
    }

    // One power plant count of one table; power counts do not depend on each other.
    void fill(std::vector<int16_t>& now, const std::vector<Next>& nexts, int r, int e, int missed) {
        const int refund = corp_ == Corp::CrediCor ? 4 : 0;
        const int power_cost = corp_ == Corp::ThorGate ? 8 : 11;
        const int city_extra = corp_ == Corp::TharsisRepublic ? 3 : 0;
        for (int t = kTempSteps; t >= 0; --t)
        for (int o = kMaxOxygen; o >= 0; --o)
        for (int w = kMaxOceans; w >= 0; --w)
        for (int c = kCities; c >= 0; --c)
        // Tiles past full oxygen or past the city cap may lead to fewer plants
        // here, an entry not final yet: repeat until nothing changes.
        for (bool changed = true; changed;) {
        changed = false;
        for (int pl = per_ - 1; pl >= 0; --pl)
        for (int h = t == kTempSteps ? 0 : 7; h >= 0; --h) {
            const P at{t, o, w, pl, h, e, c, missed};
            int best = kNever;
            if (t == kTempSteps && o == kMaxOxygen && w == kMaxOceans) {
                now[index(at)] = 0;
                continue;
            }
            auto buy = [&](P p, int cost, int got) {
                got += settle(p);
                best = std::min(best, std::max(cost, now[index(p)] + cost - got));
            };
            if (t < kTempSteps) {
                P p = at;
                int got = raise_temp(p);
                buy(p, 14, got);
            }
            if (w < kMaxOceans) {
                P p = at;
                int got = place_ocean(p);
                buy(p, 18, got);
            }
            {  // also with oxygen full, for the tile's bonus
                P p = at;
                int got = greenery(p);
                buy(p, 23, got + refund);
            }
            if (c < kCities) {
                P p = at;
                int got = place_land(p);
                ++p.cities;
                buy(p, 25, got + refund + city_extra);
            } else {  // beyond the cap
                P p = at;
                p.plants += extra_plants_[o + c];
                buy(p, 25, extra_money_[o + c] + refund + city_extra + r * city_income_);
            }
            if (e == kPower && r > 1 && t < kTempSteps) {
                P p = at;
                p.heat += r - 1;
                buy(p, power_cost, 0);
            }
            if (r > 0) for (const Next& next : nexts) {
                int income = kSoloStartTr + t + o + w + base_income_ + next.money + c * city_income_;
                P p = at;
                p.heat += e + first_power_ + next.heat + (t >= 3) + (t >= 5);
                p.plants += plant_prod_ + next.plants;
                income += settle(p);
                const bool unmi = corp_ == Corp::Unmi;
                if (unmi) income += horizon - r - 1 - missed;  // TR actions used before
                // Power plants can as well be bought last: they pay nothing now.
                for (int more = 0; e + more <= kPower; ++more) {
                    p.power = e + more;
                    int cost = more * power_cost + next.cost;
                    best = std::min(best, cost + 3 * unmi + std::max(0, (*next.table)[index(p)] - income - unmi));
                    if (unmi) {  // skipping the TR action
                        p.missed = std::min(missed + 1, kMissed);
                        best = std::min(best, cost + std::max(0, (*next.table)[index(p)] - income));
                        p.missed = missed;
                    }
                    if (t == kTempSteps) break;
                }
            }
            if (best < now[index(at)]) now[index(at)] = int16_t(best), changed = true;
        }
        }
    }

    // Helion pays in money first, then in heat. A purchase is one of:
    //  A: all in money; the heat stays;
    //  B: all money spent and h > 0 heat. What is left must do with the money
    //     gained, which needs some least heat `low`, whatever h was.
    void fill_helion(int r, int e) {
        std::vector<int16_t>& now = layers_[r];
        for (int t = kTempSteps; t >= 0; --t)
        for (int o = kMaxOxygen; o >= 0; --o)
        for (int w = kMaxOceans; w >= 0; --w) {
            if (t == kTempSteps && o == kMaxOxygen && w == kMaxOceans) {
                for (int c = 0; c <= kCities; ++c)
                    for (int pl = 0; pl < per_; ++pl) now[index({t, o, w, pl, 0, e, c})] = 0;
                continue;
            }
            for (int c = kCities; c >= 0; --c)
            for (bool changed = true; changed;) {
                changed = false;
                for (int pl = per_ - 1; pl >= 0; --pl) {
                    const P at{t, o, w, pl, 0, e, c};
                    const int heats = t == kTempSteps ? 1 : kHeats;
                    int best[64];
                    std::fill(best, best + heats, kNever);
                    // `table` holds the position after the purchase.
                    auto buy = [&](P p, int extra_heat, int cost, int got, const std::vector<int16_t>& table) {
                        int need[64], gain[64], low = heats;
                        for (int h = 0; h < heats; ++h) {
                            P q = p;
                            q.heat = h + extra_heat;
                            gain[h] = got + settle(q);
                            need[h] = table[index(q)];
                            if (low == heats && need[h] <= gain[h]) low = h;
                        }
                        for (int h = 0; h < heats; ++h) {
                            best[h] = std::min(best[h], std::max(cost, need[h] + cost - gain[h]));
                            if (h > low) best[h] = std::min(best[h], std::max(0, cost - (h - low)));
                        }
                    };
                    if (t < kTempSteps) {
                        P p = at;
                        int got = raise_temp(p);
                        buy(p, 0, 14, got, now);
                        for (int h = 8; h < heats; ++h) {  // convert 8 heat
                            P q = p;
                            q.heat = h - 8;
                            int gain = got + settle(q);
                            best[h] = std::min(best[h], std::max(0, now[index(q)] - gain));
                        }
                    }
                    if (w < kMaxOceans) {
                        P p = at;
                        int got = place_ocean(p);
                        buy(p, 0, 18, got, now);
                    }
                    {
                        P p = at;
                        int got = greenery(p);
                        buy(p, 0, 23, got, now);
                    }
                    if (c < kCities) {
                        P p = at;
                        int got = place_land(p);
                        ++p.cities;
                        buy(p, 0, 25, got, now);
                    } else {
                        P p = at;
                        p.plants += extra_plants_[o + c];
                        buy(p, 0, 25, extra_money_[o + c] + r * city_income_, now);
                    }
                    if (e == kPower && r > 1) buy(at, r - 1, 11, 0, now);
                    if (r > 0) {
                        int income = kSoloStartTr + t + o + w + base_income_ + c * city_income_;
                        P p = at;
                        p.plants += plant_prod_;
                        int warm = e + first_power_ + 3 + (t >= 3) + (t >= 5);
                        for (int more = 0; e + more <= kPower; ++more) {
                            p.power = e + more;
                            buy(p, warm, 11 * more, income, layers_[r - 1]);
                        }
                    }
                    for (int h = 0; h < heats; ++h) {
                        int16_t& cell = now[index({t, o, w, pl, h, e, c})];
                        if (best[h] < cell) cell = int16_t(best[h]), changed = true;
                    }
                }
            }
        }
    }

    Corp corp_;
    Tiles tiles_;
    int per_, plant_prod_, first_power_, city_income_, base_income_;
    std::array<int, 60> extra_plants_{}, extra_money_{};
    std::vector<std::vector<int16_t>> layers_;
};

// What the tiles placed between two positions paid. At most one land tile, and
// it comes before the ocean it may trigger.
struct Paid {
    int land_money = 0, land_plants = 0, ocean_money = 0, ocean_plants = 0;
    void add(const State& before, const State& after) {
        Mask land = (after.greeneries | after.cities) & ~(before.greeneries | before.cities);
        Mask sea = after.ocean_tiles & ~before.ocean_tiles;
        for (; land; land &= land - 1) {
            const Space& p = board()[std::countr_zero(land)];
            land_money += p.cards + 2 * std::popcount(p.neighbours & before.ocean_tiles);
            land_plants += p.plants;
        }
        for (; sea; sea &= sea - 1) {
            const Space& p = board()[std::countr_zero(sea)];
            ocean_money += p.cards + 2 * std::popcount(p.neighbours & before.ocean_tiles);
            ocean_plants += p.plants;
        }
    }
};

}  // namespace mars
