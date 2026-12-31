// Command line for exact_search.hpp; see there.
#include "exact_search.hpp"

int main(int argc, char** argv) {
    auto arg = [&](int i, double d) { return argc > i ? std::atof(argv[i]) : d; };
    Corp corp = Corp(int(arg(1, 0)));
    int T = int(arg(2, 14));
    size_t width = size_t(arg(3, 100000));
    int threads = int(arg(4, 6));
    double alpha = arg(5, 0.5), seconds = arg(6, 45);
    bool all_layouts = arg(7, 0) == 1;
    g_any_layout = arg(7, 0) == 2;
    g_spaces = int(arg(9, 0));
    auto begin = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count(); };
    Need need(corp, false, 0, 0, T);
    need.threads = threads;
    need.build(T - 1);
    Searcher search{need, T, alpha};
    if (g_spaces) search.budget = 20000;
    search.early = int(arg(10, 0));
    // One start per neutral layout (and per first city for Tharsis).
    std::vector<Item> starts;
    for (const NeutralLayout& layout : all_layouts ? layouts() : std::vector{g_any_layout ? NeutralLayout{} : best_neutral_layout()}) {
        State s = new_game(corp);
        s.neutral_cities = layout.cities;
        s.neutral_greeneries = layout.greeneries;
        if (corp != Corp::TharsisRepublic) {
            starts.push_back({s, {}, -1, 0});
            continue;
        }
        State bare = s;  // take the first city back and try every space
        bare.cities = 0;
        bare.plants = bare.steel = bare.titanium = bare.hand = 0;
        for (Mask m = legal_spaces(bare, Tile::City); m; m &= m - 1) {
            Item x{bare, {}, -1, 0};
            const Space& p = board()[std::countr_zero(m)];
            x.s.cities = m & -m;
            x.s.plants = p.plants;
            x.s.hand = p.cards;
            x.paid.add(bare, x.s);
            starts.push_back(x);
        }
    }
    std::vector<std::vector<Item>> layers = {starts};
    std::printf("%s, target gen %d, %zu starts, start slack %d, table %.1fs\n", corp_name(corp), T, starts.size(),
                need.slack(starts[0].s, T - 1, search.credit(starts[0].s, starts[0].paid)), elapsed());
    bool cut = g_spaces > 0;
    std::atomic<bool> won{false}, late{false};
    int win_parent = -1;
    std::mutex lock;
    for (int g = 1; g <= T && !won; ++g) {
        const std::vector<Item>& now = layers.back();
        constexpr int kShards = 64;
        std::vector<std::vector<Item>> shards(kShards);
        std::vector<std::mutex> locks(kShards);
        std::atomic<size_t> at{0}, made{0};
        std::vector<std::thread> crew;
        const size_t spare = g_spaces ? 40 : 500;
        std::vector<size_t> limit(kShards, g_spaces ? 4 * width / kShards + 200 : 4096);
        std::vector<float> floors(kShards, -1e9f);
        std::atomic<float> floor{-1e9f};
        search.floor = g_spaces ? &floor : nullptr;
        for (int t = 0; t < threads; ++t)
            crew.emplace_back([&] {
                Set seen;
                std::vector<Item> out;
                auto flush = [&] {
                    bool changed = false;
                    made += out.size();
                    std::vector<std::vector<Item>> split(kShards);
                    for (Item& x : out) split[board_hash(x.s) >> 58].push_back(x);
                    for (int k = 0; k < kShards; ++k) {
                        if (split[k].empty()) continue;
                        std::lock_guard hold(locks[k]);
                        shards[k].insert(shards[k].end(), split[k].begin(), split[k].end());
                        if (shards[k].size() > limit[k]) {
                            thin(shards[k]);
                            if (shards[k].size() > 4 * width / kShards + 2 * spare) {  // bounded memory
                                size_t keep = 2 * width / kShards + spare;
                                std::nth_element(shards[k].begin(), shards[k].begin() + keep, shards[k].end(),
                                                 [](const Item& a, const Item& b) { return a.rank > b.rank; });
                                shards[k].resize(keep);
                                cut = true;
                                floors[k] = shards[k][keep - 1].rank;
                                for (const Item& x : shards[k]) floors[k] = std::min(floors[k], x.rank);
                                changed = true;
                            }
                            limit[k] = 2 * shards[k].size() + (g_spaces ? 200 : 4096);
                        }
                    }
                    out.clear();
                    if (changed && g_spaces) {  // the lowest floor of any shard is safe
                        float low = 1e9f;
                        for (int k = 0; k < kShards; ++k) {
                            std::lock_guard hold(locks[k]);
                            low = std::min(low, floors[k]);
                        }
                        floor = low;
                    }
                };
                for (size_t i; (i = at++) < now.size() && !won;) {
                    if (elapsed() > seconds) { late = true; break; }
                    search.expand(now[i].s, now[i].paid, seen, nullptr,
                        [&](const State& s, const Paid& p) {
                            out.push_back({s, p, int(i), search.rank(s, p)});
                            return false;
                        },
                        [&](const State&) {
                            std::lock_guard hold(lock);
                            won = true;
                            win_parent = int(i);
                            return true;
                        });
                    if (out.size() > 4000) flush();
                }
                flush();
            });
        for (auto& t : crew) t.join();
        if (won || late || g == T) break;
        std::vector<Item> next;
        for (auto& shard : shards) {
            thin(shard);
            next.insert(next.end(), shard.begin(), shard.end());
            std::vector<Item>().swap(shard);
        }
        size_t all = next.size();
        if (next.size() > width) {
            std::nth_element(next.begin(), next.begin() + width, next.end(),
                             [](const Item& a, const Item& b) { return a.rank > b.rank; });
            next.resize(width);
            next.shrink_to_fit();
            cut = true;
        }
        int top = -999;
        for (const Item& x : next) top = std::max(top, need.slack(x.s, T - x.s.generation, search.credit(x.s, x.paid)));
        std::printf("  gen %2d: best slack %d, made %zu, undominated %zu, kept %zu  %.1fs\n", g, top, made.load(), all, next.size(), elapsed());
        std::fflush(stdout);
        if (next.empty()) break;
        layers.push_back(std::move(next));
    }
    if (!won) {
        std::printf("%s gen %d: %s\n", corp_name(corp), T,
                    late ? "out of time" : cut ? "nothing found, layers were cut (no proof)" : "IMPOSSIBLE (complete search)");
        return 0;
    }
    std::printf("%s gen %d: WIN\n", corp_name(corp), T);
    // Search each generation of the winning line again, now recording moves.
    std::vector<int> chain = {win_parent};
    for (size_t g = layers.size() - 1; g > 0; --g) chain.push_back(layers[g][chain.back()].parent);
    std::reverse(chain.begin(), chain.end());
    FILE* out = argc > 8 ? std::fopen(argv[8], "w") : stdout;
    std::string text;
    int vp = 0;
    for (size_t g = 0; g < layers.size(); ++g) {
        std::vector<Move> path;
        Set seen;
        const Item& item = layers[g][chain[g]];
        bool last = g + 1 == layers.size();
        search.expand(item.s, item.paid, seen, &path,
                      [&](const State& s, const Paid&) { return !last && s == layers[g + 1][chain[g + 1]].s; },
                      [&](const State& s) {
                          if (!last) return false;
                          State end = s;
                          produce(end);
                          vp = final_vp(end);
                          return true;
                      });
        char buf[80];
        std::snprintf(buf, sizeof buf, "  gen %2zu:", g + 1);
        text += buf;
        auto place = [&](char mark, int i) {
            if (i < 0) return;
            std::snprintf(buf, sizeof buf, "%c%d,%d", mark, board()[i].row + 1, board()[i].x - std::abs(board()[i].row - 4) + 1);
            text += buf;
        };
        auto sold = [&](int cards) { while (cards-- > 0) text += " sell-card"; };
        if (g == 0) sold(item.s.hand);
        for (Move m : path) {
            text += std::string(" ") + action_name(Action(m.action));
            place('@', m.spot);
            place('+', m.sea);  // the ocean at 0 C
            sold((m.spot >= 0 ? board()[m.spot].cards : 0) + (m.sea >= 0 ? board()[m.sea].cards : 0));
        }
        text += "\n";
    }
    const State& s0 = layers[0][chain[0]].s;
    std::fprintf(out, "%2d %-32s gen %2d  vp %d\n", int(corp), corp_name(corp), T, vp);
    for (const NeutralLayout& l : layouts())
        if (l.cities == s0.neutral_cities && l.greeneries == s0.neutral_greeneries)
            std::fprintf(out, "  neutral setup card costs: %d %d %d %d\n", l.costs[0], l.costs[1], l.costs[2], l.costs[3]);
    for (Mask m = s0.cities; m; m &= m - 1) {
        const Space& p = board()[std::countr_zero(m)];
        std::fprintf(out, "  first city @%d,%d\n", p.row + 1, p.x - std::abs(p.row - 4) + 1);
    }
    std::fprintf(out, "%s", text.c_str());
    if (out != stdout) std::fclose(out);
}
