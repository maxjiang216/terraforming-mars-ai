# Card checklist (Base + Corporate Era)

Generated from github.com/terraforming-mars/terraforming-mars (GPL-3.0), for checking against the phone app.
"Data" is that project's structured effect. "Code" lists cards with extra logic that the data alone does not show.

## Base corporations (10)

| ✓ | Name | Start M€ | Tags | Text | Data | Code |
|-|-|-|-|-|-|-|
| | CrediCor | 57 |  | You start with 57 M€. / After you pay for a card or standard project with a basic cost of 20M€ or more, you gain 4 M€. |  | onCardPlayed, onStandardProject |
| | Ecoline | 36 | PLANT | You start with 2 plant production, 3 plants, and 36 M€. / You may always pay 7 plants, instead of 8, to place greenery. | behavior={ production: {plants: 2}, stock: {plants: 3}, greeneryDiscount: 1} |  |
| | Helion | 42 | SPACE | You start with 3 heat production and 42 M€. / You may use heat as M€. You may not use M€ as heat. | behavior={ production: {heat: 3}} | bespokePlay |
| | Interplanetary Cinematics | 30 | BUILDING | You start with 20 steel and 30 M€. / Each time you play an event, you gain 2 M€. | behavior={ stock: {steel: 20}} | onCardPlayed |
| | Inventrix | 45 | SCIENCE | As your first action in the game, draw 3 cards. Start with 45 M€. / Your temperature, oxygen, ocean, and Venus requirements are +2 or -2 steps, your choice in each case. / +/- 2 | firstAction={ text: 'Draw 3 cards', drawCard: 3}; globalParameterRequirementBonus={steps: 2} |  |
| | Mining Guild | 30 | BUILDING, BUILDING | You start with 30 M€, 5 steel and 1 steel production. / Each time you place a tile on an area with a steel or titanium placement bonus, increase your steel production 1 step | behavior={ production: {steel: 1}, stock: {steel: 5}} | onTilePlaced, onStandardResourcePlacementBonus |
| | PhoboLog | 23 | SPACE | You start with 10 titanium and 23 M€. / Your titanium resources are each worth 1 M€ extra. | behavior={ stock: {titanium: 10}, titaniumValue: 1} |  |
| | Tharsis Republic | 40 | BUILDING | You start with 40 M€. As your first action in the game, place a city tile. / When any city tile is placed ON MARS, increase your M€ production 1 step. When you place a city tile, gain 3 M€. | firstAction={ text: 'Place a city tile', city: {}} | onTilePlaced, bespokePlay |
| | ThorGate | 48 | POWER | You start with 1 energy production and 48 M€. / When playing a power card OR THE STANDARD PROJECT POWER PLANT, you pay 3 M€ less for it. | behavior={ production: {energy: 1}}; cardDiscount={tag: POWER, amount: 3} | getStandardProjectDiscount |
| | United Nations Mars Initiative | 40 | EARTH | You start with 40 M€. / action / If your Terraform Rating was raised this generation, you may pay 3 M€ to raise it 1 step more. |  | canAct, action |

## Base project cards (137)

