// Tharsis map. Spaces are numbered 0..60 in reading order; sets are bitmasks.
#pragma once
#include <array>
#include <cstdint>

namespace mars {

constexpr int kSpaces = 61;
using Mask = uint64_t;

struct Space {
    int row, x;
    bool ocean_area, volcanic, noctis;
    int plants, steel, titanium, cards;  // placement bonus
    std::array<int, 6> around;           // clockwise from top-left, -1 if off map
    Mask neighbours;
};

extern const std::array<Space, kSpaces> kBoard;
inline const std::array<Space, kSpaces>& board() { return kBoard; }

constexpr Mask bit(int i) { return Mask{1} << i; }

// Solo setup: the four neutral tiles are fixed by the costs of four discarded
// cards (city, greenery from the top; city, greenery from the bottom).
struct NeutralLayout {
    std::array<int, 4> costs;
    Mask cities, greeneries;
};
NeutralLayout place_neutrals(const std::array<int, 4>& costs);
// The layout reachable with real card costs that covers the least bonus value.
const NeutralLayout& best_neutral_layout();

}  // namespace mars
