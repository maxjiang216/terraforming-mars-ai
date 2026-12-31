'use strict';
// The game is a list of events (see src/solo/advisor.hpp); every change asks the engine again with the
// whole list, so undo is simply dropping the last step.
const $ = id => document.getElementById(id);
const PARTS = ['money', 'steel', 'titanium', 'plants', 'energy', 'heat'];
const LABEL = {money: 'M€', steel: 'Steel', titanium: 'Titanium', plants: 'Plants', energy: 'Energy', heat: 'Heat'};
const TAGS = ['Science', 'Building', 'Space', 'Plant', 'Microbe', 'Animal', 'City', 'Earth', 'Jovian', 'Power'];
let info = null, answer = {phase: 'empty'}, busy = false, error = '';
let game = {steps: [], deck: null, top: 0};       // steps: groups of events that Undo takes back together
let form = blank();                               // what is being entered now
let editing = null, moving = null, fresh = [];    // a number, a tile, spaces that were just filled
let placing = null;                               // a move whose tile waits for a space

function blank() { return {corps: [], corpSearch: '', corpAt: 0, tiles: [], picked: [], take: null, corp: null, search: '', at: 0}; }
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
const line = steps => steps.flat().join(';');
const percent = x => (100 * x).toFixed(x > 0.995 || x < 0.005 ? 1 : 0) + '%';
const tilesOf = a => ['ocean_tiles', 'greeneries', 'cities', 'special'].flatMap(k => a[k] || []);

async function post(path, body) {
  const reply = await fetch(path, {method: 'POST', body});
  return reply.json();
}

// The game so far; plans are ranked by playing each out on shuffled decks.
const TESTS = 1000;  // at most; the engine stops after a few seconds
const known = new Map();  // answers of this visit, by game so far: makes undo instant
async function ask(steps) {
  const key = line(steps);
  if (known.has(key)) return known.get(key);
  const rest = followed(key);
  let next = await post('/ask', (rest.length ? 'plain ' : `test ${TESTS} `) + key);
  if (rest.length && !next.error) {
    if (next.phase === 'act') next.plans = rest;
    else if (next.phase !== 'reveal' && next.phase !== 'over') next = await post('/ask', `test ${TESTS} ` + key);
  }
  if (!next.error) known.set(key, next);
  return next;
}
// The plan already found for the set of cards just taken.
function bought(event) {
  const [kind, ...ids] = event.split(' ').map((x, i) => i ? +x : x);
  let choices = kind === 'take' ? answer.choices : null;
  if (kind === 'begin' && answer.corps) choices = answer.corps.find(c => c.corp === ids[0]).choices, ids.shift();
  const taken = ids.sort((a, b) => a - b).join();
  return (choices || []).filter(c => c.take.join() === taken && c.moves.length).map(c => ({...c, single: true}));
}
// What is left of the plans that begin with the moves just made: already searched and played out.
function followed(key) {
  const before = line(game.steps) + ';';
  if (!key.startsWith(before)) return [];
  const made = key.slice(before.length).split(';');
  if (!answer.plans) return made.length === 1 ? bought(made[0]) : [];
  return answer.plans.filter(p => made.every((e, i) => p.moves[i] && e === 'move ' + p.moves[i].m)).map(p => ({...p, moves: p.moves.slice(made.length)}));
}

// Adds events; keeps them only if the engine accepts them.
async function add(events) {
  if (busy) return;
  const steps = [...game.steps, events];
  busy = true; error = ''; render();
  let next, top = game.top;
  try {
    next = await ask(steps);
    // In a dealt game the cards turn up by themselves.
    while (game.deck && next.phase === 'reveal') {
      const need = next.draw + next.look + next.search;
      steps[steps.length - 1] = [...steps[steps.length - 1], 'reveal ' + game.deck.slice(top, top + need).join(' ')];
      top += need;
      next = await ask(steps);
    }
  } catch (e) { next = {error: 'the advisor does not answer: is web/server.py running?'}; }
  busy = false;
  if (next.error) { error = next.error; render(); return; }
  const before = new Set(tilesOf(answer));
  fresh = answer.phase === 'empty' || answer.phase === 'corporation' ? [] : tilesOf(next).filter(i => !before.has(i));
  game = {...game, steps, top};
  show(next);
}

