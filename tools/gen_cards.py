#!/usr/bin/env python3
"""Generates src/game/cards_data.cpp from the card list embedded in cards/cards.html.

A card is included only if everything about it that matters for terraforming is
expressed here: by its structured data, or by a hand-written entry below. Cards
left out are simply never used, which keeps every line the solver finds legal.
"""
import json
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent
page = (ROOT / 'cards/cards.html').read_text()
CARDS = [c for c in json.loads(re.search(r'const CARDS = (\[.*?\]);\n', page, re.S).group(1))
         if c['type'] != 'CORPORATION']

TAGS = ['SCIENCE', 'BUILDING', 'SPACE', 'PLANT', 'MICROBE', 'ANIMAL', 'CITY', 'EARTH', 'JOVIAN', 'POWER']
RES = {'megacredits': 'MC', 'steel': 'ST', 'titanium': 'TI', 'plants': 'PL', 'energy': 'EN', 'heat': 'HE'}

# Cards with custom rules that the engine implements by name (see cardgame.cpp),
# mapped to extra C++ setup lines.
HAND = {
    'Arctic Algae': [], 'Artificial Lake': ['c.special = Special::ArtificialLake;'],
    'Asteroid Mining Consortium': ['c.req_titanium_prod = true;', 'c.prod[TI] += 1;'],
    'Energy Tapping': ['c.prod[EN] += 1;'],
    'Flooding': ['c.oceans = 1;'],
    'Great Escarpment Consortium': ['c.req_steel_prod = true;', 'c.prod[ST] += 1;'],
    'Hired Raiders': ['c.stock[ST] += 2;', 'c.other_stock[MC] += 3;'],
    'Immigrant City': ['c.city = 1;'],
    'Imported Hydrogen': ['c.stock[PL] += 3;'],
    'Indentured Workers': ['c.special = Special::IndenturedWorkers;'],
    'Industrial Center': ['c.special = Special::IndustrialCenter;'],
    'Insulation': ['c.special = Special::Insulation;'],
    'Large Convoy': ['c.stock[PL] += 5;'],
    'Local Heat Trapping': ['c.stock[PL] += 4;'],
    'Media Group': [], 'Mining Rights': ['c.special = Special::MiningRights;'],
    'Mining Area': ['c.special = Special::MiningArea;'],
    'Moss': [], 'Nitrogen-Rich Asteroid': ['c.special = Special::NitrogenRich;'],
    'Nitrophilic Moss': [], 'Noctis City': ['c.special = Special::NoctisCity;'],
    'Optimal Aerobraking': [], 'Power Infrastructure': ['c.special = Special::PowerInfrastructure;'],
    'Power Supply Consortium': ['c.prod[EN] += 1;'],
    'Rover Construction': [], 'Standard Technology': [],
    'Terraforming Ganymede': ['c.special = Special::TerraformingGanymede;'],
    'Urbanized Area': ['c.special = Special::UrbanizedArea;'],
    'Decomposers': [], 'Hackers': [], 'Herbivores': [], 'Mars University': [],
    'Olympus Conference': [], 'Pets': [], 'Robotic Workforce': [], 'Viral Enhancers': [],
    'Ecological Zone': ['c.special = Special::EcologicalZone;'],
    'Extreme-Cold Fungus': ['c.actions.push_back({.stock = {0, 0, 0, 1, 0, 0}});',
                            'c.actions.push_back({.feed = 2});'],
    'Land Claim': ['c.special = Special::NoEffect;'],
    'Sabotage': ['c.special = Special::NoEffect;'],
    'Search For Life': ['c.actions.push_back({.spend = {1, 0, 0, 0, 0, 0}, .reveal = true});',
                        'c.counter_vp = 3;'],
    'Virus': ['c.special = Special::NoEffect;'],
    'Water Splitting Plant': [],
}

# Added after the first network was trained. Networks and training data refer to
# cards by position, so these stay at the end of the list.
LATE = ['Decomposers', 'Ecological Zone', 'Energy Saving', 'Extreme-Cold Fungus', 'Greenhouses', 'Hackers',
        'Herbivores', 'Land Claim', 'Mars University', 'Media Archives', 'Olympus Conference', 'Pets',
        'Robotic Workforce', 'Sabotage', 'Search For Life', 'Viral Enhancers', 'Virus', 'Zeppelins']