| ✓ | Name | Cost | Type | Tags | Requires | VP | Text | Data | Code |
|-|-|-|-|-|-|-|-|-|-|
| | Adaptation Technology | 12 | ACTIVE | SCIENCE |  | 1 | Your global requirements are +2 or -2 steps, your choice in each case. / +/- 2 | globalParameterRequirementBonus={steps: 2} |  |
| | Adapted Lichen | 9 | AUTOMATED | PLANT |  |  | Increase your plant production 1 step. | behavior={ production: {plants: 1}} |  |
| | Advanced Ecosystems | 11 | AUTOMATED | PLANT, MICROBE, ANIMAL | [{tag: PLANT}, {tag: ANIMAL}, {tag: MICROBE}] | 3 | Requires a plant tag, a microbe tag, and an animal tag. |  |  |
| | Aerobraked Ammonia Asteroid | 26 | EVENT | SPACE |  |  | Increase your heat production 3 steps and your plant production 1 step. Add 2 microbes to ANOTHER card. | behavior={ production: {heat: 3, plants: 1}, addResourcesToAnyCard: {count: 2, type: MICROBE}} |  |
| | Algae | 10 | AUTOMATED | PLANT | {oceans: 5} |  | Requires 5 ocean tiles. Gain 1 plant and increase your plant production 2 steps. | behavior={ production: {plants: 2}, stock: {plants: 1}} |  |
| | Ants | 9 | ACTIVE | MICROBE | {oxygen: 4} | {resourcesHere: {}, per: 2} | Requires 4% oxygen. / Remove 1 microbe from any card to add 1 to this card. / 1 VP per 2 microbes on this card. | action={ removeResourcesFromAnyCard: {type: MICROBE, source: 'all'}, addResources: 1} |  |
| | Aquifer Pumping | 18 | ACTIVE | BUILDING |  |  | Spend 8 M€ to place 1 ocean tile. STEEL MAY BE USED as if you were playing a building card. | action={ spend: {megacredits: 8, canUseSteel: true}, ocean: {}} |  |
| | ArchaeBacteria | 6 | AUTOMATED | MICROBE | {temperature: -18, max} |  | It must be -18 C or colder. Increase your plant production 1 step. | behavior={ production: {plants: 1}} |  |
| | Arctic Algae | 12 | ACTIVE | PLANT | {temperature: -12, max} |  | It must be -12 C or colder to play. Gain 1 plant. / When anyone places an ocean tile, gain 2 plants. | behavior={ stock: {plants: 1}} | onTilePlaced |
| | Artificial Lake | 15 | AUTOMATED | BUILDING | {temperature: -6} | 1 | Requires -6 C or warmer. Place 1 ocean tile ON AN AREA NOT RESERVED FOR OCEAN. | behavior={ ocean: {on: 'land'}} | bespokeCanPlay |
| | Artificial Photosynthesis | 12 | AUTOMATED | SCIENCE |  |  | Increase your plant production 1 step or your energy production 2 steps. | behavior={ or: { autoSelect: true, behaviors: [ { production: {energy: 2}, title: 'Increase your energy production 2 steps'}, { production: {plants: 1}, title: 'Increase your plant production 1 step'}, ]}} |  |
| | Asteroid | 14 | EVENT | SPACE |  |  | Raise temperature 1 step and gain 2 titanium. Remove up to 3 plants from any player. | behavior={ stock: {titanium: 2}, global: {temperature: 1}, removeAnyPlants: 3} |  |
| | Asteroid Mining | 30 | AUTOMATED | JOVIAN, SPACE |  | 2 | Increase your titanium production 2 steps. | behavior={ production: {titanium: 2}} |  |
| | Beam From A Thorium Asteroid | 32 | AUTOMATED | JOVIAN, SPACE, POWER | {tag: JOVIAN} | 1 | Requires a Jovian tag. Increase your heat production and energy production 3 steps each. | behavior={ production: {heat: 3, energy: 3}} |  |
| | Big Asteroid | 27 | EVENT | SPACE |  |  | Raise temperature 2 steps and gain 4 titanium. Remove up to 4 plants from any player. | behavior={ stock: {titanium: 4}, global: {temperature: 2}, removeAnyPlants: 4} |  |
| | Biomass Combustors | 4 | AUTOMATED | POWER, BUILDING | {oxygen: 6} | -1 | Requires 6% oxygen. Decrease any plant production 1 step and increase your energy production 2 steps. | behavior={ decreaseAnyProduction: {type: Resource.PLANTS, count: 1}, production: {energy: 2}} |  |
| | Birds | 10 | ACTIVE | ANIMAL | {oxygen: 13} | {resourcesHere: {}} | Action: Add an animal to this card. / (Requires 13% oxygen. Decrease any plant production 2 steps.) / (1 VP for each animal on this card.) | behavior={ decreaseAnyProduction: {type: Resource.PLANTS, count: 2}}; action={ addResources: 1} |  |
| | Black Polar Dust | 15 | AUTOMATED |  |  |  | Place an ocean tile. Decrease your M€ production 2 steps and increase your heat production 3 steps. | behavior={ ocean: {}, production: {megacredits: -2, heat: 3}} |  |
| | Breathing Filters | 11 | AUTOMATED | SCIENCE | {oxygen: 7} | 2 | Requires 7% oxygen. |  |  |
| | Bushes | 10 | AUTOMATED | PLANT | {temperature: -10} |  | Requires -10 C or warmer. Increase your plant production 2 steps. Gain 2 plants. | behavior={ production: {plants: 2}, stock: {plants: 2}} |  |
| | Capital | 26 | AUTOMATED | CITY, BUILDING | {oceans: 4} | {oceans: {}, nextToThis: {}} | 1 additional VP for each ocean tile adjacent to this city tile. | behavior={ production: {energy: -2, megacredits: 5}, tile: { type: CAPITAL, on: 'city', title: 'Select space for special city tile', adjacencyBonus: adjacencyBonus}} |  |
| | Carbonate Processing | 6 | AUTOMATED | BUILDING |  |  | Decrease your energy production 1 step and increase your heat production 3 steps. | behavior={ production: {energy: -1, heat: 3}} |  |
| | Cloud Seeding | 11 | AUTOMATED |  | {oceans: 3} |  | Requires 3 ocean tiles. Decrease your M€ production 1 step and any heat production 1 step. Increase your plant production 2 steps. | behavior={ production: {megacredits: -1, plants: 2}, decreaseAnyProduction: {type: Resource.HEAT, count: 1}} |  |
| | Colonizer Training Camp | 8 | AUTOMATED | JOVIAN, BUILDING | {oxygen: 5, max} | 2 | Oxygen must be 5% or less. |  |  |
| | Comet | 21 | EVENT | SPACE |  |  | Raise temperature 1 step and place an ocean tile. Remove up to 3 plants from any player. | behavior={ global: {temperature: 1}, ocean: {}, removeAnyPlants: 3} |  |
| | Convoy From Europa | 15 | EVENT | SPACE |  |  | Place 1 ocean tile and draw 1 card. | behavior={ ocean: {}, drawCard: 1} |  |
| | Cupola City | 16 | AUTOMATED | CITY, BUILDING | {oxygen: 9, max} |  | Oxygen must be 9% or less. Place a city tile. Decrease your energy production 1 step and increase your M€ production 3 steps. | behavior={ production: {energy: -1, megacredits: 3}, city: {}} |  |
| | Decomposers | 5 | ACTIVE | MICROBE | {oxygen: 3} | {resourcesHere: {}, per: 3} | Requires 3% oxygen. / When you play an animal, plant, or microbe tag, including this, add a microbe to this card. / 1 VP per 3 microbes on this card. |  | onCardPlayed, onNonCardTagAdded, bespokePlay |
| | Deep Well Heating | 13 | AUTOMATED | POWER, BUILDING |  |  | Increase your energy production 1 step. Increase temperature 1 step. | behavior={ production: {energy: 1}, global: {temperature: 1}} |  |
| | Deimos Down | 31 | EVENT | SPACE |  |  | Raise temperature 3 steps and gain 4 steel. Remove up to 8 plants from any player. | behavior={ stock: {steel: 4}, global: {temperature: 3}, removeAnyPlants: 8} |  |
| | Designed Microorganisms | 16 | AUTOMATED | SCIENCE, MICROBE | {temperature: -14, max} |  | It must be -14 C or colder. Increase your plant production 2 steps. | behavior={ production: {plants: 2}} |  |
| | Domed Crater | 24 | AUTOMATED | CITY, BUILDING | {oxygen: 7, max} | 1 |  | behavior={ production: {energy: -1, megacredits: 3}, stock: {plants: 3}, city: {}} |  |
| | Dust Seals | 2 | AUTOMATED |  | {oceans: 3, max} | 1 | Requires 3 or less ocean tiles. |  |  |
| | Ecological Zone | 12 | ACTIVE | ANIMAL, PLANT | {greeneries: 1} | {resourcesHere: {}, per: 2} | When you play an animal or plant tag INCLUDING THESE, add an animal to this card. / Requires that YOU have a greenery tile. Place this tile adjacent to ANY greenery. / 1 VP per 2 animals on this card. |  | bespokeCanPlay, onCardPlayed, onNonCardTagAdded, bespokePlay |
| | Energy Saving | 15 | AUTOMATED | POWER |  |  | Increase your energy production 1 step for each city tile in play. | behavior={ production: {energy: {cities: {}}}} |  |
| | Eos Chasma National Park | 16 | AUTOMATED | PLANT, BUILDING | {temperature: -12} | 1 | Requires -12 C or warmer. Add 1 animal TO ANY ANIMAL CARD. Gain 3 plants. Increase your M€ production 2 steps. | behavior={ production: {megacredits: 2}, stock: {plants: 3}, addResourcesToAnyCard: {count: 1, type: ANIMAL}} |  |
| | Equatorial Magnetizer | 11 | ACTIVE | BUILDING |  |  | Decrease your energy production 1 step to increase your terraform rating 1 step. | action={ production: {energy: -1}, tr: 1} |  |
| | Extreme-Cold Fungus | 13 | ACTIVE | MICROBE | {temperature: -10, max} |  | It must be -10 C or colder. / Action: Gain 1 plant, or add 2 microbes to ANOTHER card. |  | canAct, action |
| | Farming | 16 | AUTOMATED | PLANT | {temperature: 4} | 2 | Requires +4° C or warmer. Increase your M€ production 2 steps and your plant production 2 steps. Gain 2 plants. | behavior={ production: {megacredits: 2, plants: 2}, stock: {plants: 2}} |  |
| | Fish | 9 | ACTIVE | ANIMAL | {temperature: 2} | {resourcesHere: {}} | Add 1 animal to this card. / 1 VP for each animal on this card. | behavior={ decreaseAnyProduction: {type: Resource.PLANTS, count: 1}}; action={ addResources: 1} |  |
| | Flooding | 7 | EVENT |  |  | -1 | Place an ocean tile. IF THERE ARE TILES ADJACENT TO THIS OCEAN TILE, YOU MAY REMOVE 4 M€ FROM THE OWNER OF ONE OF THOSE TILES. |  | bespokePlay |
| | Food Factory | 12 | AUTOMATED | BUILDING |  | 1 | Decrease your plant production 1 step and increase your M€ production 4 steps. | behavior={ production: {megacredits: 4, plants: -1}} |  |
| | Fueled Generators | 1 | AUTOMATED | POWER, BUILDING |  |  | Decrease your M€ production 1 step and increase your energy production 1 steps. | behavior={ production: {energy: 1, megacredits: -1}} |  |
| | Fusion Power | 14 | AUTOMATED | SCIENCE, POWER, BUILDING | {tag: POWER, count: 2} |  | Requires 2 power tags. Increase your energy production 3 steps. | behavior={ production: {energy: 3}} |  |
| | GHG Factories | 11 | AUTOMATED | BUILDING |  |  | Decrease your energy production 1 step and increase your heat production 4 steps. | behavior={ production: {energy: -1, heat: 4}} |  |
| | GHG Producing Bacteria | 8 | ACTIVE | SCIENCE, MICROBE | {oxygen: 4} |  | Requires 4% oxygen. / Action: Add 1 microbe to this card, or remove 2 microbes to raise temperature 1 step. | action={ or: { autoSelect: true, behaviors: [ { spend: {resourcesHere: 2}, global: {temperature: 1}, title: 'Remove 2 microbes to raise temperature 1 step'}, { addResources: 1, title: 'Add 1 microbe to this card'}, ]}} |  |
| | Ganymede Colony | 20 | AUTOMATED | JOVIAN, SPACE, CITY |  | {tag: JOVIAN} | Place a city tile ON THE RESERVED AREA. / 1 VP per Jovian tag you have. | behavior={ city: {space: SpaceName.GANYMEDE_COLONY}} |  |
| | Geothermal Power | 11 | AUTOMATED | POWER, BUILDING |  |  | Increase your energy production 2 steps. | behavior={ production: {energy: 2}} |  |
| | Giant Ice Asteroid | 36 | EVENT | SPACE |  |  | Raise temperature 2 steps and place 2 ocean tiles. Remove up to 6 plants from any player. | behavior={ global: {temperature: 2}, removeAnyPlants: 6, ocean: {count: 2}} |  |
| | Giant Space Mirror | 17 | AUTOMATED | POWER, SPACE |  |  | Increase your energy production 3 steps. | behavior={ production: {energy: 3}} |  |
| | Grass | 11 | AUTOMATED | PLANT | {temperature: -16} |  | Requires -16° C or warmer. Increase your plant production 1 step. Gain 3 plants. | behavior={ production: {plants: 1}, stock: {plants: 3}} |  |
| | Great Dam | 12 | AUTOMATED | POWER, BUILDING | {oceans: 4} | 1 | Requires 4 ocean tiles. Increase your energy production 2 steps. | behavior={ production: {energy: 2}} |  |
| | Greenhouses | 6 | AUTOMATED | PLANT, BUILDING |  |  | Gain 1 plant for each city tile in play. | behavior={ stock: {plants: {cities: {}}}} |  |
| | Heat Trappers | 6 | AUTOMATED | POWER, BUILDING |  | -1 | Decrease any heat production 2 steps and increase your energy production 1 step. | behavior={ decreaseAnyProduction: {type: Resource.HEAT, count: 2}, production: {energy: 1}} |  |
| | Heather | 6 | AUTOMATED | PLANT | {temperature: -14} |  | Requires -14 C° or warmer. Increase your plant production 1 step. Gain 1 plant. | behavior={ production: {plants: 1}, stock: {plants: 1}} |  |
| | Herbivores | 12 | ACTIVE | ANIMAL | {oxygen: 8} | {resourcesHere: {}, per: 2} | When you place a greenery tile, add an animal to this card. / 1 VP per 2 animals on this card. | behavior={ decreaseAnyProduction: {type: Resource.PLANTS, count: 1}, addResources: 1} | onTilePlaced |
| | Ice Asteroid | 23 | EVENT | SPACE |  |  | Place 2 ocean tiles. | behavior={ ocean: {count: 2}} |  |
| | Ice Cap Melting | 5 | EVENT |  | {temperature: 2} |  | Requires +2 C or warmer. Place 1 ocean tile. | behavior={ ocean: {}} |  |
| | Immigrant City | 13 | ACTIVE | CITY, BUILDING |  |  | When a city tile is placed, including this, increase your M€ production 1 step. / Decrease your energy production 1 step and decrease your M€ production 2 steps. Place a city tile. | behavior={ production: {energy: -1, megacredits: -2}} | productionBox, bespokeCanPlay, onTilePlaced, bespokePlay |
| | Immigration Shuttles | 31 | AUTOMATED | EARTH, SPACE |  | {cities: {}, all: true, per: 3} | 1 VP for every 3rd city in play. / Increase your M€ production 5 steps. | behavior={ production: {megacredits: 5}} |  |
| | Import of Advanced GHG | 9 | EVENT | EARTH, SPACE |  |  | Increase your heat production 2 steps. | behavior={ production: {heat: 2}} |  |
| | Imported GHG | 7 | EVENT | EARTH, SPACE |  |  | Increase your heat production 1 step and gain 3 heat. | behavior={ production: {heat: 1}, stock: {heat: 3}} |  |
| | Imported Hydrogen | 16 | EVENT | EARTH, SPACE |  |  | Gain 3 plants, or add 3 microbes or 2 animals to ANOTHER card. Place an ocean tile. | behavior={ ocean: {}} | bespokePlay |
| | Imported Nitrogen | 23 | EVENT | EARTH, SPACE |  |  | Raise your TR 1 step and gain 4 plants. Add 3 microbes to ANOTHER card and 2 animals to ANOTHER card. | behavior={ stock: {plants: 4}, tr: 1, addResourcesToAnyCard: [ {type: MICROBE, count: 3}, {type: ANIMAL, count: 2}, ]} |  |
| | Industrial Microbes | 12 | AUTOMATED | MICROBE, BUILDING |  |  | Increase your energy production and your steel production 1 step each. | behavior={ production: {energy: 1, steel: 1}} |  |
| | Insects | 9 | AUTOMATED | MICROBE | {oxygen: 6} |  | Requires 6% oxygen. Increase your plant production 1 step for each plant tag you have. | behavior={ production: {plants: {tag: PLANT}}} |  |
| | Insulation | 2 | AUTOMATED |  |  |  | Decrease your heat production any number of steps and increase your M€ production the same number of steps. |  | bespokeCanPlay, bespokePlay |
| | Ironworks | 11 | ACTIVE | BUILDING |  |  | Spend 4 energy to gain 1 steel and raise oxygen 1 step. | action={ spend: {energy: 4}, stock: {steel: 1}, global: {oxygen: 1}} |  |
| | Kelp Farming | 17 | AUTOMATED | PLANT | {oceans: 6} | 1 | Requires 6 ocean tiles. Increase your M€ production 2 steps and your plant production 3 steps. Gain 2 plants. | behavior={ production: {megacredits: 2, plants: 3}, stock: {plants: 2}} |  |
| | Lake Marineris | 18 | AUTOMATED |  | {temperature: 0} | 2 | Requires 0° C or warmer. Place 2 ocean tiles. | behavior={ ocean: {count: 2}} |  |
| | Large Convoy | 36 | EVENT | EARTH, SPACE |  | 2 | Place an ocean tile and draw 2 cards. Gain 5 plants or add 4 animals to ANOTHER card. | behavior={ drawCard: 2, ocean: {}} | bespokePlay |
| | Lava Flows | 18 | EVENT |  |  |  | Raise temperature 2 steps and place this tile ON EITHER THARSIS THOLUS, ASCRAEUS MONS, PAVONIS MONS OR ARSIA MONS. | behavior={ global: {temperature: 2}, tile: { type: LAVA_FLOWS, on: 'volcanic', title: 'Select either Tharsis Tholus, Ascraeus Mons, Pavonis Mons or Arsia Mons', adjacencyBonus: adjacencyBonus}} |  |
| | Lichen | 7 | AUTOMATED | PLANT | {temperature: -24} |  | Requires -24 C or warmer. Increase your plant production 1 step. | behavior={ production: {plants: 1}} |  |
| | Livestock | 13 | ACTIVE | ANIMAL | {oxygen: 9} | {resourcesHere: {}} | Add 1 animal to this card. / 1 VP for each animal on this card. | behavior={ production: {plants: -1, megacredits: 2}}; action={ addResources: 1} |  |
| | Local Heat Trapping | 1 | EVENT |  |  |  | Spend 5 heat to gain either 4 plants, or to add 2 animals to ANOTHER card. | behavior={ stock: {heat: -5}} | canPlay, play |
| | Lunar Beam | 13 | AUTOMATED | EARTH, POWER |  |  | Decrease your M€ production 2 steps and increase your heat production and energy production 2 steps each. | behavior={ production: {megacredits: -2, heat: 2, energy: 2}} |  |
| | Magnetic Field Dome | 5 | AUTOMATED | BUILDING |  |  | Decrease your energy production 2 steps and increase your plant production 1 step. Raise your TR 1 step. | behavior={ production: {energy: -2, plants: 1}, tr: 1} |  |
| | Magnetic Field Generators | 20 | AUTOMATED | BUILDING |  |  | Decrease your energy production 4 steps and increase your plant production 2 steps. Raise your TR 3 steps. | behavior={ production: {energy: -4, plants: 2}, tr: 3} |  |
| | Mangrove | 12 | AUTOMATED | PLANT | {temperature: 4} | 1 | Requires +4 C or warmer. Place a greenery tile ON AN AREA RESERVED FOR OCEAN and raise oxygen 1 step. Disregard normal placement restrictions for this. | behavior={ greenery: {on: 'ocean'}} |  |
| | Martian Rails | 13 | ACTIVE | BUILDING |  |  | Spend 1 energy to gain 1 M€ for each city tile ON MARS. | action={ spend: {energy: 1}, stock: {megacredits: {cities: {where: 'onmars'}}}} |  |
| | Methane From Titan | 28 | AUTOMATED | JOVIAN, SPACE | {oxygen: 2} | 2 | Requires 2% oxygen. Increase your heat production 2 steps and your plant production 2 steps. | behavior={ production: {heat: 2, plants: 2}} |  |
| | Micro-Mills | 3 | AUTOMATED |  |  |  | Increase your heat production 1 step. | behavior={ production: {heat: 1}} |  |
| | Mining Expedition | 12 | EVENT |  |  |  | Raise oxygen 1 step. Remove 2 plants from any player. Gain 2 steel. | behavior={ stock: {steel: 2}, global: {oxygen: 1}, removeAnyPlants: 2} |  |
| | Mining Rights | 9 | AUTOMATED | BUILDING |  |  | Place this tile on an area with a steel or titanium placement bonus. Increase that production 1 step. |  | bespokeCanPlay, productionBox, bespokePlay |
| | Mohole Area | 20 | AUTOMATED | BUILDING |  |  | Increase your heat production 4 steps. Place this tile ON AN AREA RESERVED FOR OCEAN. | behavior={ production: {heat: 4}, tile: { type: MOHOLE_AREA, on: 'ocean', adjacencyBonus: adjacencyBonus}} |  |
| | Moss | 4 | AUTOMATED | PLANT | {oceans: 3} |  | Requires 3 ocean tiles and that you lose 1 plant. Increase your plant production 1 step. | behavior={ production: {plants: 1}, stock: {plants: -1}} | bespokeCanPlay, bespokePlay |
| | Natural Preserve | 9 | AUTOMATED | SCIENCE, BUILDING | {oxygen: 4, max} | 1 | Oxygen must be 4% or less. Place this tile NEXT TO NO OTHER TILE. Increase your M€ production 1 step. | behavior={ production: {megacredits: 1}, tile: { type: NATURAL_PRESERVE, on: 'isolated', adjacencyBonus: adjacencyBonus}} |  |
| | Nitrite Reducing Bacteria | 11 | ACTIVE | MICROBE |  |  | Action: Add 1 microbe to this card, or remove 3 microbes to increase your TR 1 step. / Add 3 microbes to this card. | behavior={ addResources: 3}; action={ or: { autoSelect: true, behaviors: [ { spend: {resourcesHere: 3}, tr: 1, title: 'Remove 3 microbes to increase your terraform rating 1 step'}, { addResources: 1, title: 'Add 1 microbe to this card'}, ]}} |  |
| | Nitrogen-Rich Asteroid | 31 | EVENT | SPACE |  |  | Raise your terraforming rating 2 steps and temperature 1 step. Increase your plant production 1 step, or 4 steps if you have 3 plant tags. | behavior={ global: {temperature: 1}, tr: 2} | bespokePlay |
| | Nitrophilic Moss | 8 | AUTOMATED | PLANT | {oceans: 3} |  | Requires 3 ocean tiles and that you lose 2 plants. Increase your plant production 2 steps. | behavior={ production: {plants: 2}, stock: {plants: -2}} | bespokeCanPlay, bespokePlay |
| | Noctis City | 18 | AUTOMATED | CITY, BUILDING |  |  | Decrease your energy production 1 step and increase your M€ production 3 steps. Place a city tile ON THE RESERVED AREA, disregarding normal placement restrictions. | behavior={ production: {energy: -1, megacredits: 3}} | productionBox, bespokeCanPlay, bespokePlay |
| | Noctis Farming | 10 | AUTOMATED | PLANT, BUILDING | {temperature: -20} | 1 | Requires -20 C or warmer. Increase your M€ production 1 step and gain 2 plants. | behavior={ production: {megacredits: 1}, stock: {plants: 2}} |  |
| | Nuclear Power | 10 | AUTOMATED | POWER, BUILDING |  |  | Decrease your M€ production 2 steps and increase your energy production 3 steps. | behavior={ production: {energy: 3, megacredits: -2}} |  |
| | Nuclear Zone | 10 | AUTOMATED | EARTH |  | -2 | Place this tile and raise temperature 2 steps. | behavior={ global: {temperature: 2}, tile: { type: NUCLEAR_ZONE, on: 'land', adjacencyBonus: adjacencyBonus}} |  |
| | Open City | 23 | AUTOMATED | CITY, BUILDING | {oxygen: 12} | 1 |  | behavior={ production: {energy: -1, megacredits: 4}, stock: {plants: 2}, city: {}} |  |
| | Optimal Aerobraking | 7 | ACTIVE | SPACE |  |  | When you play a space event, you gain 3 M€ and 3 heat. |  | onCardPlayed |
| | Ore Processor | 13 | ACTIVE | BUILDING |  |  | Spend 4 energy to gain 1 titanium and increase oxygen 1 step. | action={ spend: {energy: 4}, stock: {titanium: 1}, global: {oxygen: 1}} |  |
| | Permafrost Extraction | 8 | EVENT |  | {temperature: -8} |  | Requires -8 C or warmer. Place 1 ocean tile. | behavior={ ocean: {}} |  |
| | Peroxide Power | 7 | AUTOMATED | POWER, BUILDING |  |  | Decrease your M€ production 1 step and increase your energy production 2 steps. | behavior={ production: {energy: 2, megacredits: -1}} |  |
| | Pets | 10 | ACTIVE | EARTH, ANIMAL |  | {resourcesHere: {}, per: 2} | When any city tile is placed, add an animal to this card. / Animals may not be removed from this card / 1 VP per 2 animals here. | behavior={ addResources: 1} | onTilePlaced |
| | Phobos Space Haven | 25 | AUTOMATED | SPACE, CITY |  | 3 | Increase your titanium production 1 step and place a city tile ON THE RESERVED AREA. | behavior={ production: {titanium: 1}, city: {space: SpaceName.PHOBOS_SPACE_HAVEN}} |  |
| | Plantation | 15 | AUTOMATED | PLANT | {tag: SCIENCE, count: 2} |  | Requires 2 science tags. Place a greenery tile and raise oxygen 1 step. | behavior={ greenery: {}} |  |
| | Power Grid | 18 | AUTOMATED | POWER |  |  | Increase your energy production step for each power tag you have, including this. | behavior={ production: {energy: {tag: POWER}}} |  |
| | Power Plant | 4 | AUTOMATED | POWER, BUILDING |  |  | Increase your energy production 1 step. | behavior={ production: {energy: 1}} |  |
| | Predators | 14 | ACTIVE | ANIMAL | {oxygen: 11} | {resourcesHere: {}} | Remove 1 animal from any card and add it to this card. / 1 VP per animal on this card. / Requires 11% oxygen. | action={ removeResourcesFromAnyCard: {type: ANIMAL, source: 'all'}, addResources: 1} |  |
| | Protected Valley | 23 | AUTOMATED | PLANT, BUILDING |  |  | Increase your M€ production 2 steps. Place a greenery tile ON AN AREA RESERVED FOR OCEAN, disregarding normal placement restrictions, and increase oxygen 1 step. | behavior={ production: {megacredits: 2}, greenery: {on: 'ocean'}} |  |
| | Rad-Chem Factory | 8 | AUTOMATED | BUILDING |  |  | Decrease your energy production 1 step. Raise your TR 2 steps. | behavior={ production: {energy: -1}, tr: 2} |  |
| | Regolith Eaters | 13 | ACTIVE | SCIENCE, MICROBE |  |  | Action: Add 1 microbe to this card, or remove 2 microbes from this card to raise oxygen level 1 step. | action={ or: { autoSelect: true, behaviors: [{ title: 'Remove 2 microbes to raise oxygen level 1 step', spend: {resourcesHere: 2}, global: {oxygen: 1}}, { title: 'Add 1 microbe to this card', addResources: 1}]}} |  |
| | Release of Inert Gases | 14 | EVENT |  |  |  | Raise your terraforming rating 2 steps. | behavior={ tr: 2} |  |
| | Research Outpost | 18 | ACTIVE | SCIENCE, CITY, BUILDING |  |  | When you play a card, you pay 1 M€ less for it. / Place a city tile NEXT TO NO OTHER TILE. | behavior={ city: {on: 'isolated'}}; cardDiscount={amount: 1} |  |
| | Rover Construction | 8 | ACTIVE | BUILDING |  | 1 | When any city tile is placed, gain 2 M€. |  | onTilePlaced |
| | Search For Life | 3 | ACTIVE | SCIENCE | {oxygen: 6, max} | 'special' | Oxygen must be 6% or less. / Spend 1 M€ to reveal the top card of the draw deck. If that card has a microbe tag, add a science resource here. / 3 VPs if you have one or more science resources here. |  | getVictoryPoints, canAct, action |
| | Shuttles | 10 | ACTIVE | SPACE | {oxygen: 5} | 1 | When you play a space card, you pay 2 M€ less for it. | behavior={ production: {energy: -1, megacredits: 2}}; cardDiscount={tag: SPACE, amount: 2} |  |
| | Small Animals | 6 | ACTIVE | ANIMAL | {oxygen: 6} | {resourcesHere: {}, per: 2} | Add 1 animal to this card. / 1 VP per 2 animals on this card. | behavior={ decreaseAnyProduction: {type: Resource.PLANTS, count: 1}}; action={ addResources: 1} |  |
| | Soil Factory | 9 | AUTOMATED | BUILDING |  | 1 | Decrease your energy production 1 step and increase your plant production 1 step. | behavior={ production: {energy: -1, plants: 1}} |  |
| | Solar Power | 11 | AUTOMATED | POWER, BUILDING |  | 1 | Increase your energy production 1 step. | behavior={ production: {energy: 1}} |  |
| | Solar Wind Power | 11 | AUTOMATED | SCIENCE, SPACE, POWER |  |  | Increase your energy production 1 step and gain 2 titanium. | behavior={ production: {energy: 1}, stock: {titanium: 2}} |  |
| | Soletta | 35 | AUTOMATED | SPACE |  |  | Increase your heat production 7 steps. | behavior={ production: {heat: 7}} |  |
| | Space Mirrors | 3 | ACTIVE | POWER, SPACE |  |  | Spend 7 M€ to increase your energy production 1 step. | action={ spend: {megacredits: 7}, production: {energy: 1}} |  |
| | Special Design | 4 | EVENT | SCIENCE |  |  | +/- 2 / The next card you play this generation is +2 or -2 steps in global requirements, your choice. | globalParameterRequirementBonus={steps: 2, nextCardOnly: true} |  |
| | Steelworks | 15 | ACTIVE | BUILDING |  |  | Spend 4 energy to gain 2 steel and increase oxygen 1 step. | action={ spend: {energy: 4}, stock: {steel: 2}, global: {oxygen: 1}} |  |
| | Strip Mine | 25 | AUTOMATED | BUILDING |  |  | Decrease your energy production 2 steps. Increase your steel production 2 steps and your titanium production 1 step. Raise oxygen 2 steps. | behavior={ production: {energy: -2, steel: 2, titanium: 1}, global: {oxygen: 2}} |  |
| | Subterranean Reservoir | 11 | EVENT |  |  |  | Place 1 ocean tile. | behavior={ ocean: {}} |  |
| | Symbiotic Fungus | 4 | ACTIVE | MICROBE | {temperature: -14} |  | Add a microbe to ANOTHER card. / Requires -14 C° or warmer. | action={ addResourcesToAnyCard: {type: MICROBE, count: 1, autoSelect: true}} |  |
| | Tectonic Stress Power | 18 | AUTOMATED | POWER, BUILDING | {tag: SCIENCE, count: 2} | 1 | Requires 2 science tags. Increase your energy production 3 steps. | behavior={ production: {energy: 3}} |  |
| | Towing A Comet | 23 | EVENT | SPACE |  |  | Gain 2 plants. Raise oxygen level 1 step and place an ocean tile. | behavior={ stock: {plants: 2}, global: {oxygen: 1}, ocean: {}} |  |
| | Trees | 13 | AUTOMATED | PLANT | {temperature: -4} | 1 | Requires -4 C or warmer. Increase your plant production 3 steps. Gain 1 plant. | behavior={ production: {plants: 3}, stock: {plants: 1}} |  |
| | Tundra Farming | 16 | AUTOMATED | PLANT | {temperature: -6} | 2 | Requires -6° C or warmer. Increase your plant production 1 step and your M€ production 2 steps. Gain 1 plant. | behavior={ production: {plants: 1, megacredits: 2}, stock: {plants: 1}} |  |
| | Underground City | 18 | AUTOMATED | CITY, BUILDING |  |  | Place a city tile. Decrease your energy production 2 steps and increase your steel production 2 steps. | behavior={ production: {energy: -2, steel: 2}, city: {}} |  |
| | Underground Detonations | 6 | ACTIVE | BUILDING |  |  | Spend 10M€ to increase your heat production 2 steps. | action={ spend: {megacredits: 10}, production: {heat: 2}} |  |
| | Urbanized Area | 10 | AUTOMATED | CITY, BUILDING |  |  | Decrease your energy production 1 step and increase your M€ production 2 steps. Place a city tile ADJACENT TO AT LEAST 2 OTHER CITY TILES. | behavior={ production: {energy: -1, megacredits: 2}} | productionBox, bespokeCanPlay, bespokePlay |
| | Water Import From Europa | 25 | ACTIVE | JOVIAN, SPACE |  | {tag: JOVIAN} | Pay 12 M€ to place an ocean tile. TITANIUM MAY BE USED as if playing a space card. / 1 VP for each Jovian tag you have. | action={ spend: {megacredits: 12, canUseTitanium: true}, ocean: {}} |  |
| | Water Splitting Plant | 12 | ACTIVE | BUILDING | {oceans: 2} |  | Spend 3 energy to raise oxygen 1 step. / Requires 2 ocean tiles. | action={ spend: {energy: 3}, global: {oxygen: 1}} | bespokeCanAct |
| | Wave Power | 8 | AUTOMATED | POWER | {oceans: 3} | 1 | Requires 3 ocean tiles. Increase your energy production 1 step. | behavior={ production: {energy: 1}} |  |
| | Windmills | 6 | AUTOMATED | POWER, BUILDING | {oxygen: 7} | 1 | Requires 7% oxygen. Increase your energy production 1 step. | behavior={ production: {energy: 1}} |  |
| | Worms | 8 | AUTOMATED | MICROBE | {oxygen: 4} |  | Requires 4% oxygen. Increase your plant production 1 step for every 2 microbe tags you have, including this. | behavior={ production: {plants: {tag: MICROBE, per: 2}}} |  |
| | Zeppelins | 13 | AUTOMATED |  | {oxygen: 5} | 1 | Requires 5% oxygen. Increase your M€ production 1 step for each city tile ON MARS. | behavior={ production: {megacredits: {cities: {where: 'onmars'}}}} |  |