function show(next) {
  answer = next; form = blank(); editing = moving = placing = null;
  if (next.phase === 'choose') form.take = new Set(next.choices[0].take);
  if (next.phase === 'corporation') {
    const best = next.corps[0].value >= next.corps[1].value ? next.corps[0] : next.corps[1];
    form.corp = best.corp; form.take = new Set(best.choices[0].take);
  }
  try { localStorage.setItem('mars-advisor', JSON.stringify(game)); } catch (e) { /* private window */ }
  render();
}

async function reload() {  // after undo or a page reload
  busy = true; render();
  let next = game.steps.length ? await ask(game.steps) : {phase: 'empty'}, lost = 0;
  // A saved game can hold a move that a newer engine names differently: go back to before it.
  while (next.error && game.steps.length > 1) {
    const back = game.steps[game.steps.length - 1].filter(e => e.startsWith('reveal')).reduce((n, e) => n + e.split(' ').length - 1, 0);
    game = {...game, steps: game.steps.slice(0, -1), top: game.deck ? game.top - back : 0}; ++lost;
    next = await ask(game.steps);
  }
  if (lost) error = `The engine changed: the last ${lost} step(s) were taken back.`;
  busy = false; fresh = [];
  if (next.error) { error = next.error; game = {steps: [], deck: null, top: 0}; show({phase: 'empty'}); } else show(next);
}