def arr(values):
    return '{%s}' % ', '.join(str(values.get(k, 0)) for k in RES)


def action_lines(a):
    out = []
    if 'or' in a:
        for b in a['or']['behaviors']:
            out += action_lines(b)
        return out
    fields = []
    spend = dict(a.get('spend', {}))
    steel = spend.pop('canUseSteel', None)
    titanium = spend.pop('canUseTitanium', None)
    need = spend.pop('resourcesHere', 0)
    if spend:
        fields.append('.spend = ' + arr(spend))
    if a.get('production'):
        fields.append('.prod = ' + arr(a['production']))
    if a.get('stock'):
        if not all(isinstance(v, int) for v in a['stock'].values()):
            return []
        fields.append('.stock = ' + arr(a['stock']))
    g = a.get('global', {})
    for k in ('temperature', 'oxygen'):
        if k in g:
            fields.append('.%s = %d' % (k, g[k]))
    if 'ocean' in a:
        fields.append('.ocean = 1')
    if 'tr' in a:
        fields.append('.tr = %d' % a['tr'])
    if 'drawCard' in a:
        d = a['drawCard']
        if isinstance(d, dict):
            if d.get('pay'):
                fields += ['.buy = 1']
            else:
                fields.append('.draw = %d' % d['count'])
        else:
            fields.append('.draw = %d' % d)
    if need:
        fields.append('.need_counter = %d' % need)
    if 'addResources' in a:
        fields.append('.add_counter = %d' % a['addResources'])
    if steel:
        fields.append('.steel_ok = true')
    if titanium:
        fields.append('.titanium_ok = true')
    return ['c.actions.push_back({%s});' % ', '.join(fields)] if fields else []


def requirement_lines(req):
    out = []
    for q in (req if isinstance(req, list) else [req] if req else []):
        maximum = bool(q.get('max'))
        for key, name in (('oxygen', 'oxygen'), ('temperature', 'temp'), ('oceans', 'oceans')):
            if key in q:
                value = q[key]
                if key == 'temperature':
                    value = (value + 30) // 2
                out.append('c.%s_%s = %d;' % ('max' if maximum else 'min', name, value))
        if 'tag' in q:
            out.append('c.req_tags[%d] = %d;' % (TAGS.index(q['tag']), q.get('count', 1)))
        if q.get('production') == 'titanium':
            out.append('c.req_titanium_prod = true;')
        if q.get('production') == 'steel':
            out.append('c.req_steel_prod = true;')
        if 'greeneries' in q:
            out.append('c.req_greeneries = %d;' % q['greeneries'])
        if 'cities' in q:
            out.append('c.req_cities = %d;' % q['cities'])
    return out


