"""Independent audit of a line found by the search.

Usage: build/trace lines/x.txt | python3 tools/check_line.py

Rules, map and card effects are written here from the rulebook and the card
texts, sharing nothing with the engine. From the engine we take only the moves
and the spaces its tiles went to. Every step is recomputed and compared, tile
placement is checked, and an explicit deck order is produced. Only the cards in
CARDS are known; an unknown card stops the audit.
"""
import json
import re
import sys
from pathlib import Path

MC, ST, TI, PL, EN, HE = range(6)
RES = ["M€", "steel", "titanium", "plants", "energy", "heat"]

# ------------------------------------------------------------------ Tharsis map
# w ocean area, v volcano, n Noctis; s steel, t titanium, p plant, c card.
MAP = """
ss wss - wc w
- vs - - - wcc
vc - - - - - s
vpt p p p pp p p wpp
vpp pp npp wpp wpp wpp pp pp pp
p pp p p p wp wp wp
- - - - - p -
ss - c c - t
s ss - - wtt
"""
SPACES, COORD = [], []
for r, row in enumerate(MAP.split("\n")[1:10]):
    cells = row.split()
    assert len(cells) == 9 - abs(r - 4)
    for i, cell in enumerate(cells):
        SPACES.append(cell)
        # axial coordinates
        COORD.append((i + max(0, 4 - r) - 4, r - 4))
AT = {c: i for i, c in enumerate(COORD)}
# clockwise from top left
AROUND = [[AT.get((q + dq, r + dr)) for dq, dr in
           ((0, -1), (1, -1), (1, 0), (0, 1), (-1, 1), (-1, 0))] for q, r in COORD]
NEAR = [{j for j in a if j is not None} for a in AROUND]
is_ocean = lambda i: "w" in SPACES[i]
is_volcano = lambda i: "v" in SPACES[i]
is_noctis = lambda i: "n" in SPACES[i]


# ----------------------------------------------------------------------- cards
def card(cost, tags="", event=False, **kw):
    return dict(cost=cost, tags=tags.split(), event=event, **kw)