const actions = {
  async deal() {
    const d = await post('/ask', 'deal ' + (Math.floor(Math.random() * 1e9) + 1));
    game = {steps: [], deck: d.deck, top: 10}; answer = {phase: 'empty'};
    await add(['setup ' + [...d.corps, ...d.cities, ...d.greeneries, ...d.deck.slice(0, 10)].join(' ')]);
  },
  fresh() { game = {steps: [], deck: null, top: 0}; error = ''; fresh = []; show({phase: 'empty'}); },
  async undo() {
    if (busy || !game.steps.length) return;
    const last = game.steps[game.steps.length - 1];
    const back = game.deck ? last.filter(e => e.startsWith('reveal')).reduce((n, e) => n + e.split(' ').length - 1, 0) : 0;
    game = {...game, steps: game.steps.slice(0, -1), top: game.top - back};
    error = '';
    if (!game.steps.length) game = {steps: [], deck: null, top: 0};
    await reload();
  },
  async flag() {
    const note = prompt('What looks wrong here? (saved with the position)');
    if (note === null) return;
    const saved = await post('/flag', JSON.stringify({note, game: line(game.steps), advice: answer.plans || answer.choices || answer.corps || null}));
    error = saved.ok ? 'Saved.' : 'Not saved.'; render();
  },
  setup() { return add(['setup ' + [...form.corps, ...form.tiles, ...form.picked].join(' ')]); },
  // Compares all plans, where only the one found with the purchase is shown.
  async compare() {
    if (busy) return;
    const key = line(game.steps);
    busy = true; render();
    const next = await post('/ask', `test ${TESTS} ` + key);
    busy = false;
    if (next.error) { error = next.error; render(); return; }
    known.set(key, next); show(next);
  },
  corp(x) {
    form.corp = +x;
    form.take = new Set(answer.corps.find(c => c.corp === +x).choices[0].take);
    render();
  },
  begin() { return add(['begin ' + [form.corp, ...form.take].join(' ')]); },
  toggle(x) { form.take.has(+x) ? form.take.delete(+x) : form.take.add(+x); render(); },
  choice(x) { form.take = new Set((answer.choices || answer.corps.find(c => c.corp === form.corp).choices)[+x].take); render(); },
  take() { return add([('take ' + [...form.take].join(' ')).trim()]); },
  reveal() { return add(['reveal ' + form.picked.join(' ')]); },
  move(x) { return add(['move ' + x]); },
  // A move of your own: first asks where its tile goes, if there is a choice.
  place(x) { placing = placing === +x || !places(x) ? null : +x; moving = null; if (!places(x)) return actions.move(x); render(); },
  usual() { return add(['move ' + placing]); },
  untile() { const from = moving; moving = null; if (from !== null) return add(['untile ' + from]); },
  cancel() { placing = null; render(); },
  plan(x) { return add(answer.plans[+x].moves.map(m => 'move ' + m.m)); },
  unpickCorp(x) { form.corps = form.corps.filter(i => i !== +x); render(); },
  pickCorp(x) {
    if (form.corps.length < 2 && !form.corps.includes(+x)) form.corps.push(+x);
    form.corpSearch = ''; form.corpAt = 0; render();
    const box = $(form.corps.length < 2 ? 'corpsearch' : 'search'); if (box) box.focus();
  },
  unpick(x) { form.picked = form.picked.filter(i => i !== +x); render(); },
  pick(x) {
    const wanted = pickLimit();
    if (form.picked.length < wanted && !form.picked.includes(+x)) form.picked.push(+x);
    form.search = ''; form.at = 0; render();
    const box = $('search'); if (box) box.focus();
  },
  hold() { if (form.picked.length) return add(form.picked.map(i => 'hold ' + i)); },
  count(x) {
    const n = prompt(`How many resources are on ${info.cards[+x].name}?`, answer.counters[x] || 0);
    if (n !== null && /^\d+$/.test(n.trim())) return add([`count ${x} ${n.trim()}`]);
  },
  options(x) { form.options = form.options === +x ? null : +x; render(); },  // a card with a choice
  drop(x) { return add(['drop ' + x]); },
  inPlay(x) { form.inPlay = form.inPlay === +x ? null : +x; render(); },  // a card in play that may be wrong
  back(x) { return add(['hold ' + x]); },
  gone(x) { return add(['hold ' + x, 'drop ' + x]); },
  edit(x) { editing = x; render(); const box = $('number'); if (box) { box.focus(); box.select(); } },
  space(x) {
    const i = +x;
    if (answer.phase === 'empty') {
      if (form.tiles.includes(i)) form.tiles = form.tiles.filter(t => t !== i);
      else if (form.tiles.length < 4) form.tiles.push(i);
    } else if (placing !== null) {
      const move = places(placing).at[i];
      if (move !== undefined) return add(['move ' + move]);
      return;
    } else if (moving !== null) {
      const from = moving; moving = null;
      if (from !== i) return add([`tile ${from} ${i}`]);
    } else if (tilesOf(answer).includes(i)) moving = i;
    render();
  },
};

const places = m => (answer.places || {})[m];
const pickLimit = () => answer.phase === 'empty' ? 10 : answer.phase === 'reveal' ? answer.draw + answer.look + answer.search : 10;

// ---------------------------------------------------------------- drawing

