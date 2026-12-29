// Two players, real rules: base set or Corporate Era, no draft. Rules follow the rulebook.
//
// One position is one plain block of memory (Duel), cheap to copy, compare and hash. What nobody
// can know (the order of the deck) is kept apart in Table, so a search cannot see it. A position
// does hold both hands; anything that chooses a move for a player must use only the number of
// cards in the other one (tests/test_duel.cpp checks that for the net's inputs).
//
// A turn is taken in small steps: an action, then a space for each tile it places, and so on.
// phase() says what comes next. A step that turns up cards stops at Phase::Reveal.
#pragma once
#include <array>
#include <span>
#include <bit>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "cardgame.hpp"

namespace mars::duel {

struct Bits {
    std::array<uint64_t, 4> w{};
    bool operator[](int i) const { return w[i >> 6] >> (i & 63) & 1; }
    void set(int i) { w[i >> 6] |= uint64_t{1} << (i & 63); }
    void reset(int i) { w[i >> 6] &= ~(uint64_t{1} << (i & 63)); }
    int count() const { return std::popcount(w[0]) + std::popcount(w[1]) + std::popcount(w[2]) + std::popcount(w[3]); }
    bool any() const { return w[0] | w[1] | w[2] | w[3]; }
    Bits operator|(const Bits& o) const { Bits r; for (int k = 0; k < 4; ++k) r.w[k] = w[k] | o.w[k]; return r; }
    Bits operator&(const Bits& o) const { Bits r; for (int k = 0; k < 4; ++k) r.w[k] = w[k] & o.w[k]; return r; }
    Bits minus(const Bits& o) const { Bits r; for (int k = 0; k < 4; ++k) r.w[k] = w[k] & ~o.w[k]; return r; }
    bool operator==(const Bits&) const = default;
    template <class F> void each(F f) const {
        for (int k = 0; k < 4; ++k)
            for (uint64_t m = w[k]; m; m &= m - 1) f(k * 64 + std::countr_zero(m));
    }
};

constexpr int kHolders = 20;     // cards that hold resources have a slot each (holder_slot)
constexpr int kActionCards = 64;
constexpr int kNoCorp = 12;
constexpr int kLastGeneration = 30;  // safety: the game is scored as it stands
int holder_slot(int card);       // -1: holds nothing
int holder_card(int slot);       // -1: slot not in use
int action_slot(int card);       // -1: no action
int action_card(int slot);
const Bits& base_cards();        // the 137 cards without Corporate Era
const Bits& all_cards();

struct Side {
    Bits hand, played, events;   // events: played, so out of the deck for good
    Mask green = 0, city = 0, special = 0, claim = 0;  // claim: Land Claim, only we may build there
    uint64_t acted = 0;          // by action_slot
    std::array<int16_t, kResources> stock{}, prod{};
    int16_t tr = 20, card_vp = 0;
    std::array<uint8_t, kHolders> counter{};
    std::array<uint8_t, kTags> tags{};
    uint8_t corp = kNoCorp, off_cities = 0;  // cities away from Mars
    uint8_t tr_raised = 0, corp_used = 0, indentured = 0, special_design = 0, passed = 0, first_action = 0;
    int8_t capital = -1, commercial = -1;    // spaces of the tiles that score by their neighbours
    std::array<uint8_t, 2> mined{};          // resource + 1 raised by Mining Rights, Mining Area
    std::array<uint8_t, 2> spare{};
    int n_events() const { return events.count(); }
    int n_cities() const { return std::popcount(city) + off_cities; }
    bool operator==(const Side&) const = default;
};
static_assert(std::has_unique_object_representations_v<Side>);

enum class Spot : uint8_t {
    None, Ocean, Greenery, City, SeaGreenery, IsolatedCity, Urbanized, Capital, Land, Commercial, Isolated,
    Volcano, Sea, LandOcean, EcoZone, Industrial, MiningRights, MiningArea, Claim, FloodOcean
};
enum class Phase : uint8_t { Research, Place, Discard, Reveal, Choose, Act, Over };
enum Milestone { Terraformer, Mayor, Gardener, Builder, Planner };
enum Award { Landlord, Banker, Scientist, Thermalist, Miner };

// Seats at the table, fixed when built: 2 for two-player games (build/duel), 5 for 2 to 5 players (build/table).
#ifndef SEATS
#define SEATS 2
#endif
constexpr int kSeats = SEATS;

struct Duel {
    std::array<Side, kSeats> p;       // those past n() stay empty
    std::array<Bits, kSeats> gone;    // cards this player saw go to the discard pile since it was last shuffled
    Bits offer;                  // turned up for the player to move, who may take some
    Mask ocean = 0;
    uint8_t temp = 0, oxygen = 0, oceans = 0, generation = 1;
    uint8_t turn = 0, left = 2, starter = 0, corporate = 0;  // left: actions left in this turn
    std::array<uint8_t, 5> milestone{}, award{};             // player + 1 who claimed or funded it
    uint8_t to_buy = 3, over = 0;                            // to_buy: players who have not bought yet, as bits
    uint8_t draw = 0, look = 0, keep = 0, price = 0, search = 0, university = 0;
    std::array<uint8_t, 6> spots{};                          // tiles still to be placed, in order (Spot)
    uint8_t players = 2;
    std::array<uint8_t, 7> spare{};
    int n() const { return kSeats == 2 ? 2 : players; }
    int after(int player) const { return player + 1 == n() ? 0 : player + 1; }  // to the left
    std::span<Side> sides() { return {p.data(), static_cast<size_t>(n())}; }
    std::span<const Side> sides() const { return {p.data(), static_cast<size_t>(n())}; }
    bool others_passed(int me) const { for (int q = 0; q < n(); ++q) if (q != me && !p[q].passed) return false; return true; }
    bool terraformed() const { return temp == kTempSteps && oxygen == kMaxOxygen && oceans == kMaxOceans; }
    int steps_left() const { return (kTempSteps - temp) + (kMaxOxygen - oxygen) + (kMaxOceans - oceans); }
    bool operator==(const Duel&) const = default;
};
static_assert(std::has_unique_object_representations_v<Duel>);
uint64_t hash_of(const Duel& d);

enum class Kind : uint8_t {
    Pass, EndTurn, Project, Plants, Heat, Unmi, Sell, Claim, Fund, Play, Use, Place, Discard, First
};
enum Project : uint8_t { PowerPlantProject, AsteroidProject, AquiferProject, GreeneryProject, CityProject };
constexpr uint8_t kNoCard = 255;
constexpr uint8_t kAllMetal = 15;
struct Move {
    Kind kind = Kind::Pass;
    uint8_t id = 0;       // card, project, milestone, award or space; Discard: kNoCard declines
    uint8_t option = 0;   // of a card or an action
    uint8_t a = kNoCard;  // card that gets the microbes, is copied, or is robbed
    uint8_t b = kNoCard;  // card that gets the animals or other resources
    uint8_t target = kNoCard;  // with three or more players: whom it hits
    uint8_t save = 0;          // metal not paid with though it could be, M€ instead: steel, and titanium * 16; kAllMetal: none is used
    bool operator==(const Move&) const = default;
};

Phase phase(const Duel& d);
void moves(const Duel& d, std::vector<Move>& out);  // Place, Discard and Act; for the player to move
void play(Duel& d, const Move& m);
std::string name(const Move& m);
struct Payment { int money = 0, steel = 0, titanium = 0, heat = 0; };
Payment payment(const Duel& d, const Move& m);   // what the player to move pays with (not what an action spends besides)
std::string note(const Duel& d, const Move& m);  // for a person: the option taken, and what to pay with where there is a choice

Mask spaces(const Duel& d, int player, Spot spot);  // where the tile may go
// Phase::Choose: takes a subset of the offer.
int most_choices(const Duel& d);
void choose(Duel& d, const Bits& take);

int milestone_progress(const Duel& d, int player, int which);  // against milestone_goal()
int milestone_goal(int which);
int award_standing(const Duel& d, int player, int which);
int claimed(const Duel& d);
int funded(const Duel& d);
// Where they come from: TR, greeneries, cities, cards (and special tiles), milestones, awards.
std::array<int, 6> point_parts(const Duel& d, int player);
int points(const Duel& d, int player);  // as if the game ended now (plants stay plants)
// The best of the others, by points and then money; and points ahead of them.
int rival(const Duel& d, int player);
int rival(const Duel& d, int player, std::array<int, kSeats>& opponent_points);
int margin(const Duel& d, int player);
// Of a finished game: 1 for the first place, 0 for any other, shared where points and money are the same.
double result(const Duel& d, int player);
int cities_in_play(const Duel& d, bool on_mars);

int steel_value(const Side& s);
int titanium_value(const Side& s);
int slack(const Side& s);
int price(const Side& s, int card);
bool requirements(const Duel& d, int player, int card, int slack);  // the printed ones
int award_points(const Duel& d, int player, int which);  // funded or not: 5 for the first, 2 for the second if there are more than two players
int plants_removed(int card);  // by the event, from another player

// The deck, which no player sees.
struct Table {
    std::vector<uint8_t> deck, discard;
    std::mt19937_64 rng;
    std::array<std::array<uint8_t, 2>, kSeats> corps;
    int shuffles = 0;
    Table(uint64_t seed, bool corporate);
    int next(Duel& d);  // -1: no card left anywhere
};
// Before the first generation: nobody has a corporation yet.
Duel new_duel(bool corporate, int players = 2);
void take_corporation(Duel& d, int player, int corp);
// Research: the player keeps `take` of `offered` for 3 M€ each; the rest is discarded.
void buy(Duel& d, int player, const Bits& offered, const Bits& take);
int most_bought(const Duel& d, int player);
// Phase::Reveal: turns up the cards. Cards nobody keeps go on the table's discard pile.
void reveal(Duel& d, Table& t);
void check(const Duel& d);  // aborts on an impossible position

}  // namespace mars::duel
