#include "board.hpp"

#include <algorithm>
#include <bit>
#include <map>
#include <utility>

namespace mars {
namespace {

// '~' ocean area, '^' volcano, 'N' Noctis City; S steel, T titanium, P plant, C card.
constexpr const char* kRows[9] = {
    "SS ~SS . ~C ~",
    ". ^S . . . ~CC",
    "^C . . . . . S",
    "^PT P P P PP P P ~PP",
    "^PP PP NPP ~PP ~PP ~PP PP PP PP",
    "P PP P P P ~P ~P ~P",
    ". . . . . P .",
    "SS . C C . T",
    "S SS . . ~TT",
};

// Number of project cards at each printed cost.
constexpr int kCardsAtCost[] = {1, 8, 3, 7, 11, 7, 16, 8, 13, 13, 13, 16, 16, 14, 5, 7, 7, 3, 8, 0, 3, 2, 0, 6, 3, 3, 2, 2, 1, 0, 1, 3, 1, 1, 0, 1, 2, 0, 0, 0, 0, 1};
constexpr int kMaxCost = static_cast<int>(sizeof(kCardsAtCost) / sizeof(int)) - 1;

constexpr std::array<Space, kSpaces> build() {
    std::array<Space, kSpaces> spaces{};
    int index = 0;
    for (int row = 0; row < 9; ++row) {
        int width = row < 4 ? 5 + row : 13 - row;
        const char* p = kRows[row];
        for (int i = 0; i < width; ++i) {
            Space& s = spaces[index++];
            s.row = row;
            s.x = 9 - width + i;
            for (; *p && *p != ' '; ++p) {
                s.ocean_area |= *p == '~';
                s.volcanic |= *p == '^';
                s.noctis |= *p == 'N';
                s.plants += *p == 'P';
                s.steel += *p == 'S';
                s.titanium += *p == 'T';
                s.cards += *p == 'C';
            }
            while (*p == ' ') ++p;
        }
    }
    for (Space& s : spaces) {
        // Column shifts of the neighbours depend on which half of the map we are in.
        int up_left = s.row <= 4 ? 0 : -1, down_left = s.row < 4 ? -1 : 0;
        const int at[6][2] = {{s.row - 1, s.x + up_left},   {s.row - 1, s.x + up_left + 1},
                              {s.row, s.x + 1},             {s.row + 1, s.x + down_left + 1},
                              {s.row + 1, s.x + down_left}, {s.row, s.x - 1}};
        for (int d = 0; d < 6; ++d) {
            s.around[d] = -1;
            for (int j = 0; j < kSpaces; ++j)
                if (spaces[j].row == at[d][0] && spaces[j].x == at[d][1]) {
                    s.around[d] = j;
                    s.neighbours |= bit(j);
                }
        }
    }
    return spaces;
}

bool open_land(int i, Mask occupied) {
    const Space& s = board()[i];
    return !s.ocean_area && !s.noctis && !(occupied & bit(i));
}

// One neutral city and its greenery. distance is counted from either end.
void place_pair(NeutralLayout& layout, int city_cost, int greenery_cost, bool from_top) {
    Mask occupied = layout.cities | layout.greeneries;
    std::array<int, kSpaces> legal{};
    int n = 0;
    for (int i = 0; i < kSpaces; ++i) {
        if (!open_land(i, occupied) || (board()[i].neighbours & layout.cities)) continue;
        for (int j : board()[i].around)
            if (j >= 0 && open_land(j, occupied)) {
                legal[n++] = i;
                break;
            }
    }
    int distance = std::max(city_cost - 1, 0);
    int k = from_top ? distance % n : ((n - 1 - distance) % n + n) % n;
    int city = legal[k];
    layout.cities |= bit(city);
    occupied |= bit(city);

    std::array<int, 6> beside{};
    int m = 0;
    for (int j : board()[city].around)
        if (j >= 0 && open_land(j, occupied)) beside[m++] = j;
    layout.greeneries |= bit(beside[std::max(greenery_cost - 1, 0) % m]);
}

}  // namespace

constinit const std::array<Space, kSpaces> kBoard = build();

NeutralLayout place_neutrals(const std::array<int, 4>& costs) {
    NeutralLayout layout{costs, 0, 0};
    place_pair(layout, costs[0], costs[1], true);
    place_pair(layout, costs[2], costs[3], false);
    return layout;
}

const NeutralLayout& best_neutral_layout() {
    static const NeutralLayout best = [] {
        NeutralLayout chosen{};
        int lowest = 1 << 30;
        // Different costs often give the same tiles from the top; what the bottom
        // pair then leads to is worked out once.
        struct Bottom { std::array<std::array<int, kMaxCost + 1>, kMaxCost + 1> covered; };
        std::map<std::pair<Mask, Mask>, Bottom> known;
        auto covered_by = [](const NeutralLayout& layout) {
            int covered = 0;
            for (Mask m = layout.cities | layout.greeneries; m; m &= m - 1) {
                const Space& s = board()[std::countr_zero(m)];
                covered += 3 * s.plants + 2 * s.cards + s.steel + s.titanium + std::popcount(s.neighbours);
            }
            return covered;
        };
        std::array<int, 4> c{};
        for (c[0] = 0; c[0] <= kMaxCost; ++c[0])
        for (c[1] = 0; c[1] <= kMaxCost; ++c[1]) {
        NeutralLayout top{c, 0, 0};
        place_pair(top, c[0], c[1], true);
        auto [at, fresh] = known.try_emplace({top.cities, top.greeneries});
        if (fresh)
            for (int city = 0; city <= kMaxCost; ++city)
                for (int greenery = 0; greenery <= kMaxCost; ++greenery) {
                    NeutralLayout both = top;
                    place_pair(both, city, greenery, false);
                    at->second.covered[city][greenery] = covered_by(both);
                }
        for (c[2] = 0; c[2] <= kMaxCost; ++c[2])
        for (c[3] = 0; c[3] <= kMaxCost; ++c[3]) {
            bool enough_cards = true;
            for (int cost : c)
                enough_cards &= std::count(c.begin(), c.end(), cost) <= kCardsAtCost[cost];
            if (!enough_cards) continue;
            int covered = at->second.covered[c[2]][c[3]];
            if (covered < lowest) {
                lowest = covered;
                chosen = place_neutrals(c);
            }
        }
        }
        return chosen;
    }();
    return best;
}

}  // namespace mars
