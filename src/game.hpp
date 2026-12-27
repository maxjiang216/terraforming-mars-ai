// Solo Terraforming Mars core: global parameters, resources, production,
// standard projects and tile placement. No project cards yet.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "board.hpp"

namespace mars {

constexpr int kTempSteps = 19;  // -30 C to +8 C in 2 C steps
constexpr int kMaxOxygen = 14;
constexpr int kMaxOceans = 9;
constexpr int kSoloStartTr = 14;

enum class Corp : uint8_t {
    CrediCor, Ecoline, Helion, InterplanetaryCinematics, Inventrix, MiningGuild,
    PhoboLog, TharsisRepublic, ThorGate, Unmi, SaturnSystems, Teractor, Count,
    // Prelude expansion, without cards only (the card engine does not know their
    // abilities). They come after Count because saved nets have one input per
    // corporation below it.
    CheungShingMars = Count, PointLuna, RobinsonIndustries, Vitor, All
};

enum class Action : uint8_t {
    PowerPlant, Asteroid, Aquifer, Greenery, City, ConvertPlants, ConvertHeat,
    UnmiRaiseTr, SellCard, Count,
    // Robinson Industries: 4 M€ raise one of the lowest productions, once per
    // generation. After Count, because the numbers of card moves start there.
    RaiseMoney = Count, RaiseSteel, RaiseTitanium, RaisePlants, RaiseEnergy, RaiseHeat, All
};

struct State {
    int16_t money = 0, heat = 0, plants = 0, energy = 0;
    int16_t steel = 0, titanium = 0, steel_prod = 0, titanium_prod = 0;
    int16_t money_prod = 0, plant_prod = 0, energy_prod = 0, heat_prod = 0;
    uint8_t temp = 0, oxygen = 0, oceans = 0, tr = kSoloStartTr;
    uint8_t hand = 0, generation = 1;
    Mask ocean_tiles = 0, greeneries = 0, cities = 0, neutral_greeneries = 0, neutral_cities = 0;
    Mask special_tiles = 0;  // placed by cards; ours, but neither greenery nor city
    bool tr_raised = false;
    bool unmi_used = false;  // the corporation's action (UNMI, Robinson Industries) was used this generation
    Corp corp = Corp::CrediCor;

    bool terraformed() const {
        return temp == kTempSteps && oxygen == kMaxOxygen && oceans == kMaxOceans;
    }
    int steps_left() const {
        return (kTempSteps - temp) + (kMaxOxygen - oxygen) + (kMaxOceans - oceans);
    }
    bool operator==(const State&) const = default;
};

const char* corp_name(Corp c);
const char* action_name(Action a);

State new_game(Corp corp);
enum class Tile : uint8_t { Ocean, Greenery, City };
// Legal spaces for a tile, and the choice-th most attractive one (-1 if none).
Mask legal_spaces(const State& s, Tile tile);
int ranked_space(const State& s, Tile tile, int choice);
bool places_tile(Action a);
// Applies the action if legal and returns true; otherwise leaves s unchanged.
// For actions that place a tile, choice picks among the ranked spaces and the
// space used is written to *placed. Bonus oceans take the top-ranked space.
bool apply(State& s, Action a, int choice = 0, int* placed = nullptr);
// Places a tile on the top-ranked legal space (or among `allowed` if non-zero),
// with all bonuses. A greenery raises oxygen. Returns false if nowhere is legal.
bool place(State& s, Tile tile, Mask allowed = 0);
void raise_temperature(State& s);
void raise_oxygen(State& s);
void place_ocean(State& s, int choice = 0, int* placed = nullptr);
// Production phase; advances the generation.
void produce(State& s);
// End of game: convert plants to greeneries (no oxygen raise), then score.
// Card points are not modelled yet.
int final_vp(State s);

}  // namespace mars
