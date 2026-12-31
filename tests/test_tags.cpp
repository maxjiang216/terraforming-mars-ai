// Does a card's own tag count? "Including this" gains count it; requirements
// and the card's own discount or event trigger do not.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/game/cardgame.hpp"
using namespace mars;

static int g_failed = 0;
static void expect(const char* what, int got, int want) {
    std::printf("%-4s %-58s got %d, want %d\n", got == want ? "ok" : "FAIL", what, got, want);
    g_failed += got != want;
}
static int id_of(const char* name) {
    for (size_t i = 0; i < cards().size(); ++i)
        if (!std::strcmp(cards()[i].name, name)) return static_cast<int>(i);
    std::printf("no card %s\n", name);
    std::exit(1);
}
// A rich position with cards in hand and no tags except the corporation's.
static Game rich(Corp corp = Corp::CrediCor) {
    Game g = new_card_game(corp);
    g.research = false;
    g.s.money = 500;
    g.s.hand = 20;
    g.s.energy_prod = 5;
    return g;
}
static bool legal(const Game& g, const char* name) {
    auto m = legal_moves(g);
    return std::find(m.begin(), m.end(), kPlay + id_of(name)) != m.end();
}
static void play_card(Game& g, const char* name) {
    if (!legal(g, name)) std::printf("FAIL %s not playable\n", name), ++g_failed;
    else play(g, kPlay + id_of(name));
}

