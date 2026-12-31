// Beam search for the earliest terraforming generation, tiebreak by VP.
// The result is the best line found, not a proof of optimality.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_set>
#include <vector>

#include "../game/game.hpp"

namespace {

using mars::Action;
using mars::State;

struct Move {
    Action action;
    uint8_t choice;
};

int g_choices = 2;  // how many ranked spaces to try per tile

struct Hash {
    size_t operator()(const State& s) const {
        uint64_t h = 1469598103934665603ULL;
        for (int v : {int(s.money), int(s.heat), int(s.plants), int(s.energy),
                      int(s.money_prod), int(s.plant_prod), int(s.energy_prod),
                      int(s.heat_prod), int(s.steel_prod), int(s.titanium_prod), int(s.temp), int(s.oxygen), int(s.oceans),
                      int(s.tr), int(s.hand),
                      int(s.tr_raised), int(s.unmi_used)})
            h = (h ^ static_cast<uint64_t>(v)) * 1099511628211ULL;
        for (uint64_t m : {s.ocean_tiles, s.greeneries, s.cities})
            h = (h ^ m) * 1099511628211ULL;
        return h;
    }
};

struct Node {
    State state;                // at the start of a generation
    int parent;
    std::vector<Move> moves;  // taken in the parent's generation
};

// Worth of steel and titanium production to Robinson Industries: no use in
// itself, but its action can only raise the lowest productions.
double g_unlock = 5;

double heuristic(const State& s) {
    // Heat only matters while temperature can still rise, and only as much as is needed.
    int heat_needed = 8 * (mars::kTempSteps - s.temp);
    double heat = std::min<int>(s.heat + s.energy, heat_needed);
    double heat_prod = heat_needed > s.heat + s.energy ? s.heat_prod + s.energy_prod : 0;
    return -18.0 * s.steps_left() + s.money + 1.5 * heat + 2.5 * s.plants +
           5.0 * (s.tr + s.money_prod) + s.hand + 7.0 * heat_prod + 14.0 * s.plant_prod +
           (s.corp == mars::Corp::RobinsonIndustries ? g_unlock * (s.steel_prod + s.titanium_prod) : 0);
}

struct Result {
    bool found = false;
    int generation = 0, vp = 0, parent = -1;
    std::vector<Move> moves;
};

Result search(mars::Corp corp, size_t width, std::vector<Node>& nodes) {
    nodes = {{mars::new_game(corp), -1, {}}};
    std::vector<int> beam = {0};
    Result best;
    for (int gen = 1; !best.found && gen <= 100; ++gen) {
        std::vector<Node> next;
        std::unordered_set<State, Hash> seen, seen_next;
        for (int index : beam) {
            std::vector<std::pair<State, std::vector<Move>>> stack = {
                {nodes[index].state, {}}};
            while (!stack.empty()) {
                auto [state, moves] = std::move(stack.back());
                stack.pop_back();
                if (!seen.insert(state).second) continue;
                for (int a = 0; a < static_cast<int>(Action::All); ++a) {
                    Action action = static_cast<Action>(a);
                    int choices = mars::places_tile(action) ? g_choices : 1;
                    for (int k = 0; k < choices; ++k) {
                        State child = state;
                        if (!mars::apply(child, action, k)) break;
                        auto child_moves = moves;
                        child_moves.push_back({action, static_cast<uint8_t>(k)});
                        stack.emplace_back(child, std::move(child_moves));
                    }
                }
                State after = state;
                mars::produce(after);
                after.steel = after.titanium = 0;  // no use without cards
                if (state.terraformed()) {
                    int vp = mars::final_vp(after);
                    if (!best.found || vp > best.vp) best = {true, gen, vp, index, moves};
                } else if (seen_next.insert(after).second) {
                    next.push_back({after, index, moves});
                }
            }
        }
        if (next.size() > width) {
            std::nth_element(next.begin(), next.begin() + width, next.end(),
                             [](const Node& a, const Node& b) {
                                 return heuristic(a.state) > heuristic(b.state);
                             });
            next.resize(width);
        }
        beam.clear();
        for (auto& node : next) {
            beam.push_back(static_cast<int>(nodes.size()));
            nodes.push_back(std::move(node));
        }
    }
    return best;
}

bool replays(mars::Corp corp, const Result& r, const std::vector<Node>& nodes) {
    std::vector<std::vector<Move>> generations = {r.moves};
    for (int i = r.parent; i > 0; i = nodes[i].parent) generations.push_back(nodes[i].moves);
    std::reverse(generations.begin(), generations.end());
    State state = mars::new_game(corp);
    for (size_t g = 0; g < generations.size(); ++g) {
        for (Move m : generations[g])
            if (!mars::apply(state, m.action, m.choice)) return false;
        if (state.terraformed() != (g + 1 == generations.size())) return false;
        mars::produce(state);
    }
    return static_cast<int>(generations.size()) == r.generation && mars::final_vp(state) == r.vp;
}

// Replays the line from the start; tiles are shown as @row,position (1-based).
void print_line(mars::Corp corp, const Result& r, const std::vector<Node>& nodes) {
    std::vector<std::vector<Move>> generations = {r.moves};
    for (int i = r.parent; i > 0; i = nodes[i].parent) generations.push_back(nodes[i].moves);
    std::reverse(generations.begin(), generations.end());
    const auto& layout = mars::best_neutral_layout();
    std::printf("  neutral setup card costs: %d %d %d %d\n", layout.costs[0], layout.costs[1],
                layout.costs[2], layout.costs[3]);
    State state = mars::new_game(corp);
    for (size_t g = 0; g < generations.size(); ++g) {
        std::printf("  gen %2zu:", g + 1);
        for (Move m : generations[g]) {
            int spot = -1;
            mars::apply(state, m.action, m.choice, &spot);
            std::printf(" %s", mars::action_name(m.action));
            if (spot >= 0) {
                int row = mars::board()[spot].row;
                std::printf("@%d,%d", row + 1, mars::board()[spot].x - std::abs(row - 4) + 1);
            }
        }
        std::printf("\n");
        mars::produce(state);
    }
}

}  // namespace

// Usage: solve [beam_width] [spaces per tile] [corporation index, to print its line] [unlock value]
int main(int argc, char** argv) {
    size_t width = argc > 1 ? std::strtoul(argv[1], nullptr, 10) : 2000;
    g_choices = argc > 2 ? std::atoi(argv[2]) : 2;
    int show = argc > 3 ? std::atoi(argv[3]) : -1;
    if (argc > 4) g_unlock = std::atof(argv[4]);
    for (int c = 0; c < static_cast<int>(mars::Corp::All); ++c) {
        if (show >= 0 && c != show) continue;
        std::vector<Node> nodes;
        Result r = search(static_cast<mars::Corp>(c), width, nodes);
        std::printf("%2d %-32s gen %2d  vp %d\n", c, mars::corp_name(static_cast<mars::Corp>(c)),
                    r.generation, r.vp);
        if (!r.found || !replays(static_cast<mars::Corp>(c), r, nodes)) {
            std::printf("ERROR: line does not replay\n");
            return 1;
        }
        if (show >= 0) print_line(static_cast<mars::Corp>(c), r, nodes);
        std::fflush(stdout);
    }
}