function hexes() {
  const kind = {};
  const put = (list, name) => (list || []).forEach(i => { kind[i] = name; });
  put(answer.ocean_tiles, 'sea'); put(answer.greeneries, 'green'); put(answer.cities, 'city'); put(answer.special, 'special');
  put(answer.neutral_cities, 'ncity'); put(answer.neutral_greeneries, 'ngreen');
  if (answer.phase === 'empty') form.tiles.forEach((t, i) => { kind[t] = i < 2 ? 'ncity' : 'ngreen'; });
  if (answer.phase === 'corporation') game.steps[0][0].split(' ').slice(3, 7).forEach((t, i) => { kind[t] = i < 2 ? 'ncity' : 'ngreen'; });
  put(answer.last, 'green');
  const fill = {sea: 'var(--sea)', green: 'var(--leaf)', city: 'var(--city)', special: 'var(--own)', ncity: '#77716f', ngreen: '#3b6135'};
  const word = {sea: 'ocean', green: 'green', city: 'city', special: 'tile', ncity: 'city', ngreen: 'green'};
  return info.board.map((s, i) => {
    const cx = 34 + (s.x - Math.abs(s.row - 4) / 2) * 60, cy = 34 + s.row * 52;
    const points = [0, 1, 2, 3, 4, 5].map(k => {
      const a = Math.PI / 180 * (60 * k - 90);
      return `${(cx + 32 * Math.cos(a)).toFixed(1)},${(cy + 32 * Math.sin(a)).toFixed(1)}`;
    }).join(' ');
    const bonus = 'P'.repeat(s.plants) + 'S'.repeat(s.steel) + 'T'.repeat(s.titanium) + 'C'.repeat(s.cards);
    const text = kind[i] ? word[kind[i]] : s.noctis ? 'Noctis' : bonus;
    const spot = placing !== null && places(placing);
    const edge = spot && spot.at[i] !== undefined ? `stroke="var(--hot)" stroke-width="${spot.usual === i ? 5 : 2.5}"` : moving === i || fresh.includes(i) || (answer.last || []).includes(i) ? 'stroke="var(--hot)" stroke-width="4"' : `stroke="${s.ocean ? 'var(--sea)' : 'var(--line)'}" stroke-width="1.5"`;
    return `<g class="space" data-do="space" data-x="${i}"><polygon points="${points}" fill="${kind[i] ? fill[kind[i]] : 'var(--deep)'}" ${edge}/>` +
      `<text x="${cx}" y="${cy + 4}" ${kind[i] && kind[i][0] !== 'n' ? 'style="fill:#1b0805"' : ''}>${text}</text></g>`;
  }).join('');
}

function left() {
  const help = answer.phase === 'empty' ? 'Click the neutral tiles: first the two cities, then the two greeneries. Click again to remove.'
    : placing !== null ? 'Click an outlined space for the tile. The thickest outline is the engine\'s choice.'
    : moving !== null ? 'Now click where that tile really is, or take it off the map. Click it again to leave it.'
      : fresh.length ? 'New tiles are outlined. Placed elsewhere, or not at all? Click the tile, then its real space, or remove it.'
        : 'Wrong tile? Click it, then its right space, or remove it.';
  const box = (label, name, shown) => `<div class="box"><small>${label}</small>${number(name, answer[name], shown)}</div>`;
  const track = answer.temp === undefined ? '' : `<div class="row five">${box('Temperature', 'temp', (-30 + 2 * answer.temp) + ' °C')}` +
    `${box('Oxygen', 'oxygen', answer.oxygen + '%')}<div class="box"><small>Oceans</small><b>${answer.oceans} / 9</b></div>${box('TR', 'tr', answer.tr)}` +
    `<div class="box"><small>Points now</small><b>${answer.points}</b></div></div>`;
  const remove = moving === null ? '' : '<div class="chips"><button data-do="untile">Remove this tile</button></div>' +
    '<p class="note">Takes back the bonus of its space, the M€ for oceans beside it, and the step of an ocean or greenery. Correct by hand what your cards gave for it.</p>';
  return track + `<svg viewBox="0 0 548 486" aria-label="Map">${hexes()}</svg><p class="note">${help} P plant, S steel, T titanium, C card.</p>${remove}`;
}

function number(name, value, shown) {
  if (editing === name) return `<input id="number" data-name="${name}" inputmode="numeric" value="${name === 'temp' ? -30 + 2 * value : value}">`;
  return `<button class="edit" data-do="edit" data-x="${name}" title="Click to correct"><b>${shown}</b></button>`;
}

