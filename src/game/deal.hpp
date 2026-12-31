// The solo game as it is really played: a shuffled deck, known cards in hand, random
// neutral tiles, two corporations to choose from.
//
// Wraps Game (cardgame.hpp), whose hand is anonymous: every card outside the real hand is
// marked as used, so the engine offers only what is held. Cards the engine "draws" become
// a pending draw, settled by reveal(). A position with a pending draw is thus the state
// before the luck, which is what the value net scores.
#pragma once
#include <array>
#include <cstdint>
#include <random>
#include <vector>

#include "cardgame.hpp"

namespace mars {

using CardSet = std::bitset<kMaxCards>;

enum class Phase : uint8_t {
    Reveal,   // cards are about to be turned up: call reveal()
    Choose,   // take up to `keep` of the cards in `offer`, for `price` each
    Discard,  // Mars University: discard a card to draw one, or decline
    Act,      // play cards, use actions, pass
    Over
};

struct Setup {
    std::array<uint8_t, kMaxCards> deck;  // the first four are the neutral setup
    std::array<Corp, 2> corps;
};
Setup shuffle_setup(uint64_t seed);

struct Deal {
    Game g;
    CardSet hand, offer, seen;  // seen: every card turned up so far
    Phase phase = Phase::Reveal;
    uint8_t look = 0, keep = 0, price = 0;  // the pending or open offer
    uint8_t draw = 0;                       // cards still to be drawn into the hand
    bool search = false;                    // Search For Life: the next card is only looked at
    uint8_t university = 0;                 // Mars University discards still allowed
    uint8_t top = 4;                        // next card of the deck
    uint8_t first_actions = 0;              // Inventrix draws, Tharsis places a city after buying

    int8_t capital = -1, commercial = -1;   // spaces of the two tiles that score by their neighbours

    int generation() const { return g.s.generation; }
    bool terraformed() const { return g.s.terraformed(); }
};
constexpr int kLastGeneration = 14;  // the game always lasts this long, won or not

// Points at the end, plants already turned into greeneries. Phase::Over only for a true score.
int deal_vp(const Deal& d);
Mask last_greeneries(const Deal& d);  // where those greeneries go
// The best places for them by trying all (up to three; else as above), and the points then. Slow.
std::pair<int, Mask> best_last_greeneries(const Deal& d);

Deal new_deal(const Setup& setup, Corp corp);
void reveal(Deal& d, const std::array<uint8_t, kMaxCards>& deck);
// Phase::Reveal without knowing the cards: nothing is bought, and a card that is drawn or kept for
// free counts as the 1 M€ it can always be sold for. What works from here works whatever comes up.
void reveal_blank(Deal& d);

// Phase::Choose. Takes the set (a subset of the offer, at most `keep`, affordable).
int most_choices(const Deal& d);
void choose(Deal& d, const CardSet& take);

// Moves of Phase::Act are those of cardgame.hpp, except that selling names the card:
// kSell + card. Phase::Discard: kPass, or kSell + card. Negative moves (below -1): a card or action
// together with the choice of where its microbes or animals go. For cards that offer plants instead,
// the plain move takes the plants.
constexpr int kSell = kMoves;
constexpr int kDealMoves = kSell + kMaxCards;
// With `spots`, a move that places a tile also comes with up to so many (at most 3) other spaces for
// its first tile, chosen for points, room around it and bonus. The plain move uses the engine's space.
// 4: for each kind of bonus the space with most of it and the one with most points; 9: every legal space.
void deal_moves(const Deal& d, std::vector<int>& moves, int spots = 0);
Mask tile_spaces(const Deal& d, int move);  // where the first tile of a legal move (without a space) may go; 0: no tile
constexpr int kChoiceMoves = 1 << 19;  // more than there are negative moves
inline bool is_sale(int move) { return move >= kSell && move < kDealMoves; }
inline int with_space(int move, int space) { return move >= 0 ? move + kDealMoves * (space + 1) : move - kChoiceMoves * (space + 1); }
inline int space_of(int move) { return (move >= 0 ? move / kDealMoves : -move / kChoiceMoves) - 1; }  // -1: the engine's
inline int without_space(int move) { return move >= 0 ? move % kDealMoves : -(-move % kChoiceMoves); }
bool deal_legal(const Deal& d, int move);  // any legal space, not only those deal_moves() offers
Mask deal_spaces(const Deal& d, int move, int* engines = nullptr);  // where the first tile of a legal move may go, and the engine's space; 0: no tile
void deal_play(Deal& d, int move);
std::string deal_move_name(int move);
Payment deal_payment(const Deal& d, int move);

}  // namespace mars