CARDS = {
    "Media Group": card(6, "earth"),
    "Giant Ice Asteroid": card(36, "space", True, temp=2, ocean=2),
    "Convoy From Europa": card(15, "space", True, ocean=1, draw=(1, 1)),
    "Technology Demonstration": card(5, "science space", True, draw=(2, 2)),
    "Hired Raiders": card(1, "", True, stock={ST: 2}),
    "Nuclear Zone": card(10, "earth", temp=2, tile="land", vp=-2),
    "Lava Flows": card(18, "", True, temp=2, tile="volcano"),
    "Earth Office": card(1, "earth"),
    "Business Contacts": card(7, "earth", True, draw=(4, 2)),
    "Sponsors": card(6, "earth", prod={MC: 2}),
    "Cartel": card(8, "earth", prod_per_tag=(MC, "earth")),
    "Mining Area": card(4, "building", tile="mining"),
    "Ice Asteroid": card(23, "space", True, ocean=2),
    "Flooding": card(7, "", True, ocean=1, vp=-1),
    "Algae": card(10, "plant", min_ocean=5, stock={PL: 1}, prod={PL: 2}),
    "Kelp Farming": card(17, "plant", min_ocean=6, stock={PL: 2}, prod={MC: 2, PL: 3}, vp=1),
    "Nitrophilic Moss": card(8, "plant", min_ocean=3, stock={PL: -2}, prod={PL: 2}),
    "Optimal Aerobraking": card(7, "space"),
    "Nitrogen-Rich Asteroid": card(31, "space", True, temp=1, tr=2, nitrogen=True),
    "Imported GHG": card(7, "earth space", True, stock={HE: 3}, prod={HE: 1}),
    "Imported Hydrogen": card(16, "earth space", True, stock={PL: 3}, ocean=1),
    "Towing A Comet": card(23, "space", True, stock={PL: 2}, oxygen=1, ocean=1),
    "Deimos Down": card(31, "space", True, stock={ST: 4}, temp=3),
    "Bushes": card(10, "plant", min_celsius=-10, stock={PL: 2}, prod={PL: 2}),
    "Investment Loan": card(3, "earth", True, stock={MC: 10}, prod={MC: -1}),
    "Insects": card(9, "microbe", min_oxygen=6, prod_per_tag=(PL, "plant")),
    "Big Asteroid": card(27, "space", True, stock={TI: 4}, temp=2),
    "Comet": card(21, "space", True, temp=1, ocean=1),
    "Local Heat Trapping": card(1, "", True, stock={HE: -5, PL: 4}),
    "Mangrove": card(12, "plant", min_celsius=4, tile="mangrove", vp=1),
    "Invention Contest": card(2, "science", True, draw=(3, 1)),
    "Deep Well Heating": card(13, "power building", temp=1, prod={EN: 1}),
    "Arctic Algae": card(12, "plant", max_celsius=-12, stock={PL: 1}),
    "Asteroid": card(14, "space", True, stock={TI: 2}, temp=1),
    "Restricted Area": card(11, "science", tile="land", action=dict(pay=2, draw=(1, 1))),
    "Import of Advanced GHG": card(9, "earth space", True, prod={HE: 2}),
    "Bribed Committee": card(7, "earth", True, tr=2, vp=-2),
    "Trees": card(13, "plant", min_celsius=-4, stock={PL: 1}, prod={PL: 3}, vp=1),
    "Farming": card(16, "plant", min_celsius=4, stock={PL: 2}, prod={MC: 2, PL: 2}, vp=2),
    "Imported Nitrogen": card(23, "earth space", True, stock={PL: 4}, tr=1),
    "Decomposers": card(5, "microbe", min_oxygen=3),
    "Ecological Zone": card(12, "animal plant", greeneries=1, tile="ecological"),
    "Energy Saving": card(15, "power", per_city=dict(prod=EN)),
    "Extreme-Cold Fungus": card(13, "microbe", max_celsius=-10, action=dict(stock={PL: 1}), second=dict(feed=2)),
    "Greenhouses": card(6, "plant building", per_city=dict(stock=PL)),
    "Hackers": card(3, "", prod={EN: -1, MC: 2}, vp=-1),
    "Herbivores": card(12, "animal", min_oxygen=8, counter=1),
    "Land Claim": card(1, "", True),
    "Mars University": card(8, "science building", vp=1),
    "Media Archives": card(8, "earth", per_event=True),
    "Olympus Conference": card(10, "science earth building", vp=1),
    "Pets": card(10, "earth animal", counter=1),
    "Robotic Workforce": card(9, "science"),
    "Sabotage": card(1, "", True),
    "Search For Life": card(3, "science", max_oxygen=6, action=dict(pay=1, reveal=True)),
    "Viral Enhancers": card(9, "science microbe"),
    "Virus": card(1, "microbe", True),
    "Zeppelins": card(13, "", min_oxygen=5, per_city=dict(prod=MC, mars=True), vp=1),
    "Nitrite Reducing Bacteria": card(11, "microbe", counter=3, action=dict(remove=3, tr=1), second=dict(add=1)),
    "Regolith Eaters": card(13, "science microbe", action=dict(remove=2, oxygen=1), second=dict(add=1)),
    "GHG Producing Bacteria": card(8, "science microbe", min_oxygen=4, action=dict(remove=2, temp=1), second=dict(add=1)),
    "AI Central": card(21, "science building", science=3, prod={EN: -1}, vp=1, action=dict(draw=(2, 2))),
    "Anti-Gravity Technology": card(14, "science", science=7, vp=3, off=(2, None)),
    "Carbonate Processing": card(6, "building", prod={EN: -1, HE: 3}),
    "Corporate Stronghold": card(11, "city building", prod={EN: -1, MC: 3}, tile="city", vp=-2),
    "Development Center": card(11, "science building", action=dict(stock={EN: -1}, draw=(1, 1))),
    "Heather": card(6, "plant", min_celsius=-14, prod={PL: 1}, stock={PL: 1}),
    "Lagrange Observatory": card(9, "science space", draw=(1, 1), vp=1),
    "Large Convoy": card(36, "earth space", True, ocean=1, draw=(2, 2), stock={PL: 5}, vp=2),
    "Lichen": card(7, "plant", min_celsius=-24, prod={PL: 1}),
    "Mass Converter": card(8, "science power", science=5, prod={EN: 6}, off=(2, "space")),
    "Methane From Titan": card(28, "jovian space", min_oxygen=2, prod={HE: 2, PL: 2}, vp=2),
    "Mining Expedition": card(12, "", True, oxygen=1, stock={ST: 2}),
    "Miranda Resort": card(12, "jovian space", prod_per_tag=(MC, "earth"), vp=1),
    "Mohole Area": card(20, "building", prod={HE: 4}, tile="ocean space"),
    "Noctis City": card(18, "city building", prod={EN: -1, MC: 3}, tile="noctis"),
    "Ore Processor": card(13, "building", action=dict(stock={EN: -4, TI: 1}, oxygen=1)),
    "Plantation": card(15, "plant", science=2, tile="greenery"),
    "Protected Valley": card(23, "plant building", prod={MC: 2}, tile="mangrove"),
    "Quantum Extractor": card(13, "science power", science=4, prod={EN: 4}, off=(2, "space")),
    "Research": card(11, "science science", draw=(2, 2), vp=1),
    "Strip Mine": card(25, "building", prod={EN: -2, ST: 2, TI: 1}, oxygen=2),
    "Earth Catapult": card(23, "earth", off=(2, None), vp=2),
    "Beam From A Thorium Asteroid": card(32, "jovian space power", jovian=1, prod={EN: 3, HE: 3}, vp=1),
    "Acquired Company": card(10, "earth", prod={MC: 3}),
    "Artificial Lake": card(15, "building", min_celsius=-6, tile="lake", vp=1),
    "Industrial Center": card(4, "building", tile="beside city", action=dict(pay=7, prod={ST: 1})),
    "Open City": card(23, "city building", min_oxygen=12, prod={EN: -1, MC: 4}, stock={PL: 2}, tile="city", vp=1),
    "Satellites": card(10, "space", prod_per_tag=(MC, "space")),
    "Soletta": card(35, "space", prod={HE: 7}),
    "Adaptation Technology": card(12, "science", slack=2, vp=1),
    "Adapted Lichen": card(9, "plant", prod={PL: 1}),
    "Advanced Alloys": card(9, "science", metal=1),
    "Advanced Ecosystems": card(11, "plant microbe animal", plant=1, microbe=1, animal=1, vp=3),
    "Aerobraked Ammonia Asteroid": card(26, "space", True, prod={HE: 3, PL: 1}),
    "Ants": card(9, "microbe", min_oxygen=4),
    "Aquifer Pumping": card(18, "building", action=dict(pay=8, metal="building", ocean=1)),
    "ArchaeBacteria": card(6, "microbe", max_celsius=-18, prod={PL: 1}),
    "Artificial Photosynthesis": card(12, "science", prod={EN: 2}, other_prod={PL: 1}),
    "Asteroid Mining": card(30, "jovian space", prod={TI: 2}, vp=2),
    "Asteroid Mining Consortium": card(13, "jovian", needs_prod=TI, prod={TI: 1}, vp=1),
    "Biomass Combustors": card(4, "power building", min_oxygen=6, prod={EN: 2}, vp=-1),
    "Birds": card(10, "animal", min_oxygen=13),
    "Black Polar Dust": card(15, "", ocean=1, prod={MC: -2, HE: 3}),
    "Breathing Filters": card(11, "science", min_oxygen=7, vp=2),
    "Building Industries": card(6, "building", prod={EN: -1, ST: 2}),
    "Business Network": card(4, "earth", prod={MC: -1}, action=dict(pay=3, draw=(1, 1))),
    "Callisto Penal Mines": card(24, "jovian space", prod={MC: 3}, vp=2),
    "Capital": card(26, "city building", min_ocean=4, prod={EN: -2, MC: 5}, tile="city"),
    "Caretaker Contract": card(3, "", min_celsius=0, action=dict(stock={HE: -8}, tr=1)),
    "CEO's Favorite Project": card(1, "", True),
    "Cloud Seeding": card(11, "", min_ocean=3, prod={MC: -1, PL: 2}),
    "Colonizer Training Camp": card(8, "jovian building", max_oxygen=5, vp=2),
    "Commercial District": card(16, "building", prod={EN: -1, MC: 4}, tile="land"),
    "Cupola City": card(16, "city building", max_oxygen=9, prod={EN: -1, MC: 3}, tile="city"),
    "Designed Microorganisms": card(16, "science microbe", max_celsius=-14, prod={PL: 2}),
    "Domed Crater": card(24, "city building", max_oxygen=7, prod={EN: -1, MC: 3}, stock={PL: 3}, tile="city", vp=1),
    "Dust Seals": card(2, "", max_ocean=3, vp=1),
    "Electro Catapult": card(17, "building", max_oxygen=8, prod={EN: -1}, vp=1,
                             action=dict(stock={PL: -1, MC: 7}), second=dict(stock={ST: -1, MC: 7})),
    "Energy Tapping": card(3, "power", prod={EN: 1}, vp=-1),
    "Eos Chasma National Park": card(16, "plant building", min_celsius=-12, stock={PL: 3}, prod={MC: 2}, vp=1),
    "Equatorial Magnetizer": card(11, "building", action=dict(prod={EN: -1}, tr=1)),
    "Fish": card(9, "animal", min_celsius=2),
    "Food Factory": card(12, "building", prod={PL: -1, MC: 4}, vp=1),
    "Fuel Factory": card(6, "building", prod={EN: -1, TI: 1, MC: 1}),
    "Fueled Generators": card(1, "power building", prod={MC: -1, EN: 1}),
    "Fusion Power": card(14, "science power building", power=2, prod={EN: 3}),
    "Ganymede Colony": card(20, "jovian space city", tile="off map"),
    "Gene Repair": card(12, "science", science=3, prod={MC: 2}, vp=2),
    "Geothermal Power": card(11, "power building", prod={EN: 2}),
    "GHG Factories": card(11, "building", prod={EN: -1, HE: 4}),
    "Giant Space Mirror": card(17, "power space", prod={EN: 3}),
    "Grass": card(11, "plant", min_celsius=-16, prod={PL: 1}, stock={PL: 3}),
    "Great Dam": card(12, "power building", min_ocean=4, prod={EN: 2}, vp=1),
    "Great Escarpment Consortium": card(6, "", needs_prod=ST, prod={ST: 1}),
    "Heat Trappers": card(6, "power building", prod={EN: 1}, vp=-1),
    "Ice Cap Melting": card(5, "", True, min_celsius=2, ocean=1),
    "Immigrant City": card(13, "city building", prod={EN: -1, MC: -2}, tile="city"),
    "Immigration Shuttles": card(31, "earth space", prod={MC: 5}),
    "Indentured Workers": card(0, "", True, vp=-1),
    "Industrial Microbes": card(12, "microbe building", prod={EN: 1, ST: 1}),
    "Insulation": card(2, "", insulation=True),
    "Interstellar Colony Ship": card(24, "earth space", True, science=5, vp=4),
    "Inventors' Guild": card(9, "science", action=dict(pay=3, draw=(1, 1))),
    "Io Mining Industries": card(41, "jovian space", prod={TI: 2, MC: 2}),
    "Ironworks": card(11, "building", action=dict(stock={EN: -4, ST: 1}, oxygen=1)),
    "Lake Marineris": card(18, "", min_celsius=0, ocean=2, vp=2),
    "Lightning Harvest": card(8, "power", science=3, prod={EN: 1, MC: 1}, vp=1),
    "Livestock": card(13, "animal", min_oxygen=9, prod={PL: -1, MC: 2}),
    "Lunar Beam": card(13, "earth power", prod={MC: -2, HE: 2, EN: 2}),
    "Magnetic Field Dome": card(5, "building", prod={EN: -2, PL: 1}, tr=1),
    "Magnetic Field Generators": card(20, "building", prod={EN: -4, PL: 2}, tr=3),
    "Martian Rails": card(13, "building"),
    "Medical Lab": card(13, "science building", prod_per_tag=(MC, "building", 2), vp=1),
    "Micro-Mills": card(3, "", prod={HE: 1}),
    "Mine": card(4, "building", prod={ST: 1}),
    "Mineral Deposit": card(5, "", True, stock={ST: 5}),
    "Mining Rights": card(9, "building", tile="mining rights"),
    "Moss": card(4, "plant", min_ocean=3, stock={PL: -1}, prod={PL: 1}),
    "Natural Preserve": card(9, "science building", max_oxygen=4, prod={MC: 1}, tile="alone", vp=1),
    "Noctis Farming": card(10, "plant building", min_celsius=-20, prod={MC: 1}, stock={PL: 2}, vp=1),
    "Nuclear Power": card(10, "power building", prod={MC: -2, EN: 3}),
    "Permafrost Extraction": card(8, "", True, min_celsius=-8, ocean=1),
    "Peroxide Power": card(7, "power building", prod={MC: -1, EN: 2}),
    "Phobos Space Haven": card(25, "space city", prod={TI: 1}, tile="off map", vp=3),
    "Physics Complex": card(12, "science building"),
    "Power Grid": card(18, "power", prod_per_tag=(EN, "power")),
    "Power Infrastructure": card(4, "power building", action=dict(sell_energy=True)),
    "Power Plant": card(4, "power building", prod={EN: 1}),
    "Power Supply Consortium": card(5, "power", power=2, prod={EN: 1}),
    "Predators": card(14, "animal", min_oxygen=11),
    "Protected Habitats": card(5, ""),
    "Rad-Chem Factory": card(8, "building", prod={EN: -1}, tr=2),
    "Rad-Suits": card(6, "", cities=2, prod={MC: 1}, vp=1),
    "Release of Inert Gases": card(14, "", True, tr=2),
    "Research Outpost": card(18, "science city building", off=(1, None), tile="city alone"),
    "Rover Construction": card(8, "building", vp=1),
    "Security Fleet": card(12, "space"),
    "Shuttles": card(10, "space", min_oxygen=5, prod={EN: -1, MC: 2}, off=(2, "space"), vp=1),
    "Small Animals": card(6, "animal", min_oxygen=6),
    "Soil Factory": card(9, "building", prod={EN: -1, PL: 1}, vp=1),
    "Solar Power": card(11, "power building", prod={EN: 1}, vp=1),
    "Solar Wind Power": card(11, "science space power", prod={EN: 1}, stock={TI: 2}),
    "Space Elevator": card(27, "space building", prod={TI: 1}, action=dict(stock={ST: -1, MC: 5}), vp=2),
    "Space Mirrors": card(3, "power space", action=dict(pay=7, prod={EN: 1})),
    "Space Station": card(10, "space", off=(2, "space"), vp=1),
    "Special Design": card(4, "science", True),
    "Standard Technology": card(6, "science"),
    "Steelworks": card(15, "building", action=dict(stock={EN: -4, ST: 2}, oxygen=1)),
    "Subterranean Reservoir": card(11, "", True, ocean=1),
    "Symbiotic Fungus": card(4, "microbe", min_celsius=-14),
    "Tardigrades": card(4, "microbe"),
    "Tectonic Stress Power": card(18, "power building", science=2, prod={EN: 3}, vp=1),
    "Terraforming Ganymede": card(33, "jovian space", tr_per_tag="jovian", vp=2),
    "Titanium Mine": card(7, "building", prod={TI: 1}),
    "Toll Station": card(12, "space"),
    "Trans-Neptune Probe": card(6, "science space", vp=1),
    "Tundra Farming": card(16, "plant", min_celsius=-6, prod={PL: 1, MC: 2}, stock={PL: 1}, vp=2),
    "Underground City": card(18, "city building", prod={EN: -2, ST: 2}, tile="city"),
    "Underground Detonations": card(6, "building", action=dict(pay=10, prod={HE: 2})),
    "Urbanized Area": card(10, "city building", prod={EN: -1, MC: 2}, tile="between cities"),
    "Vesta Shipyard": card(15, "jovian space", prod={TI: 1}, vp=1),
    "Water Import From Europa": card(25, "jovian space", action=dict(pay=12, metal="space", ocean=1)),
    "Water Splitting Plant": card(12, "building", min_ocean=2, action=dict(stock={EN: -3}, oxygen=1)),
    "Wave Power": card(8, "power", min_ocean=3, prod={EN: 1}, vp=1),
    "Windmills": card(6, "power building", min_oxygen=7, prod={EN: 1}, vp=1),
    "Worms": card(8, "microbe", min_oxygen=4, prod_per_tag=(PL, "microbe", 2)),
    "Tropical Resort": card(13, "building", prod={MC: 3, HE: -2}, vp=2),
}