def card_lines(card):
    """Returns the C++ lines for a card, or None if it is not supported."""
    name, data, b = card['name'], card['data'], card['data'].get('behavior', {})
    if card['custom'] and name not in HAND:
        return None
    known = lambda v: isinstance(v, int) or 'cities' in v
    if any(not known(v) and 'eventsPlayed' not in v for v in b.get('stock', {}).values()):
        return None
    if any(not known(v) and 'tag' not in v for v in b.get('production', {}).values()):
        return None
    out = []
    for key, value in b.get('production', {}).items():
        if isinstance(value, int):
            out.append('c.prod[%s] += %d;' % (RES[key], value))
        elif 'cities' in value:
            out.append('c.city_prod[%s] = 1;' % RES[key])
            if value['cities'].get('where') == 'onmars':
                out.append('c.cities_on_mars = true;')
        else:
            out.append('c.tag_prod = {%s, %d, %d};' % (RES[key], TAGS.index(value['tag']), value.get('per', 1)))
            if value.get('others'):
                out.pop()  # counts opponents' tags: nothing in solo
    for key, value in b.get('stock', {}).items():
        if isinstance(value, int):
            out.append('c.stock[%s] += %d;' % (RES[key], value))
        elif 'cities' in value:
            out.append('c.city_stock[%s] = 1;' % RES[key])
        else:
            out.append('c.special = Special::MediaArchives;')
    if 'addResources' in b:
        out.append('c.counter = %d;' % b['addResources'])
    for key, value in b.get('global', {}).items():
        out.append('c.%s = %d;' % ('temperature' if key == 'temperature' else 'oxygen', value))
    if 'ocean' in b and name != 'Artificial Lake':  # its special rule places the ocean
        out.append('c.oceans = %d;' % b['ocean'].get('count', 1))
    if 'tr' in b:
        out.append('c.tr = %d;' % b['tr'])
    for kind in ('greenery', 'city'):
        if kind in b and 'space' not in b[kind]:
            out.append('c.%s = 1;' % kind)
            where = b[kind].get('on')
            if where and where not in ('greenery', 'city', 'land'):
                out.append('c.%s_on = Where::%s;' % (kind, {'ocean': 'OceanArea', 'volcanic': 'Volcano', 'isolated': 'Isolated'}[where]))
    if 'city' in b:
        out.append('c.is_city = true;')
    if 'tile' in b:
        kind = b['tile']['on']
        out.append('c.tile = TileOn::%s;' % {'land': 'Land', 'volcanic': 'Volcanic', 'city': 'City', 'ocean': 'Ocean'}.get(kind, 'Land'))
    if 'drawCard' in b:
        d = b['drawCard']
        out.append('c.draw = %d;' % (d if isinstance(d, int) else d.get('keep', d.get('count'))))
    if 'or' in b:  # alternative production gains
        options = [o['production'] for o in b['or']['behaviors']]
        for i, option in enumerate(options):
            out.append('c.alternatives.push_back(%s);' % arr(option))
    if 'steelValue' in b:
        out.append('c.steel_value = %d;' % b['steelValue'])
    if 'titaniumValue' in b:
        out.append('c.titanium_value = %d;' % b['titaniumValue'])
    if 'cardDiscount' in data:
        d = data['cardDiscount']
        out.append('c.discount = %d;' % d['amount'])
        if 'tag' in d:
            out.append('c.discount_tag = %d;' % TAGS.index(d['tag']))
    bonus = data.get('globalParameterRequirementBonus')
    if bonus:
        if bonus.get('nextCardOnly'):
            out.append('c.special = Special::SpecialDesign;')
        else:
            out.append('c.requirement_slack = %d;' % bonus['steps'])
    if 'action' in data:
        out += action_lines(data['action'])
    out += requirement_lines(card['req'])
    if isinstance(card['vp'], int):
        out.append('c.vp = %d;' % card['vp'])
    elif isinstance(card['vp'], dict) and 'resourcesHere' in card['vp'] and 'each' not in card['vp']:
        out.append('c.counters_per_vp = %d;' % card['vp'].get('per', 1))
    if name == 'Natural Preserve':  # only next to no other tile
        out.append('c.city_on = Where::Isolated;')
    out += HAND.get(name, [])
    return out


body, supported, skipped = [], 0, []
for card in sorted(CARDS, key=lambda c: (c['name'] in LATE, c['num'])):
    lines = card_lines(card)
    if lines is None:
        skipped.append(card['name'])
        continue
    tags = [0] * len(TAGS)
    for t in card['tags']:
        tags[TAGS.index(t)] += 1
    body.append('    {  // #%s\n        Card c;\n        c.name = %s;\n        c.cost = %s;\n        c.type = Type::%s;\n        c.tags = {%s};\n%s        cards.push_back(std::move(c));\n    }\n' % (
        card['num'], json.dumps(card['name']), card['cost'], card['type'].title(),
        ', '.join(map(str, tags)), ''.join('        %s\n' % x for x in lines)))
    supported += 1

(ROOT / 'src/game/cards_data.cpp').write_text(
    '// Generated by tools/gen_cards.py. Do not edit.\n#include "cardgame.hpp"\n\nnamespace mars {\n\n'
    'std::vector<Card> make_cards() {\n    std::vector<Card> cards;\n' + ''.join(body) +
    '    return cards;\n}\n\n}  // namespace mars\n')
print('supported', supported, 'skipped', len(skipped), skipped)