function card(i, how) {
  const c = info.cards[i];
  return `<button class="card ${how.cls || ''}" ${how.do ? `data-do="${how.do}" data-x="${how.x ?? i}"` : 'disabled'} ${how.cls ? `aria-pressed="${how.cls === 'on'}"` : ''}>` +
    `<b><span>${esc(c.name)}</span><span>${c.cost} M€</span></b><small>${c.tags.map(t => t.toLowerCase()).join(', ')}${c.type === 'EVENT' ? ' (event)' : ''}</small><small>${esc(c.text)}</small>${how.note ? `<small><strong>${esc(how.note)}</strong></small>` : ''}</button>`;
}

// Names that hold the text, those that begin with it first.
function matches(items, text, gone) {
  const query = text.trim().toLowerCase();
  return items.map((c, i) => [c.name.toLowerCase(), i]).filter(([n, i]) => query && n.includes(query) && !gone.has(i))
    .sort((a, b) => b[0].startsWith(query) - a[0].startsWith(query) || (a[0] < b[0] ? -1 : 1)).slice(0, 8);
}
function corpPicker() {
  const starts = matches(info.corps, form.corpSearch, new Set(form.corps));
  form.corpFound = starts.map(x => x[1]);
  return `<div class="found"><input id="corpsearch" autocomplete="off" aria-label="Corporation" placeholder="Type part of a corporation name, Enter to add" value="${esc(form.corpSearch)}" ${form.corps.length >= 2 ? 'disabled' : ''}>` +
    (starts.length ? `<div class="list">${starts.map(([, i], k) => `<button class="${k === form.corpAt ? 'at' : ''}" data-do="pickCorp" data-x="${i}">${esc(info.corps[i].name)}</button>`).join('')}</div>` : '') +
    `</div><div class="chips">${form.corps.map(i => `<button data-do="unpickCorp" data-x="${i}" title="Remove">${esc(info.corps[i].name)} ×</button>`).join('')}</div>`;
}

function picker(count, taken) {
  const starts = matches(info.cards, form.search, new Set([...(taken || []), ...form.picked]));
  form.found = starts.map(x => x[1]);
  return `<p>${form.picked.length} of ${count} cards entered</p><div class="found"><input id="search" autocomplete="off" placeholder="Type part of a card name, Enter to add" value="${esc(form.search)}" ${form.picked.length >= count ? 'disabled' : ''}>` +
    (starts.length ? `<div class="list">${starts.map(([, i], k) => `<button class="${k === form.at ? 'at' : ''}" data-do="pick" data-x="${i}">${esc(info.cards[i].name)} <span class="tag">${info.cards[i].cost} M€</span></button>`).join('')}</div>` : '') +
    `</div><div class="chips">${form.picked.map(i => `<button data-do="unpick" data-x="${i}" title="Remove">${esc(info.cards[i].name)} ×</button>`).join('')}</div>`;
}