# Starting stock and production, and tags. Special abilities are in the rules below.
CORPS = {
    "CrediCor": dict(stock={MC: 57}),
    "Ecoline": dict(stock={MC: 36, PL: 3}, prod={PL: 2}, tags=["plant"]),
    "Helion": dict(stock={MC: 42}, prod={HE: 3}, tags=["space"]),
    "Interplanetary Cinematics": dict(stock={MC: 30, ST: 20}, tags=["building"]),
    "Inventrix": dict(stock={MC: 45}, hand=3, tags=["science"]),
    "Mining Guild": dict(stock={MC: 30, ST: 5}, prod={ST: 1}, tags=["building", "building"]),
    "PhoboLog": dict(stock={MC: 23, TI: 10}, tags=["space"]),
    "Tharsis Republic": dict(stock={MC: 40}, prod={MC: 2}, tags=["building"]),
    "ThorGate": dict(stock={MC: 48}, prod={EN: 1}, tags=["power"]),
    "United Nations Mars Initiative": dict(stock={MC: 40}, tags=["earth"]),
    "Saturn Systems": dict(stock={MC: 42}, prod={TI: 1, MC: 1}, tags=["jovian"]),
    "Teractor": dict(stock={MC: 60}, tags=["earth"]),
    # Prelude expansion, without cards only.
    "Cheung Shing MARS": dict(stock={MC: 44}, prod={MC: 3}, tags=["building"]),
    "Point Luna": dict(stock={MC: 38}, prod={TI: 1}, hand=1, tags=["space", "earth"]),
    "Robinson Industries": dict(stock={MC: 47}),
    "Vitor": dict(stock={MC: 45 + 3}, tags=["earth"]),
}