int main() {
    // Own tag counts.
    { Game g = rich(); play_card(g, "Cartel"); expect("Cartel alone: M€ production", g.s.money_prod, 1); }
    { Game g = rich(Corp::Teractor); play_card(g, "Cartel"); expect("Cartel with Teractor: M€ production", g.s.money_prod, 2); }
    { Game g = rich(); play_card(g, "Power Grid"); expect("Power Grid alone: energy production +", g.s.energy_prod - 5, 1); }
    { Game g = rich(Corp::ThorGate); g.s.energy_prod = 5; play_card(g, "Power Grid"); expect("Power Grid with ThorGate: energy production +", g.s.energy_prod - 5, 2); }
    { Game g = rich(); play_card(g, "Satellites"); expect("Satellites alone: M€ production", g.s.money_prod, 1); }
    { Game g = rich(Corp::PhoboLog); play_card(g, "Satellites"); expect("Satellites with PhoboLog: M€ production", g.s.money_prod, 2); }
    { Game g = rich(); g.s.oxygen = 4; g.tags[Microbe] = 1; play_card(g, "Worms"); expect("Worms as 2nd microbe tag: plant production", g.s.plant_prod, 1); }
    { Game g = rich(); g.s.oxygen = 4; play_card(g, "Worms"); expect("Worms as only microbe tag: plant production", g.s.plant_prod, 0); }
    { Game g = rich(Corp::InterplanetaryCinematics); play_card(g, "Medical Lab"); expect("Medical Lab as 2nd building tag: M€ production", g.s.money_prod, 1); }
    { Game g = rich(); play_card(g, "Medical Lab"); expect("Medical Lab as only building tag: M€ production", g.s.money_prod, 0); }
    { Game g = rich(); int tr = g.s.tr; play_card(g, "Terraforming Ganymede"); expect("Terraforming Ganymede alone: TR", g.s.tr - tr, 1); }
    { Game g = rich(); play_card(g, "Immigrant City"); expect("Immigrant City: M€ production (-2, +1 own city)", g.s.money_prod, -1); }
    { expect("Saturn Systems start with cards: M€ production", new_card_game(Corp::SaturnSystems).s.money_prod, 1);
      expect("Saturn Systems start without cards: M€ production", new_game(Corp::SaturnSystems).money_prod, 1); }
    { Game g = rich(Corp::SaturnSystems); play_card(g, "Miranda Resort"); expect("Saturn + Miranda (Jovian, no Earth): M€ production", g.s.money_prod, 2); }
    // Own tag does not match, or must not count.
    { Game g = rich(); g.s.oxygen = 6; play_card(g, "Insects"); expect("Insects without plant tags: plant production", g.s.plant_prod, 0); }
    { Game g = rich(); g.tags[Power] = 1; expect("Fusion Power with 1 other power tag: playable", legal(g, "Fusion Power"), 0);
      g.tags[Power] = 2; expect("Fusion Power with 2 other power tags: playable", legal(g, "Fusion Power"), 1); }
    { Game g = rich(); g.tags[Science] = 2; expect("AI Central with 2 other science tags: playable", legal(g, "AI Central"), 0); }
    { Game g = rich(); expect("Beam From A Thorium Asteroid, no other Jovian: playable", legal(g, "Beam From A Thorium Asteroid"), 0); }
    { Game g = rich(); play_card(g, "Earth Office"); expect("Earth Office pays its own full price", 500 - g.s.money, 1); }
    { Game g = rich(); play_card(g, "Space Station"); expect("Space Station pays its own full price", 500 - g.s.money, 10); }
    { Game g = rich(); play_card(g, "Business Contacts"); play_card(g, "Cartel"); expect("Cartel after an Earth event: M€ production", g.s.money_prod, 1); }
    // Dominance.
    {
        Game b = rich();
        b.s.temp = 0;
        Game a = b;
        a.s.money += 1;
        expect("more money dominates", dominates(a, b), 1);
        expect("less money does not", dominates(b, a), 0);
        a.s.plants = 0, b.s.plants = 1;
        expect("more money but fewer plants does not", dominates(a, b), 0);
        b.s.plants = 0;
        a.s.temp = 1;
        a.s.tr = b.s.tr;
        expect("hotter without the TR for it does not", dominates(a, b), 0);
        ++a.s.tr;
        expect("hotter with its TR, no maximum crossed", dominates(a, b), 1);
        // Crossing the limit of a card that can still be drawn.
        int limit = 99, card = -1;
        for (size_t i = 0; i < cards().size(); ++i)
            if (cards()[i].max_temp < limit) limit = cards()[i].max_temp, card = static_cast<int>(i);
        std::printf("     coldest limit: %s, step %d\n", cards()[card].name, limit);
        b.s.temp = limit;
        a.s.temp = limit + 1;
        b.s.heat_prod = a.s.heat_prod = 2;
        a.s.heat_prod += 2;
        expect("hotter past a <= requirement does not", dominates(a, b), 0);
        for (size_t i = 0; i < cards().size(); ++i)
            if (cards()[i].max_temp < 99) a.used.set(i), b.used.set(i);
        expect("same, once all such cards are gone", dominates(a, b), 1);
        a.s.temp = 15, b.s.temp = 14;
        expect("hotter across 0 C (bonus ocean) does not", dominates(a, b), 0);
        a.s.temp = b.s.temp;
        ++a.s.oxygen;
        expect("more oxygen alone is not compared", dominates(a, b), 0);
        a.s.oxygen = b.s.oxygen;
        b.used.set(id_of("Comet"));
        expect("event still in the deck dominates", dominates(a, b), 1);
        expect("event already used does not", dominates(b, a), 0);
    }
    { Game g = rich(); play_card(g, "Mohole Area"); bool ocean = false;
      for (int i = 0; i < kSpaces; ++i) ocean |= (g.s.special_tiles & bit(i)) && board()[i].ocean_area;
      expect("Mohole Area is on an ocean space", ocean, 1); }
    { Game g = rich(); g.s.temp = 12; play_card(g, "Artificial Lake"); expect("Artificial Lake: oceans", g.s.oceans, 1);
      expect("Artificial Lake is not on an ocean space", !(g.s.ocean_tiles & (g.s.ocean_tiles - 1)) && board()[__builtin_ctzll(g.s.ocean_tiles)].ocean_area, 0); }
    // Cards added later.
    auto copy = [](Game& g, const char* name) {
        int m = kPlayAlt + id_of(name);
        if (!is_legal(g, m)) return false;
        play(g, m);
        return true;
    };
    auto counter = [](const Game& g, const char* name) { return int(g.counter[id_of(name)]); };
    auto act = [](Game& g, const char* name, int option) {
        int m = kUse + 2 * id_of(name) + option;
        if (!is_legal(g, m)) return false;
        play(g, m);
        return true;
    };
    { Game g = rich(); play_card(g, "Hackers"); expect("Hackers: M€ production", g.s.money_prod, 2); expect("Hackers: energy production", g.s.energy_prod, 4);
      g = rich(); g.s.energy_prod = 0; expect("Hackers without energy production: playable", legal(g, "Hackers"), 0); }
    { Game g = rich(); play_card(g, "Energy Saving"); expect("Energy Saving, two neutral cities: energy production +", g.s.energy_prod - 5, 2);
      play_card(g, "Phobos Space Haven"); int p = g.s.plants; play_card(g, "Greenhouses"); expect("Greenhouses counts an off-map city: plants", g.s.plants - p, 3);
      g.s.oxygen = 5; int m = g.s.money_prod; play_card(g, "Zeppelins"); expect("Zeppelins does not: M€ production", g.s.money_prod - m, 2); }
    { Game g = rich(); play_card(g, "Business Contacts"); play_card(g, "Comet"); int m = g.s.money; play_card(g, "Media Archives"); expect("Media Archives after two events: M€", g.s.money - m, -8 + 2); }
    { Game g = rich(); int h = g.s.hand; play_card(g, "Olympus Conference"); expect("Olympus Conference counts itself: resource", counter(g, "Olympus Conference"), 1);
      play_card(g, "Mars University"); expect("Olympus, second science tag draws: hand", g.s.hand - h, -1); expect("Olympus after the draw: resource", counter(g, "Olympus Conference"), 0); }
    { Game g = rich(); int p = g.s.plants; play_card(g, "Viral Enhancers"); expect("Viral Enhancers counts itself: plants", g.s.plants - p, 1);
      p = g.s.plants; play_card(g, "Nitrite Reducing Bacteria"); expect("Viral adds a microbe to Nitrite (3 + 1)", counter(g, "Nitrite Reducing Bacteria"), 4); expect("... and no plant", g.s.plants - p, 0);
      play_card(g, "Virus"); expect("Viral, Virus event: plants", g.s.plants - p, 1);
      int tr = g.s.tr; expect("Nitrite usable at once", act(g, "Nitrite Reducing Bacteria", 0), 1); expect("Nitrite: TR", g.s.tr - tr, 1);
      play_card(g, "Extreme-Cold Fungus"); expect("Fungus feeds another card", act(g, "Extreme-Cold Fungus", 1), 1); expect("Nitrite after feeding (4 - 3 + 2)", counter(g, "Nitrite Reducing Bacteria"), 3); }
    { Game g = rich(); play_card(g, "Extreme-Cold Fungus"); expect("Fungus with no card to feed", act(g, "Extreme-Cold Fungus", 1), 0);
      int p = g.s.plants; act(g, "Extreme-Cold Fungus", 0); expect("Fungus: plants", g.s.plants - p, 1); }
    { Game g = rich(); expect("Robotic Workforce with nothing to copy", copy(g, "Strip Mine"), 0);
      g.s.energy_prod = 4; play_card(g, "Strip Mine"); int o = g.s.oxygen; expect("copy Strip Mine", copy(g, "Strip Mine"), 1);
      expect("... steel production", g.s.steel_prod, 4); expect("... titanium production", g.s.titanium_prod, 2); expect("... energy production", g.s.energy_prod, 0); expect("... oxygen unchanged", g.s.oxygen - o, 0);
      expect("Robotic Workforce only once", copy(g, "Strip Mine"), 0); }
    { Game g = rich(); g.s.energy_prod = 1; play_card(g, "Corporate Stronghold"); expect("copy needs the energy production", copy(g, "Corporate Stronghold"), 0); }
    { Game g = rich(); play_card(g, "Mining Rights"); int before = g.s.steel_prod + g.s.titanium_prod; expect("copy Mining Rights", copy(g, "Mining Rights"), 1); expect("... metal production", g.s.steel_prod + g.s.titanium_prod - before, 1); }
    { Game g = rich(); play_card(g, "Search For Life"); int v = score(g), m = g.s.money; expect("Search For Life action", act(g, "Search For Life", 0), 1);
      expect("... VP", score(g) - v, 3); expect("... M€", g.s.money - m, -1); expect("... the revealed card is gone", g.used[id_of("Virus")], 1);
      play(g, kPass); play(g, kPass); expect("... not repeated", act(g, "Search For Life", 0), 0); }
    { Game g = rich(); g.s.oxygen = 8; play_card(g, "Herbivores"); play_card(g, "Pets"); play_card(g, "Decomposers");
      g.s.money = 500; play(g, kStandard + int(Action::Greenery)); expect("Herbivores after a greenery", counter(g, "Herbivores"), 2);
      play(g, kStandard + int(Action::City)); expect("Pets after a city", counter(g, "Pets"), 2);
      int tiles = __builtin_popcountll(g.s.special_tiles); play_card(g, "Ecological Zone"); expect("Ecological Zone counts both own tags", counter(g, "Ecological Zone"), 2);
      expect("Ecological Zone: tile", __builtin_popcountll(g.s.special_tiles) - tiles, 1); expect("Decomposers: itself, then two tags", counter(g, "Decomposers"), 3); }
    { Game g = rich(); expect("Sabotage without a use for events: offered", legal(g, "Sabotage"), 0); play_card(g, "Media Group"); int m = g.s.money; play_card(g, "Sabotage"); expect("Sabotage with Media Group: M€", g.s.money - m, 2); }
    { // The setup needs two cards of cost 0 or 1; the other two have plenty to choose from.
      Game g = rich(); play_card(g, "Media Group");
      expect("Indentured Workers: allowed", legal(g, "Indentured Workers"), 1); expect("Dust Seals: allowed", legal(g, "Dust Seals"), 1);
      for (size_t i = 0; i < cards().size(); ++i) if (cards()[i].cost < 2) g.used.set(i);
      for (const char* name : {"Indentured Workers", "Land Claim"}) g.used.reset(id_of(name));
      expect("two cards of cost 0 or 1 left: needed for the setup", legal(g, "Indentured Workers") + legal(g, "Land Claim"), 0);
      expect("... and are the ones set aside", setup_cards(g)[0] == id_of("Indentured Workers") && setup_cards(g)[2] == id_of("Land Claim"), 1);
      g.used.reset(id_of("Sabotage"));
      expect("three left: one can be played", legal(g, "Indentured Workers") + legal(g, "Land Claim") + legal(g, "Sabotage"), 3);
      for (size_t i = 0; i < cards().size(); ++i) if (cards()[i].cost == 3 && i != size_t(id_of("Hackers"))) g.used.set(i);
      expect("last card of cost 3: a card of cost 6 can take its place", legal(g, "Hackers"), 1); }
    return g_failed != 0;
}