function middle() {
  if (answer.phase === 'empty') return `<h2>Your ten cards</h2>${picker(10)}`;
  if (answer.phase === 'corporation') return `<h2>Your ten cards: click to take or leave (3 M€ each)</h2><div class="scroll"><div class="cards">${offer()}</div></div>`;
  const res = PARTS.map(p => `<div class="box"><small>${LABEL[p]}</small>${number(p, answer[p], answer[p])} <em>${number(p + '_prod', answer[p + '_prod'], (answer[p + '_prod'] >= 0 ? '+' : '') + answer[p + '_prod'])}</em></div>`).join('');
  const tags = answer.tags.map((n, t) => n ? `${TAGS[t]} ${n}` : '').filter(Boolean).join(' · ') || 'none yet';
  const legal = new Map((answer.legal || []).map(m => [m.m, m]));
  const hand = answer.hand.map(i => {
    const name = info.cards[i].name;
    const plays = [...legal.values()].filter(m => m.name === `[${name}]` || m.name === `[${name} (b)]` || m.name.startsWith(`[${name}: `));
    return card(i, {cls: plays.length ? 'on' : 'off', do: plays.length > 1 ? 'options' : plays.length ? 'place' : '', x: plays.length > 1 ? i : plays.length ? plays[0].m : '', note: plays.length === 1 ? plays[0].note : ''}) +
      (form.options === i ? `<div class="chips">${plays.map(m => `<button data-do="place" data-x="${m.m}">${step(m)}</button>`).join('')}</div>` : '');
  }).join('');
  const played = answer.played.map(i => `<button class="edit" data-do="inPlay" data-x="${i}" title="Click to correct or remove">${esc(info.cards[i].name)}${answer.counters[i] ? ` (${answer.counters[i]})` : ''}</button>`).join(', ') || 'nothing yet';
  const wrong = form.inPlay === undefined || form.inPlay === null ? '' : `<div class="chips"><b>${esc(info.cards[form.inPlay].name)}:</b><button data-do="back" data-x="${form.inPlay}">Not played: back to my hand</button>` +
    `<button data-do="gone" data-x="${form.inPlay}">Remove from the game</button><button data-do="count" data-x="${form.inPlay}">Correct the resources on it</button></div>` +
    '<p class="note">Numbers and tiles stay as they are: click them to correct them.</p>';
  return `<div class="row">${res}</div><p class="tag">Tags: ${tags}</p><h2>Hand: ${answer.hand.length} (highlighted: playable now, click to play)</h2>` +
    `<div class="scroll"><div class="cards">${hand}</div><p class="tag">In play (click one that is wrong): ${played}</p>${wrong}` +
    (answer.phase === 'reveal' ? '' :  // only one search box at a time
      `<details ${form.fix ? 'open' : ''}><summary>Correct the hand</summary><p class="note">Cards you played or sold can come back too. Numbers and tiles stay: correct those by clicking them.</p>${picker(10, answer.hand)}<div class="chips"><button data-do="hold" ${form.picked.length ? '' : 'disabled'}>Add these to my hand</button>` +
    `${answer.hand.map(i => `<button data-do="drop" data-x="${i}">Remove ${esc(info.cards[i].name)}</button>`).join('')}</div></details>`) + '</div>';
}

const step = m => esc(m.name) + (m.note ? ` <span class="tag">(${esc(m.note)})</span>` : '');
const offer = () => answer.offer.map(i => card(i, {cls: form.take.has(i) ? 'on' : 'off', do: 'toggle'})).join('');
const best = x => x.tested || x;  // played out, else the net's guess
const expect = x => (x.locked ? '<b>Win is certain</b><span>whatever cards come up · </span>' : '') + (x.tested ? `<b>${(x.tested.win * x.tested.vp).toFixed(1)}</b><span>points on average (0 if lost) · wins ${percent(x.tested.win)} of ${x.tested.games} games · ${x.tested.vp.toFixed(1)} VP when won · net guessed ${percent(x.win)}</span>`
  : `<b>${percent(x.win)}</b><span>to win · ${x.missing.toFixed(1)} steps short on average · ${Math.round(x.vp)} VP</span>`);

function sets(choices) {
  const chosen = [...form.take].sort((a, b) => a - b).join();
  return choices.map((c, k) => `<div class="plan ${k ? '' : 'best'}"><div class="head">${expect(c)}<button data-do="choice" data-x="${k}">${c.take.join() === chosen ? 'Selected' : 'Select'}</button></div>` +
    `<div>${c.take.map(i => esc(info.cards[i].name)).join(', ') || 'Take nothing'}</div></div>`).join('');
}