class Problem(Exception):
    pass


def need(ok, text):
    if not ok:
        raise Problem(text)


class Audit:
    def __init__(self, corp, start, cardless=False):
        need(corp in CORPS, f"corporation {corp} not covered")
        self.corp = corp
        about = CORPS[corp]
        self.stock = [about.get("stock", {}).get(r, 0) for r in range(6)]
        self.prod = [about.get("prod", {}).get(r, 0) for r in range(6)]
        self.tags = list(about.get("tags", []))
        self.cardless, self.done, self.unmi_used = cardless, False, False
        self.celsius, self.oxygen, self.oceans, self.tr, self.gen = -30, 0, 0, 14, 1
        self.vp = 0
        self.tiles = {}  # space -> kind
        for kind in ("neutral_city", "neutral_greenery"):
            for i in start[kind]:
                self.tiles[i] = kind
        self.played = set()
        self.in_play = set()
        self.count = {}       # resources on cards
        self.boxes = {}       # production box of cards in play, for Robotic Workforce
        self.events = 0
        self.off_map = 0      # cities outside Mars
        self.workers = self.design = False  # Indentured Workers, Special Design
        self.revealed = 0     # microbe cards turned up by Search For Life
        self.acted = set()    # card actions used this generation
        self.deck = []        # slots in deck order: None or a card name
        self.free = []        # deck positions of cards in hand with no identity yet
        self.notes = []
        self.draw(about.get("hand", 0), about.get("hand", 0))
        self.research = not cardless
        self.offer(0 if cardless else 10)
        self.pending = [(i, "city") for i in start["city"]]
        if corp == "Tharsis Republic":  # first action: a free city
            self.city()
        need(not self.pending, "unexplained starting tiles")
        self.tr_at_start = self.tr

    # deck -------------------------------------------------------------------
    def offer(self, n):
        self.offered = list(range(len(self.deck), len(self.deck) + n))
        self.deck += [None] * n

    def draw(self, seen, keep):
        at = len(self.deck)
        self.deck += [None] * seen
        self.free += range(at, at + keep)

    # parameters ---------------------------------------------------------------
    def raise_temp(self):
        if self.celsius >= 8:
            self.notes.append("temperature step wasted")
            return
        self.celsius += 2
        self.tr += 1
        if self.celsius in (-24, -20):
            self.prod[HE] += 1
        if self.celsius == 0:
            self.ocean()

    def raise_oxygen(self):
        if self.oxygen >= 14:
            self.notes.append("oxygen step wasted")
            return
        self.oxygen += 1
        self.tr += 1
        if self.oxygen == 8:
            self.raise_temp()

    # tiles ----------------------------------------------------------------
    def take(self, kind, fits, label):
        """Next reported tile of this kind that is legal now."""
        for i, k in self.pending:
            if k == kind and fits(i):
                self.pending.remove((i, k))
                need(i not in self.tiles, f"space {i} already occupied")
                self.tiles[i] = kind
                bonus = SPACES[i]
                self.stock[ST] += bonus.count("s")
                self.stock[TI] += bonus.count("t")
                self.stock[PL] += bonus.count("p")
                if self.corp == "Mining Guild" and set("st") & set(bonus):
                    self.prod[ST] += 1
                self.stock[MC] += 2 * sum(self.tiles.get(j) == "ocean" for j in NEAR[i])
                if bonus.count("c"):
                    self.draw(bonus.count("c"), bonus.count("c"))
                return i
        raise Problem(f"{label}: no legal tile reported (skipped or misplaced), left: {self.pending}")

    def mine(self, i):
        return self.tiles.get(i) in ("greenery", "city", "special")

    def ocean(self, where=is_ocean):
        if self.oceans >= 9:
            self.notes.append("ocean wasted")
            return
        self.take("ocean", where, "ocean")
        self.oceans += 1
        if "Arctic Algae" in self.in_play:
            self.stock[PL] += 2
        self.tr += 1

    def land(self, i):
        return not is_ocean(i) and not is_noctis(i)

    def greenery_spots(self):
        """Next to an own tile if possible, otherwise anywhere on free land."""
        open_ = {i for i in range(61) if self.land(i) and i not in self.tiles}
        return {i for i in open_ if any(self.mine(j) for j in NEAR[i])} or open_

    def greenery(self):
        spots = self.greenery_spots()
        self.take("greenery", lambda i: i in spots, "greenery")
        if "Herbivores" in self.in_play:
            self.count["Herbivores"] += 1
        self.raise_oxygen()

    def city(self):
        cities = ("city", "neutral_city")
        if self.place("city", lambda i: self.land(i) and not any(self.tiles.get(j) in cities for j in NEAR[i]),
                      "city") is not None:
            self.city_effects()

    # moves ----------------------------------------------------------------
    def project(self, cost):
        self.pay(cost)
        if self.corp == "CrediCor" and cost >= 20:
            self.stock[MC] += 4
        if "Standard Technology" in self.in_play:
            self.stock[MC] += 3

    def pay(self, cost, tags=()):
        """Metal first without waste, then money, then metal with waste."""
        extra = sum(CARDS[c].get("metal", 0) for c in self.in_play)

        def metal(r, value, waste):
            nonlocal cost
            n = min(self.stock[r], -(-cost // value) if waste else cost // value)
            self.stock[r] -= n
            cost = max(0, cost - n * value)
        usable = [(r, v) for t, r, v in (("space", TI, 3 + (self.corp == "PhoboLog") + extra), ("building", ST, 2 + extra)) if t in tags]
        for r, v in usable:
            metal(r, v, False)
        cash = min(cost, self.stock[MC])
        self.stock[MC] -= cash
        cost -= cash
        if self.corp == "Helion":  # heat may be used as money
            heat = min(cost, self.stock[HE])
            self.stock[HE] -= heat
            cost -= heat
        for r, v in reversed(usable):
            if cost:
                metal(r, v, True)
        need(cost == 0, f"short of {cost} M€")

    def cities(self):
        return sum(k in ("city", "neutral_city") for k in self.tiles.values())

    def city_effects(self, on_mars=True):
        """Effects of any new city of ours."""
        if "Pets" in self.in_play:
            self.count["Pets"] += 1
        if "Rover Construction" in self.in_play:
            self.stock[MC] += 2
        if "Immigrant City" in self.in_play:
            self.prod[MC] += 1
        if self.corp == "Tharsis Republic":
            self.stock[MC] += 3
            self.prod[MC] += on_mars

    def place(self, kind, fits, label):
        """A tile from a card: skipped only if no space fits (rulebook)."""
        if any(i not in self.tiles and fits(i) for i in range(61)):
            return self.take(kind, fits, label)
        self.notes.append(f"{label}: nowhere to place the tile")

    def eats(self, name):
        """Can this card still turn microbes into terraforming?"""
        a = CARDS[name].get("action", {})
        return "remove" in a and not ("temp" in a and self.celsius >= 8) and not ("oxygen" in a and self.oxygen >= 14)

    def act(self, name, a):
        self.pay(a.get("pay", 0), (a.get("metal"),))
        if a.get("sell_energy"):
            need(self.stock[EN] > 0, f"{name}: no energy")
            self.stock[MC] += self.stock[EN]
            self.stock[EN] = 0
        for _ in range(a.get("ocean", 0)):
            self.ocean()
        for r, n in a.get("stock", {}).items():
            self.stock[r] += n
            need(self.stock[r] >= 0, f"{name}: cannot pay {-n} {RES[r]}")
        for r, n in a.get("prod", {}).items():
            self.prod[r] += n
            need(self.prod[r] >= (-5 if r == MC else 0), f"{name}: production too low")
        need(self.count.get(name, 0) >= a.get("remove", 0), f"{name}: too few resources")
        self.count[name] = self.count.get(name, 0) + a.get("add", 0) - a.get("remove", 0)
        if "feed" in a:
            hungry = [c for c in self.in_play if c != name and self.eats(c)]
            need(hungry, f"{name}: no card to add microbes to")
            # The engine feeds the card furthest from its next use (first in its list on a tie).
            order = ["Regolith Eaters", "GHG Producing Bacteria", "Nitrite Reducing Bacteria"]
            target = max(hungry, key=lambda c: (CARDS[c]["action"]["remove"] - self.count[c], -order.index(c)))
            self.count[target] += a["feed"]
        if a.get("reveal"):
            self.revealed += 1
            self.deck.append("(microbe card, revealed)")
            self.count[name] += 1
        self.tr += a.get("tr", 0)
        for _ in range(a.get("temp", 0)):
            self.raise_temp()
        for _ in range(a.get("oxygen", 0)):
            self.raise_oxygen()
        if "draw" in a:
            self.draw(*a["draw"])

    def on_tags(self, name, c):
        """Effects that react to tags, the new card's own included."""
        tags = c["tags"]
        life = sum(t in ("plant", "microbe", "animal") for t in tags)
        if "Decomposers" in self.in_play:
            self.count["Decomposers"] += life
        if "Ecological Zone" in self.in_play:
            self.count["Ecological Zone"] += tags.count("plant") + tags.count("animal")
        if "Viral Enhancers" in self.in_play and life:
            if not c["event"] and self.eats(name):
                self.count[name] += life
            else:
                self.stock[PL] += life
        if "Olympus Conference" in self.in_play:
            for _ in range(tags.count("science")):
                if self.count["Olympus Conference"]:
                    self.count["Olympus Conference"] = 0
                    self.draw(1, 1)
                else:
                    self.count["Olympus Conference"] = 1

    def card_vp(self):
        n = lambda name: self.count.get(name, 0)
        return (n("Decomposers") // 3 + n("Ecological Zone") // 2 + n("Herbivores") // 2 + n("Pets") // 2
                + 3 * (n("Search For Life") > 0))

    def play(self, name):
        name, _, copied = name.partition(": ")
        second = name.endswith(" (b)")
        name = name.removesuffix(" (b)")
        need((name == "Robotic Workforce") == bool(copied), f"{name}: which card is copied?")
        need(name in CARDS, f"card {name} not covered by the audit")
        need(name not in self.played, f"{name} played twice")
        need(self.free, "no card in hand")
        c = CARDS[name]
        slack = (2 * (self.corp == "Inventrix") + 2 * self.design
                 + sum(CARDS[o].get("slack", 0) for o in self.in_play))  # steps; 2 C each
        need(self.celsius >= c.get("min_celsius", -99) - 2 * slack, f"{name}: too cold")
        need(self.celsius <= c.get("max_celsius", 99) + 2 * slack, f"{name}: too warm")
        need(self.oxygen >= c.get("min_oxygen", 0) - slack, f"{name}: too little oxygen")
        need(self.oceans >= c.get("min_ocean", 0) - slack, f"{name}: too few oceans")
        need(self.oxygen <= c.get("max_oxygen", 99) + slack, f"{name}: too much oxygen")
        need(list(self.tiles.values()).count("greenery") >= c.get("greeneries", 0), f"{name}: no greenery")
        need(self.tags.count("science") >= c.get("science", 0), f"{name}: too few science tags")
        for tag in ("jovian", "plant", "microbe", "animal", "power"):
            need(self.tags.count(tag) >= c.get(tag, 0), f"{name}: too few {tag} tags")
        need(self.oceans <= c.get("max_ocean", 99) + slack, f"{name}: too many oceans")
        need(self.cities() >= c.get("cities", 0), f"{name}: too few cities")
        need("needs_prod" not in c or self.prod[c["needs_prod"]] > 0, f"{name}: no such production")
        if copied:
            need(copied in self.in_play and "building" in CARDS[copied]["tags"], f"{copied} cannot be copied")
        self.deck[self.free.pop(0)] = name
        self.played.add(name)

        cost = c["cost"]
        if "earth" in c["tags"]:
            cost -= 3 * (self.corp == "Teractor") + 3 * ("Earth Office" in self.in_play)
        for other in self.in_play:
            amount, tag = CARDS[other].get("off", (0, None))
            cost -= amount if tag is None or tag in c["tags"] else 0
        if "power" in c["tags"] and self.corp == "ThorGate":
            cost -= 3
        cost -= 8 * self.workers
        self.workers = self.design = False
        self.pay(max(0, cost), c["tags"])
        if not c["event"]:
            self.tags += c["tags"]
            self.in_play.add(name)
            self.count[name] = c.get("counter", 0)
        else:
            self.events += 1
        self.vp += c.get("vp", 0)
        for r, n in c.get("stock", {}).items():
            self.stock[r] += n
            need(self.stock[r] >= 0, f"{name}: cannot lose {-n} {RES[r]}")
        box = dict(self.boxes.get(copied, {}) if copied else c.get("prod", {}))
        if "prod_per_tag" in CARDS.get(copied, {}):
            r, tag, per = (*CARDS[copied]["prod_per_tag"], 1)[:3]
            box[r] = box.get(r, 0) + self.tags.count(tag) // per
        if second and "other_prod" in c:
            box = dict(c["other_prod"])
        if c.get("insulation"):
            n = (self.prod[HE] + 1) // 2 if second else self.prod[HE]
            box = {HE: -n, MC: n}
        if not copied:
            self.boxes[name] = dict(box)
        if "per_city" in c:
            per = c["per_city"]
            if "prod" in per:
                self.prod[per["prod"]] += self.cities() + (0 if per.get("mars") else self.off_map)
            else:
                self.stock[per["stock"]] += self.cities() + self.off_map
        if c.get("per_event"):
            self.stock[MC] += self.events
        for r, n in box.items():
            self.prod[r] += n
            need(self.prod[r] >= (-5 if r == MC else 0), f"{name}: production too low")
        if "prod_per_tag" in c:
            r, tag, per = (*c["prod_per_tag"], 1)[:3]
            self.prod[r] += self.tags.count(tag) // per
        if "tr_per_tag" in c:
            self.tr += self.tags.count(c["tr_per_tag"])
        if c.get("nitrogen"):
            self.prod[PL] += 4 if self.tags.count("plant") >= 3 else 1
        for _ in range(c.get("temp", 0)):
            self.raise_temp()
        for _ in range(c.get("oxygen", 0)):
            self.raise_oxygen()
        for _ in range(c.get("ocean", 0)):
            self.ocean()
        self.tr += c.get("tr", 0)
        tile = c.get("tile")
        if tile == "land":
            self.place("special", self.land, name)
        elif tile == "ocean space":
            self.place("special", is_ocean, name)
        elif tile == "beside city":
            self.place("special", lambda i: self.land(i) and any(
                self.tiles.get(j) in ("city", "neutral_city") for j in NEAR[i]), name)
        elif tile == "lake":
            self.ocean(self.land)
        elif tile == "greenery":
            self.greenery()
        elif tile == "city":
            self.city()
        elif tile == "noctis":
            self.take("city", is_noctis, name)
            self.city_effects()
        elif tile == "volcano":
            self.place("special", is_volcano, name)
        elif tile in ("mining", "mining rights"):
            i = self.place("special", lambda i: self.land(i) and set("st") & set(SPACES[i])
                           and (tile == "mining rights" or any(self.mine(j) for j in NEAR[i])), name)
            if i is not None:
                self.prod[TI if "t" in SPACES[i] else ST] += 1
                self.boxes[name] = {TI if "t" in SPACES[i] else ST: 1}
        elif tile == "off map":
            self.off_map += 1
            self.city_effects(on_mars=False)
        elif tile == "alone":
            self.place("special", lambda i: self.land(i) and not NEAR[i] & set(self.tiles), name)
        elif tile == "city alone":
            if self.place("city", lambda i: self.land(i) and not NEAR[i] & set(self.tiles), name) is not None:
                self.city_effects()
        elif tile == "between cities":
            if self.place("city", lambda i: self.land(i) and sum(self.tiles.get(j) in ("city", "neutral_city")
                                                                 for j in NEAR[i]) >= 2, name) is not None:
                self.city_effects()
        elif tile == "ecological":
            self.place("special", lambda i: self.land(i) and any(
                self.tiles.get(j) in ("greenery", "neutral_greenery") for j in NEAR[i]), name)
        elif tile == "mangrove":
            self.take("greenery", is_ocean, name)
            if "Herbivores" in self.in_play:
                self.count["Herbivores"] += 1
            self.raise_oxygen()
        if "draw" in c:
            self.draw(*c["draw"])
        self.on_tags(name, c)
        self.workers = name == "Indentured Workers"
        self.design = name == "Special Design"
        # corporation abilities
        if self.corp == "CrediCor" and c["cost"] >= 20:
            self.stock[MC] += 4
        if self.corp == "Interplanetary Cinematics" and c["event"]:
            self.stock[MC] += 2
        if self.corp == "Saturn Systems":
            self.prod[MC] += c["tags"].count("jovian")
        # effects of cards already in play
        if c["event"] and "Media Group" in self.in_play:
            self.stock[MC] += 3
        if c["event"] and "space" in c["tags"] and "Optimal Aerobraking" in self.in_play:
            self.stock[MC] += 3
            self.stock[HE] += 3

    def move(self, move):
        if self.research:
            if move == "buy":
                need(self.offered, "nothing left to buy")
                self.pay(3)
                self.free.append(self.offered.pop(0))
            else:
                need(move == "pass", f"{move} during research")
                self.research = False
        elif move == "pass":
            self.stock[HE] += self.stock[EN]
            self.stock[EN] = 0
            for r in range(6):
                self.stock[r] += self.prod[r]
            self.stock[MC] += self.tr
            self.done = self.celsius == 8 and self.oxygen == 14 and self.oceans == 9
            self.gen += 1
            self.acted.clear()
            self.workers = self.design = False
            self.unmi_used, self.tr_at_start = False, self.tr
            if not self.done and not self.cardless:
                self.research = True
                self.offer(4)
        elif move.startswith("use["):
            name = move[4:-1]
            which = "second" if name.endswith(" (b)") else "action"
            name = name.removesuffix(" (b)")
            action = CARDS.get(name, {}).get(which)
            need(action, f"action of {name} not covered by the audit")
            need(name in self.in_play, f"{name} is not in play")
            need(name not in self.acted, f"{name} used twice in a generation")
            self.acted.add(name)
            self.act(name, action)
        elif move.startswith("["):
            self.play(move[1:-1])
        elif move == "plants->greenery":
            cost = 7 if self.corp == "Ecoline" else 8
            need(self.stock[PL] >= cost, "short of plants")
            self.stock[PL] -= cost
            self.greenery()
        elif move == "heat->temp":
            need(self.stock[HE] >= 8 and self.celsius < 8, "heat conversion not possible")
            self.stock[HE] -= 8
            self.raise_temp()
        elif move == "greenery":
            self.project(23)
            self.greenery()
        elif move == "power-plant":
            self.project(8 if self.corp == "ThorGate" else 11)
            self.prod[EN] += 1
        elif move == "asteroid":
            need(self.celsius < 8, "temperature already at its goal")
            self.project(14)
            self.raise_temp()
        elif move == "aquifer":
            need(self.oceans < 9, "no oceans left")
            self.project(18)
            self.ocean()
        elif move == "city":
            self.project(25)
            self.prod[MC] += 1
            self.city()
        elif move == "unmi-tr":
            need(self.corp == "United Nations Mars Initiative" and not self.unmi_used
                 and self.tr > self.tr_at_start, "corporation action not available")
            self.pay(3)
            self.tr += 1
            self.unmi_used = True
        elif move.startswith("raise-"):
            r = {"money": MC, "steel": ST, "titanium": TI, "plants": PL, "energy": EN, "heat": HE}[move[6:]]
            need(self.corp == "Robinson Industries" and not self.unmi_used, "corporation action not available")
            need(self.prod[r] == min(self.prod), "not one of the lowest productions")
            self.pay(4)
            self.prod[r] += 1
            self.unmi_used = True
        elif move == "sell-card":
            need(self.free, "no card to sell")
            self.free.pop()
            self.stock[MC] += 1
        else:
            raise Problem(f"move {move} not covered")
        need(not self.pending, f"unexplained tiles {self.pending}")

    def compare(self, step):
        mine = dict(gen=self.gen, stock=self.stock, prod=self.prod, temp=(self.celsius + 30) // 2,
                    oxygen=self.oxygen, oceans=self.oceans, tr=self.tr, hand=len(self.free))
        if "counter" in step:
            mine["counter"] = {k: v for k, v in self.count.items() if v}
            mine["tags"] = [self.tags.count(t) for t in
                            "science building space plant microbe animal city earth jovian power".split()]
            if self.cardless:
                del mine["tags"]
        bad = {k: (v, step[k]) for k, v in mine.items() if step[k] != v}
        need(not bad, f"(audit, engine) differ: {bad}")


def neutral_layout(costs):
    tiles = {}
    land = lambda i: not is_ocean(i) and not is_noctis(i) and i not in tiles
    for n, order in enumerate((range(61), range(60, -1, -1))):
        spots = [i for i in order if land(i) and not any(tiles.get(j) == "neutral_city" for j in NEAR[i])
                 and any(land(j) for j in NEAR[i])]
        city = spots[max(costs[2 * n] - 1, 0) % len(spots)]
        tiles[city] = "neutral_city"
        sides = [j for j in AROUND[city] if j is not None and land(j)]
        tiles[sides[max(costs[2 * n + 1] - 1, 0) % len(sides)]] = "neutral_greenery"
    return tiles


def check_setup(head, played):
    """The four cards set aside have the costs that place the tiles, and are not played."""
    text = (Path(__file__).parent.parent / "cards/cards.md").read_text()
    cost = {name: int(c) for name, c in re.findall(
        r"^\|[^|]*\|\s*([^|]+?)\s*\|\s*(\d+)\s*\|\s*(?:EVENT|AUTOMATED|ACTIVE)\s*\|", text, re.M)}
    setup = head["setup"]
    need(len(set(setup)) == 4, f"setup needs four different cards: {setup}")
    for name, c in zip(setup, head["neutral_costs"]):
        need(cost.get(name) == c, f"setup card {name} does not cost {c}")
        need(name not in played, f"setup card {name} is also played")


def check_deal(steps, start, deck, corp):
    """Replays the hand from one fixed deck order, every card known by name.

    A card can be played only if it was dealt earlier and kept, so this rejects
    an order of plays that uses a card before the draw that brings it.
    """
    at = 0
    hand = []
    played, science = set(), 0

    def deal(n):
        nonlocal at
        at += n
        need(at <= len(deck), "the deck order is too short")
        return [deck[i] or f"unused card {i}" for i in range(at - n, at)]

    def keep(seen, n):
        # Keep the cards that are played at some point, then any others.
        hand.extend(sorted(seen, key=lambda c: c.startswith("unused"))[:n])

    hand += deal(CORPS[corp].get("hand", 0))
    offered, research, before = deal(10), True, start
    for n, step in enumerate(steps, 1):
        move = step["move"]
        drawn, extra = None, 0
        if research:
            if move == "buy":
                need(offered, f"deal, move {n}: nothing offered")
                keep(offered, 1)
                offered.remove(hand[-1])
            else:
                research = False
        elif move == "pass":
            if step["gen"] <= steps[-1]["gen"] - 1:
                offered, research = deal(4), True
        elif move.startswith("["):
            name = move[1:-1].split(": ")[0].removesuffix(" (b)")
            need(name in hand, f"deal, move {n}: {name} is not in hand yet, hand is {hand}")
            hand.remove(name)
            drawn = CARDS[name].get("draw")
            if "Olympus Conference" in played | {name}:  # every second science tag draws one card
                for _ in range(CARDS[name]["tags"].count("science")):
                    science += 1
                    extra += science % 2 == 0
            played.add(name)
        elif move.startswith("use["):
            action = CARDS[move[4:-1].removesuffix(" (b)")]["second" if move.endswith(" (b)]") else "action"]
            drawn = action.get("draw")
            if action.get("reveal"):
                deal(1)
        elif move == "sell-card":
            need(hand, f"deal, move {n}: no card to sell")
            hand.remove(next((c for c in hand if c.startswith("unused")), hand[-1]))
        for kind in ("ocean", "greenery", "city", "special"):
            for i in set(step[kind]) - set(before[kind]):
                hand.extend(deal(SPACES[i].count("c")))
        if drawn:
            keep(deal(drawn[0]), drawn[1])
        hand.extend(deal(extra))
        need(len(hand) == step["hand"], f"deal, move {n}: {len(hand)} cards in hand, engine has {step['hand']}")
        before = step


def audit(records, log=lambda text: None):
    """Checks one traced line. Returns (audit state or None, error or None)."""
    head, start, *steps = records
    a, n = None, 0
    try:
        a = Audit(head["corp"], start, head["cardless"])
        neutral = {i: k for i, k in a.tiles.items() if k.startswith("neutral")}
        need(neutral_layout(head["neutral_costs"]) == neutral, "neutral setup differs from the rulebook")
        a.compare(start)
        before = start
        for n, step in enumerate(steps, 1):
            a.pending = [(i, k) for k in ("ocean", "greenery", "city", "special")
                         for i in step[k] if i not in before[k]]
            tiles = ", ".join(f"{k} at {i} ({SPACES[i]})" for i, k in a.pending)
            a.notes = []
            a.move(step["move"])
            before = step
            log(f"g{step['gen']} {step['move']:28} M€{a.stock[MC]:3} st{a.stock[ST]:2} ti{a.stock[TI]:2} "
                f"pl{a.stock[PL]:3} he{a.stock[HE]:3} | {a.celsius:+3}C O2 {a.oxygen:2} oc {a.oceans} "
                f"TR {a.tr} hand {len(a.free)} {tiles} {' '.join('!' + x for x in a.notes)}")
            a.compare(step)
        need(a.done, "Mars is not terraformed")
        if not a.cardless:
            check_setup(head, a.played)
            check_deal(steps, start, a.deck, a.corp)
            log("deal replayed from the fixed deck order")
        # VP: greeneries next to cities score; leftover plants are placed first.
        if "city" not in a.tiles.values() and not a.cardless:
            # Leftover plants become greeneries (1 VP each, no oxygen). Their
            # placement bonuses can pay for more, so place them one by one.
            cost = 7 if a.corp == "Ecoline" else 8
            while a.stock[PL] >= cost:
                spots = a.greenery_spots()
                if not spots:
                    break
                i = max(spots, key=lambda i: (SPACES[i].count("p"), -i))
                a.stock[PL] += SPACES[i].count("p") - cost
                a.tiles[i] = "greenery"
                log(f"after the end: greenery at {i} ({SPACES[i]}), plants left {a.stock[PL]}")
            vp = a.tr + list(a.tiles.values()).count("greenery") + a.vp + a.card_vp()
            need(vp == steps[-1]["vp"], f"VP: audit {vp}, engine {steps[-1]['vp']}")
            log(f"VP {vp}")
    except Problem as p:
        return a, f"move {n}: {p}"
    return a, None


def main():
    records = [json.loads(l) for l in sys.stdin]
    a, failed = audit(records, print)
    # Real cards for the setup and the filler slots, none used twice.
    data = (Path(__file__).parent.parent / "cards/cards.md").read_text()
    rows = re.findall(r"^\|[^|]*\|\s*([^|]+?)\s*\|\s*(\d+)\s*\|\s*(?:EVENT|AUTOMATED|ACTIVE)\s*\|", data, re.M)
    if a:
        setup = records[0].get("setup", [])  # checked in audit()
        rest = [(name, int(cost)) for name, cost in rows if name not in a.played and name not in setup]
        if a.revealed:
            microbes = re.findall(r"^\|[^|]*\|\s*([^|]+?)\s*\|\s*\d+\s*\|[^|]*\|[^|]*microbe", data, re.M | re.I)
            left = [c for c, _ in rest if c in microbes]
            if len(left) < a.revealed:
                failed = failed or "no unused microbe card for Search For Life"
            print("revealed by Search For Life:", ", ".join(left[:a.revealed]))
        print("\nnot in card list:", a.played - {name for name, _ in rows} or "none")
        print("setup discards:", ", ".join(setup))
        print(f"deck used: {len(setup) + len(a.deck)} of {len(rows)} cards")
        print("deck order after setup (- = any other card):")
        print("  " + ", ".join(c or "-" for c in a.deck))
    print("\nRESULT:", "FAILED " + failed if failed else f"OK, terraformed in generation {a.gen - 1}")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
