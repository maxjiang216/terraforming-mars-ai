// Solo game with project cards, under ideal luck.
//
// Cards in hand are anonymous slots (state.hand): a slot is given an identity
// only when it is played, and may become any card not used before. As long as
// the deck is never reshuffled, a deck order dealing exactly those cards exists.
#pragma once
#include <array>
#include <bitset>
#include <string>
#include <vector>

#include "game.hpp"

namespace mars {

enum ResourceId { MC, ST, TI, PL, EN, HE, kResources };
enum TagId { Science, Building, Space_, Plant, Microbe, Animal, CityTag, Earth, Jovian, Power, kTags };
enum class Type : uint8_t { Automated, Active, Event };
enum class TileOn : uint8_t { None, Land, Volcanic, City, Ocean };
enum class Where : uint8_t { Normal, OceanArea, Volcano, Isolated };
enum class Special : uint8_t {
    None, ArtificialLake, IndenturedWorkers, Insulation, MiningRights, MiningArea, NitrogenRich,
    NoctisCity, PowerInfrastructure, SpecialDesign, TerraformingGanymede, UrbanizedArea,
    EcologicalZone, MediaArchives, NoEffect, IndustrialCenter
};

struct CardAction {
    std::array<int, kResources> spend{}, prod{}, stock{};
    int temperature = 0, oxygen = 0, ocean = 0, tr = 0, draw = 0, buy = 0;
    int need_counter = 0, add_counter = 0;
    bool steel_ok = false, titanium_ok = false;
    int feed = 0;         // microbes for another card
    bool reveal = false;  // Search For Life
};

struct Card {
    const char* name = "";
    int cost = 0;
    Type type = Type::Automated;
    std::array<int, kTags> tags{};
    // Requirements; temperature in steps above -30 C.
    int min_temp = 0, max_temp = 99, min_oxygen = 0, max_oxygen = 99, min_oceans = 0, max_oceans = 99;
    std::array<int, kTags> req_tags{};
    int req_greeneries = 0, req_cities = 0;
    bool req_steel_prod = false, req_titanium_prod = false;
    // Effects.
    std::array<int, kResources> prod{}, stock{};
    struct { int resource = 0, tag = 0, per = 0; } tag_prod;
    std::array<int, kResources> city_prod{}, city_stock{};  // per city in play
    bool cities_on_mars = false;                            // ... counting only those on Mars
    int counter = 0;                          // resources it starts with
    int counters_per_vp = 0, counter_vp = 0;  // 1 VP per so many; or a fixed VP for having any
    std::vector<std::array<int, kResources>> alternatives;  // pick one production
    std::array<int, kResources> other_stock{};               // may be taken instead of stock (Hired Raiders)
    int temperature = 0, oxygen = 0, oceans = 0, tr = 0, greenery = 0, city = 0, draw = 0, vp = 0;
    TileOn tile = TileOn::None;
    Where greenery_on = Where::Normal, city_on = Where::Normal;
    bool is_city = false;  // places a city, on Mars or off it
    int discount = 0, discount_tag = -1, steel_value = 0, titanium_value = 0, requirement_slack = 0;
    Special special = Special::None;
    std::vector<CardAction> actions;
};

std::vector<Card> make_cards();
const std::vector<Card>& cards();

constexpr int kMaxCards = 208;
constexpr int kFirstLateCard = 190;  // cards from here on were unknown to the first networks
constexpr int kMaxGeneration = 30;

// Moves are small integers, so a policy can index them.
constexpr int kPass = 0;       // end research, or pass and end the generation
constexpr int kBuy = 1;        // buy one card slot for 3
constexpr int kStandard = 2;   // + Action
constexpr int kPlay = kStandard + static_cast<int>(Action::Count);  // + card
constexpr int kPlayAlt = kPlay + kMaxCards;                          // + card: second option, or (see copies()) Robotic Workforce copying that card
constexpr int kUse = kPlayAlt + kMaxCards;                           // + 2 * card + option
constexpr int kMoves = kUse + 2 * kMaxCards;

struct Game {
    State s;
    std::bitset<kMaxCards> used;     // cards that can no longer be drawn
    std::bitset<kMaxCards> played;   // non-event cards in play
    std::bitset<kMaxCards> acted;    // blue actions used this generation
    std::array<uint8_t, kTags> tags{};
    std::array<uint8_t, kMaxCards> counter{};
    int drawn = 0;       // cards taken from the deck
    int bought = 0;      // bought in the current research phase
    int events = 0, card_vp = 0;
    std::array<uint8_t, 2> mined{};  // resource + 1 raised by Mining Rights, Mining Area
    bool research = true, over = false;
    bool indentured = false, special_design = false;
    // Real cards (src/game/deal.hpp): the setup cards are known, so none need be kept back, and points count.
    bool dealt = false;

    bool won() const { return over && s.terraformed(); }
};

// True if kPlayAlt + id means "Robotic Workforce copying id", not a second option.
bool copies(int id);
Game new_card_game(Corp corp);
// How the engine pays for a legal card or card action. metal: it takes steel or titanium that you hold.
struct Payment { int money = 0, steel = 0, titanium = 0, heat = 0; bool metal = false; };
Payment payment(const Game& g, int move);
std::vector<int> legal_moves(const Game& g);
void legal_moves(const Game& g, std::vector<int>& moves);
// Same answer as looking for the move in legal_moves(), but much cheaper.
bool is_legal(const Game& g, int move);
// True if a is never worse to be in than b: same cards, tiles and parameters,
// and at least as much of every resource, production, TR and card in hand.
bool at_least(const Game& a, const Game& b);
// Like at_least, but a may also have used fewer events (they can still be
// drawn) and be ahead on temperature, provided it already holds the TR and heat
// production of those steps and no unused card with a maximum temperature is
// lost. From a, copying b's moves then never does worse.
bool dominates(const Game& a, const Game& b);
// Applies a move from legal_moves().
void play(Game& g, int move);
int score(const Game& g);  // VP at the end of the game
// Four unused cards that the neutral setup can have discarded, in the order of
// NeutralLayout::costs; -1 if there are none.
std::array<int, 4> setup_cards(const Game& g);
std::string move_name(int move);

}  // namespace mars