function right() {
  if (busy) return '<h2>Playing out the best plans…</h2>';
  if (answer.phase === 'empty') {
    const ready = form.corps.length === 2 && form.tiles.length === 4 && form.picked.length === 10;
    return `<h2>Your two corporations</h2>${corpPicker()}<p class="note">Neutral tiles: ${form.tiles.length} of 4 on the map. Cards: ${form.picked.length} of 10.</p>` +
      `<button class="main" data-do="setup" ${ready ? '' : 'disabled'}>Which corporation and cards?</button><p class="note">No game at hand? “Deal me a game” shuffles one, and cards then turn up by themselves.</p>`;
  }
  if (answer.phase === 'corporation') {
    const mine = answer.corps.find(c => c.corp === form.corp);
    const tabs = answer.corps.map(c => `<button data-do="corp" data-x="${c.corp}" class="${c.corp === form.corp ? 'main' : ''}">${esc(info.corps[c.corp].name)}: ${percent(best(c.choices[0]).win)}</button>`).join('');
    return `<h2>Choose a corporation, then cards</h2><div class="chips">${tabs}</div><p class="note">${esc(info.corps[form.corp].text)}</p>` +
      `<button class="main" data-do="begin" ${form.take.size > mine.most ? 'disabled' : ''}>Start as ${esc(info.corps[form.corp].name)} with ${form.take.size} cards</button><div class="scroll">${sets(mine.choices)}</div>`;
  }
  if (answer.phase === 'reveal') {
    const need = pickLimit();
    const both = answer.draw && answer.look;
    const why = both ? `Enter the ${answer.draw} card(s) you drew first, then the ${answer.look} you ${answer.price ? 'may buy' : 'look at'}` : answer.look ? (answer.price ? `Enter the ${need} card(s) you may buy` : `Enter the ${need} cards you look at`) : answer.search ? 'Enter the card Search For Life turned up' : `Enter the ${need} card(s) you drew`;
    return `<h2>${why}</h2>${both && form.picked.length < need ? `<p class="note">Next: ${form.picked.length < answer.draw ? 'a card you drew' : answer.price ? 'a card you may buy' : 'a card you look at'}</p>` : ''}${picker(need, answer.seen)}<button class="main" data-do="reveal" ${form.picked.length === need ? '' : 'disabled'}>Continue</button>`;
  }
  if (answer.phase === 'choose') {
    return `<h2>${answer.price ? 'Buy cards (3 M€ each)' : `Keep up to ${answer.keep}`}: click to take or leave</h2><div class="cards">${offer()}</div>` +
      `<button class="main" data-do="take" ${form.take.size > answer.most ? 'disabled' : ''}>${answer.price ? 'Buy' : 'Keep'} ${form.take.size}</button><h2>Best choices</h2><div class="scroll">${sets(answer.choices)}</div>`;
  }
  const last = (answer.last || []).length;
  if (answer.phase === 'over') return `<h2>Game over</h2><div class="plan best"><div class="head"><b>${answer.won ? 'Won' : 'Lost'}</b><span>${answer.points} VP${answer.won ? '' : ` · ${answer.missing.toFixed(0)} steps short`}</span></div>${last ? `<p>Turn your last plants into ${last} greener${last > 1 ? 'ies' : 'y'}: outlined on the map, already counted in the points.</p>` : ''}</div>`;
  const plans = answer.plans.map((p, k) => `<div class="plan ${k ? '' : 'best'}"><div class="head">${expect(p)}<button class="${k ? '' : 'main'}" data-do="plan" data-x="${k}">Do all</button></div>` +
    `<div class="steps">${p.moves.map((m, j) => j ? `<button disabled>${step(m)}</button>` : `<button data-do="move" data-x="${m.m}" title="Do only this step">${step(m)}</button>`).join('')}</div></div>`).join('');
  const chosen = placing !== null && answer.legal.find(m => m.m === placing);
  const asking = chosen ? `<div class="plan best"><p><b>${step(chosen)}</b>: click an outlined space on the map</p><div class="chips"><button data-do="usual">Use the engine's space</button><button data-do="cancel">Cancel</button></div></div>` : '';
  const more = answer.plans.some(p => p.single) ? '<p class="note">Found when choosing the cards. <button data-do="compare">Compare other plans</button></p>' : '';
  return `<h2>${answer.phase === 'discard' ? 'Mars University: discard a card to draw one?' : 'Best plans up to the next draw or the end of the generation'}</h2>${more}${asking}<div class="scroll">${plans}` +
    `<details ${placing !== null ? 'open' : ''}><summary>Any other move</summary><div class="chips">${answer.legal.map(m => `<button data-do="place" data-x="${m.m}" class="${placing === m.m ? 'main' : ''}">${step(m)}</button>`).join('')}</div></details></div>`;
}