## Corporate Era corporations (2)

| ✓ | Name | Start M€ | Tags | Text | Data | Code |
|-|-|-|-|-|-|-|
| | Saturn Systems | 42 | JOVIAN | You start with 1 titanium production and 42 M€. / Each time any Jovian tag is put into play, including this, increase your M€ production 1 step. | behavior={ production: {titanium: 1}} | onCardPlayedByAnyPlayer, onNonCardTagAddedByAnyPlayer |
| | Teractor | 60 | EARTH | You start with 60 M€. / When you play an Earth tag, you pay 3 M€ less for it. | cardDiscount={tag: EARTH, amount: 3} |  |

## Corporate Era project cards (71)

| ✓ | Name | Cost | Type | Tags | Requires | VP | Text | Data | Code |
|-|-|-|-|-|-|-|-|-|-|
| | AI Central | 21 | ACTIVE | SCIENCE, BUILDING | {tag: SCIENCE, count: 3} | 1 | Draw 2 cards. / Requires 3 science tags to play. Decrease your energy production 1 step. | behavior={ production: {energy: -1}}; action={ drawCard: {count: 2}} |  |
| | Acquired Company | 10 | AUTOMATED | EARTH |  |  | Increase your M€ production 3 steps. | behavior={ production: {megacredits: 3}} |  |
| | Advanced Alloys | 9 | ACTIVE | SCIENCE |  |  | Each titanium you have is worth 1 M€ extra. / Each steel you have is worth 1 M€ extra. | behavior={ steelValue: 1, titaniumValue: 1} |  |
| | Anti-Gravity Technology | 14 | ACTIVE | SCIENCE | {tag: SCIENCE, count: 7} | 3 | Requires 7 science tags. / When you play a card, you pay 2 M€ less for it. | cardDiscount={amount: 2} |  |
| | Asteroid Mining Consortium | 13 | AUTOMATED | JOVIAN | {production: Resource.TITANIUM, count: 1} | 1 | Requires that you have titanium production. Decrease any titanium production 1 step and increase your own 1 step. |  | bespokeCanPlay, bespokePlay |
| | Bribed Committee | 7 | EVENT | EARTH |  | -2 | Raise your TR 2 steps. | behavior={ tr: 2} |  |
| | Building Industries | 6 | AUTOMATED | BUILDING |  |  | Decrease your energy production 1 step and increase your steel production 2 steps. | behavior={ production: {energy: -1, steel: 2}} |  |
| | Business Contacts | 7 | EVENT | EARTH |  |  | Look at the top 4 cards from the deck. Take 2 of them into hand and discard the other 2. | behavior={ drawCard: {count: 4, keep: 2}} |  |
| | Business Network | 4 | ACTIVE | EARTH |  |  | Decrease your M€ production 1 step. / Action: Look at the top card and either buy it or discard it | behavior={ production: {megacredits: -1}}; action={ drawCard: {count: 1, pay: true}} |  |
| | CEO's Favorite Project | 1 | EVENT |  |  |  | Add 1 resource to a card with at least 1 resource on it | behavior={ addResourcesToAnyCard: { count: 1, min: 1, mustHaveCard: true, robotCards: true}} |  |
| | Callisto Penal Mines | 24 | AUTOMATED | JOVIAN, SPACE |  | 2 | Increase your M€ production 3 steps. | behavior={ production: {megacredits: 3}} |  |
| | Caretaker Contract | 3 | ACTIVE |  | {temperature: 0} |  | Requires 0° C or warmer. / Spend 8 heat to increase your terraform rating 1 step. | action={ spend: {heat: 8}, tr: 1} |  |
| | Cartel | 8 | AUTOMATED | EARTH |  |  | Increase your M€ production 1 step for each Earth tag you have, including this. | behavior={ production: {megacredits: {tag: EARTH}}} |  |
| | Commercial District | 16 | AUTOMATED | BUILDING |  | {cities: {}, nextToThis: {}} | Place this tile. Decrease your energy production 1 step and increase your M€ production 4 steps. / 1 VP per adjacent city tile. | behavior={ production: {energy: -1, megacredits: 4}, tile: { type: COMMERCIAL_DISTRICT, on: 'land', adjacencyBonus: adjacencyBonus}} |  |
| | Corporate Stronghold | 11 | AUTOMATED | CITY, BUILDING |  | -2 | Decrease your energy production 1 step and increase your M€ production 3 steps. Place a city tile. | behavior={ production: {energy: -1, megacredits: 3}, city: {}} |  |
| | Development Center | 11 | ACTIVE | SCIENCE, BUILDING |  |  | Spend 1 energy to draw a card. | action={ spend: {energy: 1}, drawCard: 1} |  |
| | Earth Catapult | 23 | ACTIVE | EARTH |  | 2 | When you play a card, you pay 2 M€ less for it. | cardDiscount={amount: 2} |  |
| | Earth Office | 1 | ACTIVE | EARTH |  |  | When you play an Earth tag, you pay 3 M€ less for it. | cardDiscount={tag: EARTH, amount: 3} |  |
| | Electro Catapult | 17 | ACTIVE | BUILDING | {oxygen: 8, max} | 1 | Spend 1 plant or 1 steel to gain 7 M€. / Oxygen must be 8% or less. Decrease your energy production 1 step. | behavior={ production: {energy: -1}}; action={ or: { autoSelect: true, behaviors: [{ title: 'Spend 1 plant to gain 7 M€.', spend: {plants: 1}, stock: {megacredits: 7}}, { title: 'Spend 1 steel to gain 7 M€.', spend: {steel: 1}, stock: {megacredits: 7}}]}} |  |
| | Energy Tapping | 3 | AUTOMATED | POWER |  | -1 | Decrease any energy production 1 step and increase your own 1 step. |  | bespokePlay |
| | Fuel Factory | 6 | AUTOMATED | BUILDING |  |  | Decrease your energy production 1 step and increase your titanium and your M€ production 1 step each. | behavior={ production: {energy: -1, megacredits: 1, titanium: 1}} |  |
| | Gene Repair | 12 | AUTOMATED | SCIENCE | {tag: SCIENCE, count: 3} | 2 | Requires 3 science tags. Increase your M€ production 2 steps. | behavior={ production: {megacredits: 2}} |  |
| | Great Escarpment Consortium | 6 | AUTOMATED |  | {production: Resource.STEEL, count: 1} |  | Requires that you have steel production. Decrease any steel production 1 step and increase your own 1 step. |  | bespokePlay |
| | Hackers | 3 | AUTOMATED |  |  | -1 | Decrease your energy production 1 step and any M€ production 2 steps. Increase your M€ production 2 steps. | behavior={ production: {energy: -1, megacredits: 2}} | bespokePlay |
| | Hired Raiders | 1 | EVENT |  |  |  | steal / Steal up to 2 steel, or 3 M€ from any player. |  | bespokePlay |
| | Indentured Workers | 0 | EVENT |  |  | -1 | next card / The next card you play this generation costs 8 M€ less. |  | getCardDiscount |
| | Industrial Center | 4 | ACTIVE | BUILDING |  |  | Spend 7 M€ to increase your steel production 1 step. / Place this tile adjacent to a city tile. | action={ spend: {megacredits: 7}, production: {steel: 1}} | bespokeCanPlay, bespokePlay |
| | Interstellar Colony Ship | 24 | EVENT | EARTH, SPACE | {tag: SCIENCE, count: 5} | 4 | Requires that you have 5 science tags. |  |  |
| | Invention Contest | 2 | EVENT | SCIENCE |  |  | Look at the top 3 cards from the deck. Take 1 of them into hand and discard the other two | behavior={ drawCard: {count: 3, keep: 1}} |  |
| | Inventors' Guild | 9 | ACTIVE | SCIENCE |  |  | Action: Look at the top card and either buy it or discard it | action={ drawCard: {count: 1, pay: true}} |  |
| | Investment Loan | 3 | EVENT | EARTH |  |  | Decrease your M€ production 1 step. Gain 10 M€. | behavior={ production: {megacredits: -1}, stock: {megacredits: 10}} |  |
| | Io Mining Industries | 41 | AUTOMATED | JOVIAN, SPACE |  | {tag: JOVIAN} | 1 VP per Jovian tag you have. / Increase your titanium production 2 steps and your M€ production 2 steps. | behavior={ production: {titanium: 2, megacredits: 2}} |  |
| | Lagrange Observatory | 9 | AUTOMATED | SCIENCE, SPACE |  | 1 | Draw 1 card. | behavior={ drawCard: 1} |  |
| | Land Claim | 1 | EVENT |  |  |  | Place your marker on a non-reserved area. Only you may place a tile there. |  | bespokeCanPlay, bespokePlay |
| | Lightning Harvest | 8 | AUTOMATED | POWER | {tag: SCIENCE, count: 3} | 1 | Requires 3 science tags. Increase your energy production and your M€ production one step each. | behavior={ production: {energy: 1, megacredits: 1}} |  |
| | Mars University | 8 | ACTIVE | SCIENCE, BUILDING |  | 1 | When you play a science tag, including this, you may discard a card from hand to draw a card. |  | onCardPlayed, onNonCardTagAdded, onScienceTagAdded |
| | Mass Converter | 8 | ACTIVE | SCIENCE, POWER | {tag: SCIENCE, count: 5} |  | When you play a space card, you pay 2 M€ less for it. / Requires 5 science tags. Increase your energy production 6 steps. | behavior={ production: {energy: 6}}; cardDiscount={tag: SPACE, amount: 2, per: 'card'} |  |
| | Media Archives | 8 | AUTOMATED | EARTH |  |  | Gain 1 M€ for each event EVER PLAYED by all players. | behavior={ stock: {megacredits: {eventsPlayed: true, all: true}}} |  |
| | Media Group | 6 | ACTIVE | EARTH |  |  | After you play an event card, you gain 3 M€. |  | onCardPlayed |
| | Medical Lab | 13 | AUTOMATED | SCIENCE, BUILDING |  | 1 | Increase your M€ production 1 step for every 2 building tags you have, including this. | behavior={ production: {megacredits: {tag: BUILDING, per: 2}}} |  |
| | Mine | 4 | AUTOMATED | BUILDING |  |  | Increase your steel production 1 step. | behavior={ production: {steel: 1}} |  |
| | Mineral Deposit | 5 | EVENT |  |  |  | Gain 5 steel. | behavior={ stock: {steel: 5}} |  |
| | Mining Area | 4 | AUTOMATED | BUILDING |  |  | Place this tile on an area with a steel or titanium placement bonus, adjacent to another of your tiles. Increase your production of that resource 1 step. |  | getAvailableSpaces, bespokeCanPlay, productionBox, bespokePlay |
| | Miranda Resort | 12 | AUTOMATED | JOVIAN, SPACE |  | 1 | Increase your M€ production 1 step for each Earth tag you have. | behavior={ production: {megacredits: {tag: EARTH}}} |  |
| | Olympus Conference | 10 | ACTIVE | SCIENCE, EARTH, BUILDING |  | 1 | When you play a science tag, including this, either add a science resource to this card, or remove a science resource from this card to draw a card. |  | onCardPlayed, onNonCardTagAdded, onScienceTagAdded |
| | Physics Complex | 12 | ACTIVE | SCIENCE, BUILDING |  | {resourcesHere: {}, each: 2} | Spend 6 energy to add a science resource to this card. / 2 VP for each science resource on this card. | action={ spend: {energy: 6}, addResources: 1} |  |
| | Power Infrastructure | 4 | ACTIVE | POWER, BUILDING |  |  | Spend any amount of energy and gain that amount of M€. |  | canAct, action |
| | Power Supply Consortium | 5 | AUTOMATED | POWER | {tag: POWER, count: 2} |  | Requires 2 power tags. Decrease any energy production 1 step and increase your own 1 step. |  | bespokePlay |
| | Protected Habitats | 5 | ACTIVE |  |  |  | Opponents may not remove your |  |  |
| | Quantum Extractor | 13 | ACTIVE | SCIENCE, POWER | {tag: SCIENCE, count: 4} |  | When you play a space card, you pay 2 M€ less for it. / Requires 4 science tags. Increase your energy production 4 steps. | behavior={ production: {energy: 4}}; cardDiscount={tag: SPACE, amount: 2} |  |
| | Rad-Suits | 6 | AUTOMATED |  | {cities: 2, all} | 1 | Requires two cities in play. Increase your M€ production 1 step. | behavior={ production: {megacredits: 1}} |  |
| | Research | 11 | AUTOMATED | SCIENCE, SCIENCE |  | 1 | Counts as playing 2 science cards. Draw 2 cards. | behavior={ drawCard: 2} |  |
| | Restricted Area | 11 | ACTIVE | SCIENCE |  |  | Spend 2 M€ to draw a card. / Place this tile. | behavior={ tile: { type: RESTRICTED_AREA, on: 'land', adjacencyBonus: adjacencyBonus}}; action={ spend: {megacredits: 2}, drawCard: 1} |  |
| | Robotic Workforce | 9 | AUTOMATED | SCIENCE |  |  | Copy A / Duplicate only the production box of one of your building cards. |  | bespokeCanPlay, bespokePlay |
| | Sabotage | 1 | EVENT |  |  |  | Remove up to 3 titanium from any player, or 4 steel, or 7 M€. |  | bespokePlay |
| | Satellites | 10 | AUTOMATED | SPACE |  |  | Increase your M€ production 1 step for each space tag you have, including this one. | behavior={ production: {megacredits: {tag: SPACE}}} |  |
| | Security Fleet | 12 | ACTIVE | SPACE |  | {resourcesHere: {}} | Spend 1 titanium to add 1 fighter resource to this card. / 1 VP for each fighter resource on this card. | action={ spend: {titanium: 1}, addResources: 1} |  |
| | Space Elevator | 27 | ACTIVE | SPACE, BUILDING |  | 2 | Spend 1 steel to gain 5 M€. / Increase your titanium production 1 step. | behavior={ production: {titanium: 1}}; action={ spend: {steel: 1}, stock: {megacredits: 5}} |  |
| | Space Station | 10 | ACTIVE | SPACE |  | 1 | When you play a space card, you pay 2 M€ less for it. | cardDiscount={tag: SPACE, amount: 2} |  |
| | Sponsors | 6 | AUTOMATED | EARTH |  |  | Increase your M€ production 2 steps. | behavior={ production: {megacredits: 2}} |  |
| | Standard Technology | 6 | ACTIVE | SCIENCE |  |  | After you pay for a standard project, except selling patents, you gain 3 M€. |  | onStandardProject |
| | Tardigrades | 4 | ACTIVE | MICROBE |  | {resourcesHere: {}, per: 4} | Add 1 microbe to this card. / 1 VP per 4 Microbes on this card. | action={ addResources: 1} |  |
| | Technology Demonstration | 5 | EVENT | SCIENCE, SPACE |  |  | Draw two cards. | behavior={ drawCard: 2} |  |
| | Terraforming Ganymede | 33 | AUTOMATED | JOVIAN, SPACE |  | 2 | Raise your TR 1 step for each Jovian tag you have, including this. |  | computeTr, bespokePlay |
| | Titanium Mine | 7 | AUTOMATED | BUILDING |  |  | Increase your titanium production 1 step. | behavior={ production: {titanium: 1}} |  |
| | Toll Station | 12 | AUTOMATED | SPACE |  |  | Increase your M€ production 1 step for each space tag your OPPONENTS have. | behavior={ production: {megacredits: {tag: SPACE, others: true}}} |  |
| | Trans-Neptune Probe | 6 | AUTOMATED | SCIENCE, SPACE |  | 1 |  |  |  |
| | Tropical Resort | 13 | AUTOMATED | BUILDING |  | 2 | Reduce your heat production 2 steps and increase your M€ production 3 steps. | behavior={ production: {megacredits: 3, heat: -2}} |  |
| | Vesta Shipyard | 15 | AUTOMATED | JOVIAN, SPACE |  | 1 | Increase your titanium production 1 step. | behavior={ production: {titanium: 1}} |  |
| | Viral Enhancers | 9 | ACTIVE | SCIENCE, MICROBE |  |  | When you play a plant, microbe, or an animal tag, including this, gain 1 plant or add 1 resource to THAT CARD. |  | onCardPlayed, onNonCardTagAdded |
| | Virus | 1 | EVENT | MICROBE |  |  | Remove up to 2 animals or 5 plants from any player. |  | bespokePlay |