function render() {
  if (!info) return;
  $('left').innerHTML = left(); $('middle').innerHTML = middle(); $('right').innerHTML = right();
  $('error').textContent = error;
  $('where').textContent = answer.generation ? `${info.corps[answer.corp].name} · generation ${answer.generation} of 14` + (answer.win !== undefined && answer.phase !== 'over' ? ` · ${percent(best((answer.plans || answer.choices || [])[0] || answer).win)} to win` : '') : `net ${info.net}`;
}

function onClick(e) {
  const at = e.target.closest('[data-do]');
  if (!at || at.disabled || busy) return;
  Promise.resolve(actions[at.dataset.do](at.dataset.x)).catch(() => { busy = false; error = 'the advisor does not answer: is web/server.py running?'; render(); });
}
function onInput(e) {
  if (e.target.id === 'search') {
    form.search = e.target.value; form.at = 0; form.fix = answer.phase !== 'empty' && answer.phase !== 'reveal';
    render();
    const box = $('search'); box.focus(); box.setSelectionRange(form.search.length, form.search.length);
  } else if (e.target.id === 'corpsearch') {
    form.corpSearch = e.target.value; form.corpAt = 0; render();
    const box = $('corpsearch'); box.focus(); box.setSelectionRange(form.corpSearch.length, form.corpSearch.length);
  }
}
function onKey(e) {
  if (e.target.id === 'search') {
    if (e.key === 'ArrowDown') form.at = Math.min(form.at + 1, form.found.length - 1);
    else if (e.key === 'ArrowUp') form.at = Math.max(form.at - 1, 0);
    else if (e.key === 'Enter' && form.found.length) { e.preventDefault(); actions.pick(form.found[form.at]); return; } else return;
    e.preventDefault(); render(); $('search').focus();
  } else if (e.target.id === 'corpsearch') {
    if (e.key === 'ArrowDown') form.corpAt = Math.min(form.corpAt + 1, form.corpFound.length - 1);
    else if (e.key === 'ArrowUp') form.corpAt = Math.max(form.corpAt - 1, 0);
    else if (e.key === 'Enter' && form.corpFound.length) { e.preventDefault(); actions.pickCorp(form.corpFound[form.corpAt]); return; } else return;
    e.preventDefault(); render(); $('corpsearch').focus();
  } else if (e.target.id === 'number') {
    if (e.key === 'Escape') { editing = null; render(); }
    if (e.key === 'Enter') {
      const name = editing, value = Math.round(name === 'temp' ? (+e.target.value + 30) / 2 : +e.target.value);
      editing = null;
      if (Number.isFinite(value)) add([`set ${name} ${value}`]); else render();
    }
  }
}

async function main() {
  info = await (await fetch('/cards')).json();
  document.addEventListener('click', onClick);
  document.addEventListener('input', onInput);
  document.addEventListener('keydown', onKey);
  try { game = JSON.parse(localStorage.getItem('mars-advisor')) || game; } catch (e) { /* start afresh */ }
  await reload();
}
if (typeof module === 'undefined') main();
else module.exports = {main, actions, get answer() { return answer; }, get error() { return error; }, get form() { return form; }, get game() { return game; }, get placing() { return placing; }};
