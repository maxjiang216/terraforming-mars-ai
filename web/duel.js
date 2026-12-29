'use strict';
// Advice in a game with two players, or up to five (build/table). The game is a list of events (src/duel_advisor.hpp); every change sends
// the whole list, so undo is dropping the last step. We are player 0, the others follow in turn order.
const $ = id => document.getElementById(id);
const RES = ['M€', 'Steel', 'Titanium', 'Plants', 'Energy', 'Heat'];
const TAGS = ['Science', 'Building', 'Space', 'Plant', 'Microbe', 'Animal', 'City', 'Earth', 'Jovian', 'Power'];
const MILESTONES = [['Terraformer', 35], ['Mayor', 3], ['Gardener', 3], ['Builder', 8], ['Planner', 16]];
const AWARDS = ['Landlord', 'Banker', 'Scientist', 'Thermalist', 'Miner'];
const PLACE = 11, PASS = 0, END = 1;
// Icons, the same as in viewer/duel_player.html, drawn on a 24 x 24 grid: [disc colour, shape].
const ICON={
'M€':['#f2c230','<text x="12" y="16.500" style="font:700 11px Barlow,sans-serif;fill:#4a3200">M€</text>'],
Steel:['#8a5a34','<path d="M5 15l3-5h8l3 5z" fill="#f0d3b4"/><path d="M8 10l2-3h4l2 3z" fill="#cfa67c"/>'],
Titanium:['#3a3d45','<path d="M12 4l2.300 5 5.500.600-4.100 3.700 1.200 5.400L12 16l-4.900 2.700 1.200-5.400L4.200 9.600 9.700 9z" fill="#f4c542"/>'],
Plant:['#2f8a3a','<path d="M5 19C4 10 9 5 19 5c0 10-5 14-12 12.500M5 19c2-5 5-8 9-9.500" fill="#d9f7c4" stroke="#1d5a26" stroke-width="1.300"/>'],
Energy:['#7b3fb5','<path d="M13.500 3L6 13.500h5L10 21l8-11h-5.200z" fill="#ffe45c"/>'],
Heat:['#d8421f','<path d="M12 3c1 4 5.500 5.500 5.500 11A5.500 5.500 0 0 1 12 20a5.500 5.500 0 0 1-5.500-6c0-2.500 1.500-3.500 2-5.500 1.500 1 2 2 2 3.500C12 10 12.500 6.500 12 3z" fill="#ffd08a"/>'],
Science:['#f4f4f4','<g fill="none" stroke="#2a4b8d" stroke-width="1.400"><ellipse cx="12" cy="12" rx="8" ry="3.200"/><ellipse cx="12" cy="12" rx="8" ry="3.200" transform="rotate(60 12 12)"/><ellipse cx="12" cy="12" rx="8" ry="3.200" transform="rotate(120 12 12)"/></g><circle cx="12" cy="12" r="1.700" fill="#2a4b8d"/>'],
Building:['#8a5a34','<path d="M4 12l8-7 8 7h-2.500v6.500h-11V12z" fill="#fbe6cf"/><path d="M10.500 14h3v4.500h-3z" fill="#8a5a34"/>'],
Space:['#1b1b22','<path d="M12 3.500c3 2 4 5.500 4 9l2.500 3v2.500l-4-1.500h-5l-4 1.500v-2.500l2.500-3c0-3.500 1-7 4-9z" fill="#f4c542"/><circle cx="12" cy="10" r="1.700" fill="#1b1b22"/>'],
Microbe:['#8cc63f','<g stroke="#24420c" stroke-width="1.300" fill="#e9ffd0"><ellipse cx="12" cy="12" rx="5.500" ry="4"/><path d="M7 9L4.500 6.500M12 8V4.500M17 9l2.500-2.500M7 15l-2.500 2.500M12 16v3.500M17 15l2.500 2.500"/></g>'],
Animal:['#4f8a2e','<g fill="#eaffd8"><ellipse cx="12" cy="15" rx="4.200" ry="3.500"/><circle cx="6.500" cy="11" r="1.900"/><circle cx="10" cy="7.500" r="1.900"/><circle cx="14" cy="7.500" r="1.900"/><circle cx="17.500" cy="11" r="1.900"/></g>'],
City:['#aeb4bf','<path d="M4.500 19v-8H9V5h5v5h5.500v9z" fill="#2c3340"/><path d="M10.500 7h2v2h-2zM10.500 11h2v2h-2zM6 13h1.500v2H6zM16 12.500h2v2h-2z" fill="#ffe08a"/>'],
Earth:['#2467b3','<path d="M6 7c3-3 6-2.500 6-.500S9.500 9 10 11s-2 2.500-3.500 1S4 9 6 7zM14 11c3-1 5.500 0 5 2.500S16 19 14.500 18 12 12 14 11z" fill="#7fd07a"/>'],
Jovian:['#e0a15c','<path d="M3.500 9h17M2.500 13h19M4.500 17h15" stroke="#8d4f1d" stroke-width="2"/><ellipse cx="15.500" cy="14.500" rx="2.400" ry="1.500" fill="#c0392b"/>'],
Event:['#d9b13b','<path d="M7 5l9 7-9 7z" fill="#3a2a05"/>'],
Temperature:['#b3261e','<path d="M10 5a2 2 0 0 1 4 0v8a4 4 0 1 1-4 0z" fill="#fff"/><circle cx="12" cy="16" r="2.300" fill="#e2622f"/><path d="M11.200 8h1.600v7h-1.600z" fill="#e2622f"/>'],
Oxygen:['#dfeefa','<text x="12" y="16" style="font:700 10.500px Barlow,sans-serif;fill:#1c4a75">O₂</text>'],
Oceans:['#2f86cc','<path d="M12 4c3.500 4.500 5.500 7 5.500 10a5.500 5.500 0 0 1-11 0C6.500 11 8.500 8.500 12 4z" fill="#dff2ff"/>'],
TR:['#c85a2e','<text x="12" y="16.500" style="font:700 11px Barlow,sans-serif;fill:#fff">TR</text>'],
Generation:['#5b6b7a','<path d="M12 6v6l4 2.500" fill="none" stroke="#fff" stroke-width="2.200"/>']};
ICON.Plants=ICON.Plant;ICON.Power=ICON.Energy;
const icon=n=>`<svg class="ic" viewBox="0 0 24 24" role="img" aria-label="${n}"><circle cx="12" cy="12" r="11.500" fill="${ICON[n][0]}"/>${ICON[n][1]}</svg>`;
ICON.Card = ['#f2ece4', '<path d="M8 5h8v14H8z" fill="#c85a2e" stroke="#5c2a14" stroke-width="1.300"/>'];
const inMap = (n, x, y, size) => `<g transform="translate(${(x - size / 2).toFixed(1)} ${(y - size / 2).toFixed(1)}) scale(${(size / 24).toFixed(3)})"><circle cx="12" cy="12" r="11.500" fill="${ICON[n][0]}"/>${ICON[n][1]}</g>`;
const capital = t => t[0] + t.slice(1).toLowerCase();
const tagIcons = c => c.tags.map(capital).filter(t => ICON[t]).map(icon).join('') + (c.type === 'EVENT' ? icon('Event') : '');
let info = null, id = {}, corpId = {}, answer = {phase: 'empty'}, busy = false, error = '';
let game = {steps: []}, form = blank(), editing = null, preview = 0, tile = null, last = null;

function blank() { return {mode: 1, starter: 0, draft: 0, players: info && info.seats > 2 ? info.seats : 2, corps: [], corpSearch: '', corpAt: 0, picked: [], take: null, corp: null, search: '', at: 0, sell: 1, card: null, fix: false}; }
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
const line = steps => steps.flat().join(';');
const percent = x => (100 * x).toFixed(x > 0.995 || x < 0.005 ? 1 : 0) + '%';
const signed = (x, n = 0) => (x < 0 ? '−' : '+') + Math.abs(x).toFixed(n);
const key = q => `<i class="key k${q}"></i>`;
const card = n => info.cards[id[n]];
// With more than two players: the colour of each, us first, as in the phone game; click a player's square to change it.
const COLORS = {blue: '#3987e5', green: '#35c26b', red: '#e8453c', yellow: '#f0cc32', purple: '#a968e8'};
let colors = Object.keys(COLORS);
function paint() { const root = document.documentElement; if (root && info.seats > 2) colors.forEach((c, q) => root.style.setProperty(`--p${q}`, COLORS[c])); }
const count = () => answer.state ? answer.state.p.length : 2;
const others = () => Array.from({length: count() - 1}, (_, k) => k + 1);
// P1 is who began the game; the engine counts from us instead.
const seat = q => { const [, , first, , n] = game.steps[0][0].split(' ').map(Number); return 'P' + ((q - first + (n || 2)) % (n || 2) + 1); };
// What a player is called: with one opponent just that, else by corporation.
const nameOf = q => !q ? 'you' : count() === 2 ? 'the opponent' : answer.state.p[q].corp || seat(q);
const Name = q => { const n = nameOf(q); return n[0].toUpperCase() + n.slice(1); };
const foes = () => answer.state && answer.state.turn > 0 && ['act', 'place', 'reveal', 'discard'].includes(answer.phase);

// Only what cannot be seen is asked, and only at our turn or before our research (user), for all others at once: the
// numbers that tell how they paid and what they did; the hands once a generation.
const owed = q => answer.owed ? answer.owed[q] : 0;
const unsure = () => answer.unsure || [];
const syncing = () => answer.phase === 'hands' || (answer.phase !== 'oceans' && (missing().length > 0 || !!answer.ask));
// The amounts to ask: player, resource, how much of it may have been used otherwise.
function missing() {
  const list = [];
  for (const q of others()) for (const [r, n] of [[1, 'steel'], [2, 'titanium'], [5, 'heat']]) {
    const sum = unsure().filter(u => u.q === q).reduce((sum, u) => sum + u[n], 0), most = r === 5 ? Math.min(sum, answer.state.p[q].stock[5]) : sum;
    if (most || (r === 5 && (answer.warm || []).includes(q))) list.push({q, r, most, k: `${q} ${r}`});
  }
  return list;
}
// Numbers that tell what happened (answer.ask, answer.ways): what the phone shows now is typed, and the moves are changed
// to the way that gives it. Returns the corrections still needed if none does, or nothing after an error.
const askKey = a => `${a.q} ${a.f}`;
const askValue = k => (form.sync || {})[askKey(answer.ask[k])] ?? answer.ways[0].have[k];
const askLabel = a => a.f.startsWith('stock') ? [RES[a.f[5]], `${RES[a.f[5]]} now`] : a.f.startsWith('prod') ? [RES[a.f[4]], `${RES[a.f[4]]} production now`] : a.f === 'tr' ? ['TR', 'TR now'] : ['Card', `Resources on ${esc(info.cards[a.f.slice(3)].name)} now`];
const askRow = (a, k) => `<label><span>${icon(askLabel(a)[0])} ${askLabel(a)[1]}</span><input data-sync="${askKey(a)}" id="sync-${askKey(a).replace(/ /g, '-')}" autocomplete="off" value="${esc(askValue(k))}"></label>`;
// One block for each player, so that each is looked at once on the phone; `more` gives further rows of a player.
const byPlayer = more => [...others(), 0].map(q => [q, more(q) + (answer.ask || []).map((a, k) => a.q === q ? askRow(a, k) : '').join('')])
  .filter(([, rows]) => rows).map(([q, rows]) => `<h2>${key(q)}${esc(Name(q))}</h2><div class="sync">${rows}</div>`).join('');
async function settle() {
  if (busy) return null;
  const a = answer, have = (a.ask || []).map((_, k) => String(askValue(k)).trim().replace('−', '-'));
  const bad = have.findIndex(t => !/^-?\d+$/.test(t));
  if (bad >= 0) { error = `${Name(a.ask[bad].q)}: ${askLabel(a.ask[bad])[1]}?`; render(); return null; }
  const way = !have.length ? null : a.ways.find(w => w.have.join() === have.map(Number).join());
  if (!way) return have.flatMap((v, k) => +v === a.ways[0].have[k] ? [] : [a.ask[k].f.startsWith('on ') ? `count ${a.ask[k].f.slice(3)} ${+v}` : `set ${a.ask[k].q} ${a.ask[k].f} ${+v}`]);
  if (!way.edits.length) return [];
  const flat = game.steps.flat(), typed = form.sync;
  for (const [at, text] of way.edits) flat[at] = text;
  let n = 0, next;
  const steps = game.steps.map(s => s.map(() => flat[n++]));
  try { next = await ask(steps); } catch (e) { next = {error: 'the advisor does not answer'}; }
  if (next.error) { error = next.error; render(); return null; }
  // The way taken comes first now, so what was typed is what is expected.
  game = {steps}; show(next); form.sync = typed; return [];
}
const typed = k => { const [q, r] = k.split(' '); return (form.sync || {})[k] ?? (r === 'hand' ? '' : answer.state.p[q].stock[r]); };

async function post(path, body) { return (await fetch(path, {method: 'POST', body})).json(); }
const known = new Map();
// Cards drawn with our last action are asked when we see them, at our next turn or research.
// Steps of another player that need no question: what they looked at and bought shows in their hand at our turn, and a
// card changed with Mars University leaves its size as it is.
async function follow(steps) {
  let next = await ask(steps);
  for (let k = 0; k < 20 && !next.error && next.state; ++k) {
    const mine = !next.state.turn;
    const e = mine ? next.phase === 'reveal' && !next.left && !next.look && !next.search ? 'later' : ''  // drawn with our last action
      : next.phase === 'reveal' && next.look && !next.search ? `foekeep ${next.price ? 99 : next.keep}`
      : next.phase === 'discard' ? `foediscard ${next.state.p[next.state.turn].hand.length ? 1 : 0}` : '';
    if (!e) break;
    steps[steps.length - 1] = [...steps[steps.length - 1], e];
    next = await ask(steps);
  }
  return next;
}
async function ask(steps) {
  const k = line(steps);
  if (!known.has(k)) { const next = await post('/ask', k); if (next.error) return next; known.set(k, next); }
  return known.get(k);
}

async function add(events) {
  if (busy) return;
  const steps = [...game.steps, events];
  busy = true; error = ''; render();
  let next;
  try { next = await follow(steps); } catch (e) { next = {error: 'the advisor does not answer: is web/server.py --duel running?'}; }
  busy = false;
  if (next.error) { error = next.error; render(); return; }
  last = answer.state; game = {steps};
  show(next);
}
function show(next) {
  answer = next; form = {...blank(), fix: form.fix}; editing = tile = null; preview = 0;
  if (next.options && next.options[0].take) { form.take = new Set(next.options[0].take); form.corp = next.options[0].corp; }
  try { localStorage.setItem('mars-duel-advisor', JSON.stringify(game)); } catch (e) { /* private window */ }
  render();
}
async function reload() {
  busy = true; render();
  let next = game.steps.length ? await ask(game.steps) : {phase: 'empty'}, lost = 0;
  while (next.error && game.steps.length > 1) { game = {steps: game.steps.slice(0, -1)}; ++lost; next = await ask(game.steps); }
  if (next.error) { game = {steps: []}; next = {phase: 'empty'}; }
  if (lost) error = `The engine changed: the last ${lost} step(s) were taken back.`;
  busy = false; last = null; show(next);
}

const moveOf = m => 'move ' + m.join(' ');
const actions = {
  fresh() { if (game.steps.length && !confirm('Forget this game and start a new one?')) return; game = {steps: []}; error = ''; last = null; show({phase: 'empty'}); },
  async undo() { if (busy || !game.steps.length) return; game = {steps: game.steps.slice(0, -1)}; error = ''; await reload(); },
  async flag() {
    const note = prompt('What looks wrong here? (saved with the position)');
    if (note === null) return;
    const saved = await post('/flag', JSON.stringify({note, game: line(game.steps), advice: (answer.options || []).slice(0, 5)}));
    error = saved.ok ? 'Saved.' : 'Not saved.'; render();
  },
  mode(x) { form.mode = +x; form.corps = []; form.picked = []; render(); },
  starter(x) { form.starter = +x; render(); },
  draft(x) { form.draft = +x; render(); },
  players(x) { const at = Math.min((form.players - form.starter) % form.players, +x - 1); form.players = +x; form.starter = (form.players - at) % form.players; render(); },  // keeps our place
  pack() { return add(['pack ' + form.picked.map(n => id[n]).join(' ')]); },
  draw(x) { return add(['pick ' + id[x]]); },
  foetook(x) { return add(['foetook ' + id[x]]); },
  setup() { return add([`game ${form.mode} ${form.starter} ${form.draft}` + (form.players > 2 ? ` ${form.players}` : ''), 'mine ' + [...form.corps.map(c => corpId[c]), ...form.picked.map(n => id[n])].join(' ')]); },
  choice(x) { const o = answer.options[+x]; form.take = new Set(o.take); form.corp = o.corp; preview = +x; render(); },
  corp(x) { const k = answer.options.findIndex(o => o.corp === x); if (k >= 0) actions.choice(k); else { form.corp = x; render(); } },
  toggle(x) { form.take.has(x) ? form.take.delete(x) : form.take.add(x); render(); },
  // What the others buy is asked when it is seen: at our next turn.
  take() { const ids = [...form.take].map(n => id[n]).join(' '); return add([(answer.phase === 'corporation' ? `begin ${corpId[form.corp]} ` : 'take ') .concat(ids).trim(), ...(answer.phase === 'buy' ? ['foelater'] : [])]); },
  // What was not seen of another player's turn. How they paid goes into the move itself, so that M€ follow.
  async sync() {
    const seen = last, odd = await settle();
    if (!odd) return;
    const steps = game.steps.map(s => [...s]), where = steps.flatMap((s, i) => s.map((_, k) => [i, k])), tail = [...odd], ps = answer.state.p;
    const read = (k, what) => { const t = String(typed(k)).trim(); if (!/^\d+$/.test(t)) { error = what; render(); return null; } return +t; };
    const moved = {};
    for (const u of unsure()) moved[u.at] = [...u.m];
    for (const {q, r, k} of missing()) {
      const now = read(k, `${Name(q)}: how much ${RES[r].toLowerCase()}?`);
      if (now === null) return;
      let less = now - ps[q].stock[r];
      if (r === 5) continue;  // last, below: other answers can change the heat paid
      for (const u of unsure().filter(u => u.q === q).reverse()) {  // the last payment first; one after a payment that kept some uses none
        const used = r === 1 ? u.steel : u.titanium, kept = Math.min(used, Math.max(0, less));
        if (!kept && !(less > 0 && u.may & r)) continue;
        const m = moved[u.at];
        while (m.length < 7) m.push(m.length === 5 ? 255 : 0);
        m[6] += (kept === used ? 15 : kept) * (r === 1 ? 1 : 16); less -= kept;
      }
      if (less) tail.push(`set ${q} stock${r} ${now}`);
    }
    for (const at in moved) { const [i, k] = where[at]; steps[i][k] = 'move ' + moved[at].join(' '); }
    if (answer.phase === 'hands') {
      const n = others().map(q => owed(q) ? read(`${q} hand`, `${Name(q)}: how many cards?`) : ps[q].hand.length);
      if (n.includes(null)) return;
      tail.push('hands ' + n.join(' '));
    }
    let all = [...steps, [...tail, 'synced']]; const before = seen;
    busy = true; error = ''; render();
    let next;
    const wanted = missing().filter(x => x.r !== 5).map(x => [x.q, x.r, +String(typed(x.k)).trim()]);
    const heat = missing().filter(x => x.r === 5).map(x => [x.q, +String(typed(x.k)).trim()]);
    const fits = a => !a.error && wanted.every(([q, r, n]) => a.state.p[q].stock[r] === n);
    let note = odd.length ? 'No way to play that turn gives these numbers. Taken as typed.' : '';
    try {
      next = await ask(all);
      if (!fits(next) && wanted.length) {  // no payment gives that: the numbers as typed, M€ as they were
        all = [...game.steps, [...tail.filter(e => !wanted.some(([q, r]) => e.startsWith(`set ${q} stock${r} `))), ...wanted.map(([q, r, n]) => `set ${q} stock${r} ${n}`), 'synced']];
        next = await ask(all); note = `No way to pay gives that. Taken as typed; check the M€ of ${[...new Set(wanted.map(w => nameOf(w[0])))].join(', ')}.`;
      }
      for (const [q, n] of heat) {
        const less = next.error ? 0 : next.state.p[q].stock[5] - n;
        if (!less) continue;
        const but = e => [...all.slice(0, -1), [...all[all.length - 1].slice(0, -1), e, 'synced']];
        let steps = but(`heatpaid ${q} ${less}`), a = await ask(steps);
        if (a.error) { a = await ask(steps = but(`set ${q} stock5 ${n}`)); note = `No way to pay gives that. Taken as typed; check the M€ of ${nameOf(q)}.`; }
        all = steps; next = a;
      }
    } catch (e) { next = {error: 'the advisor does not answer'}; }
    busy = false;
    if (next.error) { error = next.error; render(); return; }
    game = {steps: all}; show(next); last = before; error = note; render();  // their new tiles stay marked
  },
  // The M€ typed tell who placed which ocean.
  async oceans() {
    const before = last, events = await settle();
    if (!events) return;
    const note = events.length ? 'No sharing out of the oceans gives that. Taken as typed.' : '';
    await add([...events, 'placed']);
    if (!error) { last = before; error = note; render(); }
  },
  foebuy(x) { return add(['foebuy ' + x]); },
  searched(x) { return add(['searched ' + x]); },
  foekeep(x) { return add(['foekeep ' + x]); },
  foediscard(x) { return add(['foediscard ' + x]); },
  offer() { return add(['offer ' + form.picked.map(n => id[n]).join(' ')]); },
  drew() { return add(['drew ' + form.picked.map(n => id[n]).join(' ')]); },
  reveal() { return add([(foes() ? 'foesearch ' : 'reveal ') + form.picked.map(n => id[n]).join(' ')]); },
  plan(x) { return add(answer.options[+x].moves.map(moveOf)); },
  // One action: the first step with its tiles, or the cards sold together.
  first(x) {
    const m = answer.options[+x].moves;
    let n = 1;
    while (n < m.length && (m[n][0] === PLACE || (m[n - 1][0] === 6 && m[n - 1][2]))) ++n;
    return add(m.slice(0, n).map(moveOf));
  },
  look(x) { preview = +x; render(); },
  move(x) { return add(['move ' + x]); },
  foesell() { return add(['foesell ' + form.sell]); },
  pick(x) {
    form.search = ''; form.at = 0;
    if (foes() && answer.phase === 'act') { const m = answer.plays[x]; if (m && (m.legal.length === 1 || !m.legal.some(o => o.tile))) return add([moveOf(m.legal[0].m)]); form.card = x; render(); return; }
    if (form.picked.length < limit() && !form.picked.includes(x)) form.picked.push(x);
    render(); const box = $('search'); if (box) box.focus();
  },
  pickCorp(x) {
    if (answer.phase === 'foe') return add([`foe ${corpId[x]} 99` + (count() > 2 ? ` ${answer.who}` : '')]).then(() => { const box = $('corpsearch'); if (box) box.focus(); });
    if (form.corps.length < 2 && !form.corps.includes(x)) form.corps.push(x);
    form.corpSearch = ''; form.corpAt = 0; render();
    const box = $(answer.phase === 'empty' && form.corps.length === 2 ? 'search' : 'corpsearch'); if (box) box.focus();
  },
  unpickCorp(x) { form.corps = form.corps.filter(n => n !== x); render(); },
  unpick(x) { form.picked = form.picked.filter(n => n !== x); render(); },
  edit(x) { editing = x; render(); const box = $('number'); if (box) { box.focus(); box.select(); } },
  space(x) {
    const at = (answer.legal || []).filter(m => m.m[0] === PLACE && m.m[1] === +x);
    if (answer.phase === 'place' && at.length === 1) return add([moveOf(at[0].m)]);
    if (answer.phase === 'place' && at.length) { form.space = +x; render(); return; }  // Flooding: whose money
    if (answer.phase === 'place' || !answer.state || !answer.state.p.at(-1).corp) return;
    if (tile !== null && tile !== +x && tileAt(tile) && !tileAt(+x)) return actions.moveTile(+x);
    tile = tile === +x ? null : +x; render();
  },
  // The tile went elsewhere: the placement in the game so far is changed, so bonuses and effects are those of the real space.
  async moveTile(to) {
    if (busy) return;
    const from = tile, [kind, owner] = tileAt(from), steps = game.steps.map(s => [...s]);
    tile = null;
    for (let i = steps.length - 1; i >= 0; --i) {
      const k = steps[i].findLastIndex(e => e.startsWith(`move ${PLACE} ${from} `));
      if (k < 0) continue;
      steps[i][k] = steps[i][k].replace(`move ${PLACE} ${from} `, `move ${PLACE} ${to} `);
      busy = true; error = ''; render();
      let next;
      try { next = await ask(steps); } catch (e) { next = {error: 'no answer'}; }
      busy = false;
      if (!next.error) { game = {steps}; last = null; return show(next); }
      break;
    }
    await add([`tile ${from} 0 0`, `tile ${to} ${kind} ${owner}`]);
    if (!error) { error = 'Tile moved, but its bonuses and costs stayed: correct the numbers by clicking them.'; render(); }
  },
  back(x) { return add(['untable ' + id[x], 'hold ' + id[x]]); },
  settile(x) { return add([`tile ${tile} ${x}`]); },
  goal(x) { return add([`goal ${x} ${(answer.state.milestone[x] + 1) % (count() + 1)}`]); },
  award(x) { return add([`award ${x} ${(answer.state.award[x] + 1) % (count() + 1)}`]); },
  hold() { return add(form.picked.map(n => 'hold ' + id[n])); },
  table(x) { return add(form.picked.map(n => `table ${x} ${id[n]}`)); },
  drop(x) { return add(['drop ' + id[x]]); },
  untable(x) { return add(['untable ' + id[x]]); },
  act(x) { const used = answer.state.p.some(p => p.used.includes(x)); return add([`act ${id[x]} ${used ? 0 : 1}`]); },
  count(x) { const n = prompt(`How many resources are on ${x}?`); if (n !== null && /^\d+$/.test(n.trim())) return add([`count ${id[x]} ${n.trim()}`]); },
  turn(x) { return add(['turn ' + x]); },
  paint(x) { form.paint = form.paint === +x ? null : +x; render(); },
  color(x) {  // whoever had it gets ours
    const q = form.paint, other = colors.indexOf(x);
    [colors[q], colors[other]] = [x, colors[q]]; form.paint = null;
    try { localStorage.setItem('mars-colors', JSON.stringify(colors)); } catch (e) { /* private window */ }
    paint(); render();
  },
  // The opponents were entered in the wrong order: the same game with them seated as clicked.
  async reseat(x) {
    form.order = [...(form.order || []), +x]; form.more = false;
    if (form.order.length < count() - 1) { render(); return; }
    const seats = others().sort((a, b) => seat(a) < seat(b) ? -1 : 1), entered = [], steps = game.steps.map(s => [...s]);
    let next = 0;
    steps.forEach((s, i) => s.forEach((e, k) => { if (e.startsWith('foe ')) { const [, corp, n, q] = e.split(' '); entered[q === undefined ? ++next : +q] = {i, k, corp, n}; } }));
    form.order.forEach((was, at) => { const {i, k, corp, n} = entered[was]; steps[i][k] = `foe ${corp} ${n} ${seats[at]}`; });
    busy = true; error = ''; render();
    let reply;
    try { reply = await ask(steps); } catch (e) { reply = {error: 'no answer'}; }
    busy = false; form.order = [];
    if (reply.error) { error = 'With that order the moves so far do not work (' + reply.error + ').'; render(); return; }
    game = {steps}; last = null; show(reply);
  },
  inPlay(x) { form.card = form.card === x ? null : x; render(); },
};

// ---------------------------------------------------------------- drawing

// The tile on a space as [kind, owner] of the event `tile`, or null.
function tileAt(i) {
  const s = answer.state;
  if (s.ocean.includes(i)) return [1, 0];
  for (const q of s.p.keys()) { const k = ['green', 'city', 'special'].findIndex(n => s.p[q][n].includes(i)); if (k >= 0) return [k + 2, q]; }
  return null;
}
const spacesOf = o => (o && o.moves || []).filter(m => m[0] === PLACE).map(m => m[1]);
function hexes() {
  const s = answer.state, kind = {}, claim = {}, old = new Set(last ? [...last.ocean, ...last.p.flatMap(p => [...p.green, ...p.city, ...p.special])] : []);
  if (s) {
    s.ocean.forEach(i => { kind[i] = ['ocean']; });
    s.p.forEach((p, q) => { ['green', 'city', 'special'].forEach(k => p[k].forEach(i => { kind[i] = [k, q]; })); p.claim.forEach(i => { claim[i] = q; }); });
  }
  const fill = {ocean: 'var(--sea)', green: 'var(--leaf)', city: 'var(--city)', special: 'var(--own)'}, drawn = {ocean: 'Oceans', green: 'Plant', city: 'City'}, gain = {P: 'Plant', S: 'Steel', T: 'Titanium', C: 'Card'};
  const legal = {}, plan = answer.options && !answer.options[0].take && !syncing() ? spacesOf(answer.options[preview]) : [];
  if (answer.phase === 'place') answer.legal.forEach(m => { const o = legal[m.m[1]]; if (!o || (m.score ?? -1e9) > (o.score ?? -1e9)) legal[m.m[1]] = m; });
  const best = Math.max(...Object.values(legal).map(m => m.score ?? -1e9));
  return info.board.map(([row, x, sea, noctis, bonus], i) => {
    const cx = 34 + (x - Math.abs(row - 4) / 2) * 60, cy = 34 + row * 52, t = kind[i], owner = t ? t[1] : claim[i];
    const points = [0, 1, 2, 3, 4, 5].map(k => { const a = Math.PI / 180 * (60 * k - 90); return `${(cx + 32 * Math.cos(a)).toFixed(1)},${(cy + 32 * Math.sin(a)).toFixed(1)}`; }).join(' ');
    const hot = tile === i || plan.includes(i) || legal[i], strong = tile === i || plan.includes(i);
    const edge = hot ? `stroke="var(--hot)" stroke-width="${strong ? 5 : 2}"` : t && last && !old.has(i) ? 'stroke="#fff" stroke-width="3"' : `stroke="${sea ? 'var(--sea)' : 'var(--line)'}" stroke-width="1.5"`;
    const note = legal[i] && legal[i].score !== undefined ? (legal[i].score === best ? 'best' : signed(legal[i].score - best, 1)) : t ? drawn[t[0]] ? '' : 'tile' : noctis ? 'Noctis' : '';
    const art = t ? drawn[t[0]] ? inMap(drawn[t[0]], cx, cy - 8, 22) : '' : [...bonus].map((b, k) => inMap(gain[b], cx + (k - (bonus.length - 1) / 2) * 17, cy - 11, 16)).join('');
    return `<g class="space" data-do="space" data-x="${i}"><title>space ${i}</title><polygon points="${points}" fill="${t ? fill[t[0]] : 'var(--deep)'}" ${edge}/>${art}<text x="${cx}" y="${cy + (t ? 1 : 7)}" ${t ? 'style="fill:#1b0805"' : ''}>${note}</text>` +
      (owner === undefined ? `<text x="${cx}" y="${cy + 20}" style="font-size:9px;opacity:.6">${i}</text>` : `<rect x="${cx - 6}" y="${cy + 7}" width="12" height="12" rx="2" fill="var(--p${owner})" stroke="#1b0805"/>`) + '</g>';
  }).join('');
}
function number(name, value, shown) {
  if (editing === name) return `<input id="number" data-name="${name}" inputmode="numeric" value="${value}">`;
  return `<button class="edit" data-do="edit" data-x="${name}" title="Click to correct">${shown ?? value}</button>`;
}
const s0 = () => answer.state;
function side(q) {
  const p = answer.state.p[q];
  const res = RES.map((n, r) => `<div class="box" title="${n}: in stock, production">${icon(n)} <b>${number(`${q} stock${r}`, p.stock[r])}</b> <em>${number(`${q} prod${r}`, p.prod[r], signed(p.prod[r]))}</em></div>`).join('');
  const names = [...p.played, ...p.events].map(n => `<button class="edit" data-do="inPlay" data-x="${esc(n)}" title="${esc(card(n).text)}">${tagIcons(card(n))} ${esc(n)}${p.on[n] ? ` (${p.on[n]})` : ''}${p.used.includes(n) ? ' ✓' : ''}</button>`).join(', ') || 'nothing yet';
  const wrong = form.card && [...p.played, ...p.events].includes(form.card) ? `<div class="chips">${q ? '' : `<button data-do="back" data-x="${esc(form.card)}">Not played: back to my hand</button>`}<button data-do="untable" data-x="${esc(form.card)}">Remove ${esc(form.card)}</button>${info.holders.includes(form.card) ? `<button data-do="count" data-x="${esc(form.card)}">Correct its resources</button>` : ''}${info.actions.includes(form.card) ? `<button data-do="act" data-x="${esc(form.card)}">Action ${p.used.includes(form.card) ? 'not used' : 'already used'}</button>` : ''}</div>` : '';
  return `<div class="side ${count() > 2 && s0().turn === q ? 'turn' : ''}" style="--who:var(--p${q})"><h2>${count() > 2 ? `<button class="edit" data-do="paint" data-x="${q}" title="Change the colour">${key(q)}</button>` : key(q)}${count() > 2 ? `${q ? '' : 'You, '}${seat(q)}` : q ? 'Opponent' : 'You'}: ${esc(p.corp)} · ${icon('TR')} ${number(`${q} tr`, p.tr)} · ${p.points} points${q ? ` · ${icon('Card')} ${answer.owed && answer.owed[q] ? '?' : number(`${q} hand`, p.hand.length)}` : ''}${s0().starter === q && count() > 2 ? ' · started' : ''}${p.passed ? ' · passed' : ''}</h2>${form.paint === q ? `<div class="chips">${Object.keys(COLORS).map(c => `<button data-do="color" data-x="${c}"><i class="key" style="background:${COLORS[c]}"></i>${c}</button>`).join('')}</div>` : ''}<div class="row">${res}</div>
<p class="tag">${p.tags.map((n, t) => n ? `<span title="${TAGS[t]}">${icon(TAGS[t])} ${n}</span>` : '').filter(Boolean).join(' &nbsp;') || 'no tags'}</p><p class="tag">In play (✓ action used): ${names}</p>${wrong}</div>`;
}
// The opponents: with one, under the map; with more, at the foot of the three columns, the last two on the right.
const below = list => answer.state ? list.filter(q => q < count() && answer.state.p[q].corp).map(side).join('') : '';
const column = (html, list) => count() > 2 ? `<div class="fill">${html}</div><div class="foot">${below(list)}</div>` : html;
function left() {
  const s = answer.state;
  if (!s || !s.p[0].corp) return `<svg viewBox="0 0 548 486" aria-label="Map">${hexes()}</svg>`;
  const by = x => x ? key(x - 1) : '';
  const goals = MILESTONES.map(([n, g], k) => `<button class="goal ${s.milestone[k] ? 'on' : ''}" data-do="goal" data-x="${k}" title="Click to correct who has it">${by(s.milestone[k])}${n} ${s.p.map(p => p.goals[k][0]).join(' : ')} / ${g}</button>`).join('') +
    AWARDS.map((n, k) => `<button class="goal ${s.award[k] ? 'on' : ''}" data-do="award" data-x="${k}" title="Award; click to correct who funded it">${by(s.award[k])}${n} ${s.p.map(p => p.goals[k][1]).join(' : ')}</button>`).join('');
  const whose = q => q ? count() > 2 ? esc(s.p[q].corp) + ':' : 'Their' : 'My';
  const kinds = [['Nothing', '0 0'], ['Ocean', '1 0'], ...[...s.p.keys()].flatMap(q => [[`${key(q)}${whose(q)} greenery`, `2 ${q}`], [`${key(q)}${whose(q)} city`, `3 ${q}`], [`${key(q)}${whose(q)} special tile`, `4 ${q}`]])];
  return `<p class="track"><span title="Generation">${icon('Generation')} <b>${s.gen}</b></span><span title="Temperature">${icon('Temperature')} <b>${number('0 temp', s.temp)} °C</b></span><span title="Oxygen">${icon('Oxygen')} <b>${number('0 oxygen', s.oxygen)}%</b></span><span title="Oceans">${icon('Oceans')} <b>${s.ocean.length}/9</b></span></p><svg viewBox="0 0 548 486" aria-label="Map">${hexes()}</svg>` +
    (tile !== null ? `<div class="chips"><b>${tileAt(tile) ? 'Click where this tile really is (bonuses follow). Or space' : 'Space'} ${tile} is really:</b>${kinds.map(([n, x]) => `<button data-do="settile" data-x="${x}">${n}</button>`).join('')}</div>` : '<p class="note">Outlined yellow: the selected advice. White: just placed. Tile on the wrong space? Click it, then the right space.</p>') +
    `<div class="chips">${goals}</div>${count() > 2 ? '' : below([1])}`;
}

function cardBox(n, how = {}) {
  const c = card(n);
  return `<button class="card ${how.cls || ''}" ${how.do ? `data-do="${how.do}" data-x="${esc(how.x ?? n)}"` : 'disabled'}><b><span>${tagIcons(c)} ${esc(n)}</span><span class="cost" title="${c.cost} M€">${icon('M€')} ${c.cost}</span></b><small>${esc(c.text)}</small>${how.note ? `<small><strong>${esc(how.note)}</strong></small>` : ''}</button>`;
}
const pool = () => { const s = answer.state, deck = (s ? answer.corporate : form.mode) ? info.corporate : info.base; return deck; };
const inGame = () => { const s = answer.state; return new Set(s ? [...s.p[0].hand, ...s.p.flatMap(p => [...p.played, ...p.events]), ...(answer.offered || []), ...(answer.kept || []), ...(answer.passed || [])] : []); };
const limit = () => answer.phase === 'empty' ? 10 : answer.phase === 'offer' ? 4 : answer.phase === 'pack' ? answer.need : answer.phase === 'drew' ? answer.late : answer.phase === 'reveal' ? foes() ? 1 : answer.draw + answer.look + answer.search : 10;
function matches() {
  const query = form.search.trim().toLowerCase(), gone = inGame();
  return !query ? [] : pool().filter(n => n.toLowerCase().includes(query) && !gone.has(n) && !form.picked.includes(n))
    .sort((a, b) => b.toLowerCase().startsWith(query) - a.toLowerCase().startsWith(query) || (a < b ? -1 : 1)).slice(0, 8);
}
function picker(count, note) {
  const list = matches();
  return `${count ? `<p>${form.picked.length} of ${count} cards entered</p>` : ''}<div class="found"><input id="search" autocomplete="off" placeholder="${note || 'Type part of a card name, Enter to add'}" value="${esc(form.search)}" ${count && form.picked.length >= count ? 'disabled' : ''}>` +
    (list.length ? `<div class="list">${list.map((n, k) => `<button class="${k === form.at ? 'at' : ''}" data-do="pick" data-x="${esc(n)}">${esc(n)} <span class="tag">${card(n).cost} M€${count || !answer.plays || answer.plays[n] ? '' : ' · not playable by the numbers here'}</span></button>`).join('')}</div>` : '') +
    `</div><div class="chips">${form.picked.map(n => `<button data-do="unpick" data-x="${esc(n)}" title="Remove">${esc(n)} ×</button>`).join('')}</div>`;
}

function middle() {
  if (answer.phase === 'empty') return `<h2>Your ten cards</h2>${picker(10)}`;
  if (answer.phase === 'corporation') return `<h2>Your ten cards: click to take or leave</h2><div class="scroll"><div class="cards">${answer.offered.map(n => cardBox(n, {cls: form.take.has(n) ? 'on' : 'off', do: 'toggle'})).join('')}</div></div>`;
  const p = answer.state.p[0], mine = answer.phase === 'act' && !foes() && !syncing();
  const hand = p.hand.map(n => {
    const plays = mine ? answer.legal.filter(m => m.m[0] === 9 && m.m[1] === id[n]) : [];
    const best = plays.reduce((a, b) => (b.score ?? -1e9) > (a ? a.score ?? -1e9 : -2e9) ? b : a, null);
    return cardBox(n, {cls: plays.length ? 'on' : 'off', do: plays.length > 1 ? 'inPlay' : plays.length ? 'move' : '', x: plays.length > 1 ? n : best ? best.m.join(' ') : '', note: [best && best.score !== undefined ? 'Played first: ' + loss(best.score) : '', plays.length === 1 ? best.note : ''].filter(Boolean).join(' · ')}) +
      (plays.length > 1 && form.card === n ? `<div class="chips">${plays.map(m => moveButton(m)).join('')}</div>` : '');
  }).join('');
  const extra = ['offer', 'pack'].includes(answer.phase) || answer.phase === 'reveal' || foes() ? '<p class="note">To correct cards, first finish the step on the right.</p>' :
    `<details id="fix" ${form.fix ? 'open' : ''}><summary>Correct the cards</summary>${picker(10)}<div class="chips"><button data-do="hold" ${form.picked.length ? '' : 'disabled'}>Add to my hand</button><button data-do="table" data-x="0" ${form.picked.length ? '' : 'disabled'}>Put in play for me</button>${others().map(q => `<button data-do="table" data-x="${q}" ${form.picked.length ? '' : 'disabled'}>Put in play for ${esc(nameOf(q))}</button>`).join('')}</div>
<p class="note">No costs, no effects: correct numbers and tiles by clicking them.</p><div class="chips">${p.hand.map(n => `<button data-do="drop" data-x="${esc(n)}">Discard ${esc(n)}</button>`).join('')}</div></details>`;
  return `${side(0)}<h2>Hand: ${p.hand.length}${answer.late ? ` and ${answer.late} drawn, not entered yet` : ''}${mine ? ' (bright: playable now)' : ''}</h2><div class="scroll"><div class="cards">${hand}</div>${extra}</div>`;
}

const bestScore = () => { const o = answer.options[0]; return o.played ?? o.score; };
const loss = x => Math.abs(x - bestScore()) < 0.05 ? 'as good as the best' : `${signed(x - bestScore(), 1)} against the best`;
// Which option a card is played with is in the note.
const stepName = m => (m[0] === '@' ? 'on space ' + m.slice(1) : m.replace(/ \(\d+\)(?= on player \d$|$)/, '')).replace(/ on player (\d)$/, (_, n) => ' against ' + nameOf(n - 1));
const step = (m, note) => esc(stepName(m)) + (note ? ` <span class="tag">(${esc(note)})</span>` : '');
// How another player paid is not asked: the form at our turn corrects it.
const moveButton = m => `<button data-do="move" data-x="${m.m.join(' ')}">${step(m.name, foes() ? (m.note || '').replace(/(; )?pay [^;]*$/, '') : m.note)}${m.score !== undefined ? ` <span class="tag">${signed(m.score - bestScore(), 1)}</span>` : ''}</button>`;
function head(o, k) {
  const v = o.played ?? o.score;
  return `<b>${percent(o.win)}</b><span>to win · margin ${signed(o.margin, 1)} · ${o.left.toFixed(1)} generations left</span><span class="loss" style="flex:none">${k ? o.played === undefined && answer.options[0].played !== undefined ? 'not played on' : signed(v - bestScore(), 1) : 'best, score ' + v.toFixed(1)}</span>`;
}
function plans() {
  return answer.options.map((o, k) => `<div class="plan ${k === preview ? 'best' : ''}"><div class="head">${head(o, k)}</div><div class="steps">${o.path.map((m, i) => `<button data-do="look" data-x="${k}" title="Show its tiles on the map">${step(m, o.notes[i])}</button>`).join('')}</div>
<div class="chips"><button class="${k ? '' : 'main'}" data-do="plan" data-x="${k}">Do this turn</button>${o.moves.length > 1 ? `<button data-do="first" data-x="${k}">Only the first action</button>` : ''}${o.spaces ? `<span class="note">Other spaces: ${o.spaces.map(([at, v]) => `${at.join('+')} (${signed(v - o.score, 1)})`).join(', ')}</span>` : ''}</div></div>`).join('');
}
function sets() {
  const chosen = [...form.take].sort().join();
  return answer.options.map((o, k) => `<div class="plan ${k ? '' : 'best'}"><div class="head">${head(o, k)}<button data-do="choice" data-x="${k}">${[...o.take].sort().join() === chosen && o.corp === form.corp ? 'Selected' : 'Select'}</button></div><div>${answer.phase === 'corporation' ? `<b>${esc(o.corp)}</b>: ` : ''}${o.take.map(esc).join(', ') || 'Take nothing'}</div>${o.next ? `<p class="note">then ${o.next.map((m, i) => step(m, o.next_notes[i])).join(', ')}</p>` : ''}</div>`).join('');
}
// Helion may also pay for cards with heat.
function buying() {
  const p = answer.state && answer.state.p[0], cost = 3 * form.take.size;
  if (!p || p.corp !== 'Helion' || !p.stock[5] || !cost || (answer.phase === 'choose' && !answer.price)) return '';
  const heat = Math.max(0, cost - p.stock[0]);
  return `<p class="note">Pay ${cost - heat} M€${heat ? ` + ${heat} heat` : ''}</p>`;
}
const corpPool = () => info.corps.map(c => c.name).slice(0, (answer.phase === 'empty' ? form.mode : answer.corporate) ? 12 : 10).filter(n => answer.phase === 'empty' ? !form.corps.includes(n) : !answer.state.p.some(p => p.corp === n));
function corpMatches() {
  const query = form.corpSearch.trim().toLowerCase();
  return !query ? [] : corpPool().filter(n => n.toLowerCase().includes(query)).sort((a, b) => b.toLowerCase().startsWith(query) - a.toLowerCase().startsWith(query) || (a < b ? -1 : 1));
}
function corpPicker(chosen, most) {
  const found = corpMatches();
  return `<div class="found"><input id="corpsearch" autocomplete="off" aria-label="Corporation" placeholder="Type part of a corporation name, Enter to add" value="${esc(form.corpSearch)}" ${chosen.length >= most ? 'disabled' : ''}>` +
    (found.length ? `<div class="list">${found.map((n, k) => `<button class="${k === form.corpAt ? 'at' : ''}" data-do="pickCorp" data-x="${esc(n)}">${esc(n)}</button>`).join('')}</div>` : '') +
    `</div><div class="chips">${chosen.map(n => `<button data-do="unpickCorp" data-x="${esc(n)}" title="Remove">${esc(n)} ×</button>`).join('')}</div>`;
}
const counted = (what, from, to) => `<div class="chips">${Array.from({length: to - from + 1}, (_, k) => `<button class="big" data-do="${what}" data-x="${from + k}">${from + k}</button>`).join('')}</div>`;
const foot = () => `<details><summary>Whose turn it is, is wrong</summary><div class="chips">${[0, ...others()].map(q => `<button data-do="turn" data-x="${q} 2">${key(q)}${esc(Name(q))}: 2 actions left</button><button data-do="turn" data-x="${q} 1">1 left</button>`).join('')}</div></details>` + (count() < 3 ? '' : `<details ${form.order && form.order.length ? 'open' : ''}><summary>The opponents sit in the wrong order</summary><p class="note">Click them in turn order, P1 first, leaving yourself out${form.order && form.order.length ? ': ' + form.order.map(q => esc(nameOf(q))).join(', ') : ''}</p><div class="chips">${others().filter(q => !(form.order || []).includes(q)).map(q => `<button data-do="reseat" data-x="${q}">${key(q)}${esc(nameOf(q))}</button>`).join('')}</div></details>`);

function right() {
  if (busy) return '<h2>Scoring…</h2>';
  const phase = answer.phase;
  if (phase === 'empty') {
    const tab = (what, x, on, text) => `<button data-do="${what}" data-x="${x}" class="${on ? 'main' : ''}">${text}</button>`;
    const ready = form.picked.length === 10 && form.corps.length === 2;
    const many = info.seats > 2;
    // With several opponents: our place in the first generation; 2nd of 5 means that the player 4 after us starts.
    const start = many ? ['1st', '2nd', '3rd', '4th', '5th'].slice(0, form.players).map((t, at) => [t, (form.players - at) % form.players]) : [['I do', 0], ['The opponent', 1]];
    return `<h2>Game</h2><div class="chips">${tab('mode', 0, !form.mode, 'Base')}${tab('mode', 1, form.mode, 'Corporate Era')}</div>${many ? `<h2>Players, you included</h2><div class="chips">${Array.from({length: info.seats - 2}, (_, k) => tab('players', k + 3, form.players === k + 3, k + 3)).join('')}</div>` : ''}<h2>${many ? 'Your place in turn order (generation 1)' : 'Who starts?'}</h2><div class="chips">${start.map(([t, q]) => tab('starter', q, form.starter === q, t)).join('')}</div>
${many ? '' : `<h2>Draft?</h2><div class="chips">${tab('draft', 0, !form.draft, 'No draft')}${tab('draft', 1, form.draft, 'Draft')}</div>`}
<h2>Your two corporations</h2>${corpPicker(form.corps, 2)}
<button class="main" data-do="setup" ${ready ? '' : 'disabled'}>Which corporation and cards?</button><p class="note">Set the phone game to ${form.players} players, Tharsis map, no Prelude${many ? ', no draft. You will enter the opponents in turn order, beginning with P1' : '. The draft is taken to begin with generation 2, not with your ten cards'}. In Base, all productions start at 1.</p>`;
  }
  if (phase === 'corporation' || phase === 'buy' || phase === 'choose') {
    const cost = phase === 'choose' && !answer.price ? '' : ` (3 M€ each)`, most = answer.most ?? 10;
    return (phase === 'corporation' ? `<h2>Choose a corporation, then cards</h2><div class="chips">${answer.corps.map(c => `<button data-do="corp" data-x="${esc(c)}" class="${c === form.corp ? 'main' : ''}">${esc(c)}</button>`).join('')}</div><p class="note">${esc((info.corps.find(c => c.name === form.corp) || {}).text)}</p>`
      : `<h2>${phase === 'buy' ? 'Research' : 'Cards turned up'}: click to take or leave${cost}</h2><div class="cards">${answer.offered.map(n => cardBox(n, {cls: form.take.has(n) ? 'on' : 'off', do: 'toggle'})).join('')}</div>`) +
      `<button class="main" data-do="take" ${form.take.size > most ? 'disabled' : ''}>${phase === 'corporation' ? `Start as ${esc(form.corp)} with` : 'Take'} ${form.take.size} card(s)</button>${buying()}<h2>Best choices of ${answer.count}</h2><div class="scroll">${sets()}</div>`;
  }
  if (phase === 'foe') return `<h2>${count() > 2 ? `${key(answer.who)}${seat(answer.who)}: corporation` : "The opponent's corporation"}</h2>${corpPicker([], 1)}<p class="note">How many cards they kept is asked at your first turn.</p>`;
  if (syncing()) {
    const box = (k, label, sign) => `<label><span>${icon(sign)} ${label}</span><input data-sync="${k}" id="sync-${k.replace(' ', '-')}" inputmode="numeric" autocomplete="off" value="${esc(typed(k))}" placeholder="?"></label>`;
    const hands = phase === 'hands', filled = missing().length || answer.ask;
    return `<h2>What does the phone show now?</h2><p class="note">${filled ? 'Filled in is what I expect, with any production since. Change what differs; what they did and paid follows.' : ''}${hands ? ' Cards in hand: as they are now, not at the start of the generation; cards bought and already played are taken into account.' : ''}${(answer.warm || []).length ? ' Helion can pay for the cards it buys with heat, so its heat is asked too.' : ''}</p>` +
      byPlayer(q => (hands && q && owed(q) ? box(`${q} hand`, 'Cards in hand now', 'Card') : '') + missing().filter(x => x.q === q).map(x => box(x.k, `${RES[x.r]} now`, RES[x.r])).join('')) +
      '<button class="main" data-do="sync">Go on</button>';
  }
  if (phase === 'oceans') return `<h2>Several players placed oceans: who placed which?</h2>${byPlayer(() => '')}<p class="note">An ocean gives 2 M€ for each ocean beside it, so this tells them apart; the oceans then go to the right players.</p><button class="main" data-do="oceans">Go on</button>`;
  if (phase === 'drew') return `<h2>Enter the ${answer.late} card${answer.late > 1 ? 's' : ''} you drew at the end of your last turn</h2>${picker(answer.late)}<button class="main" data-do="drew" ${form.picked.length === answer.late ? '' : 'disabled'}>Continue</button>`;
  if (phase === 'offer') return `<h2>Generation ${answer.state.gen}: the four cards you may buy</h2>${picker(4)}<button class="main" data-do="offer" ${form.picked.length === 4 ? '' : 'disabled'}>Which to buy?</button><p class="note">Check all players' numbers against the phone now: production is done. Click a number to correct it.</p>`;
  const kept = answer.kept && answer.kept.length ? `<p class="note">Picked so far: ${answer.kept.map(esc).join(', ')}</p>` : '';
  if (phase === 'pack') return `<h2>Generation ${answer.state.gen}, draft: ${answer.need === 4 ? 'your four cards' : 'the three cards passed to you'}</h2>${kept}${picker(answer.need)}<button class="main" data-do="pack" ${form.picked.length === answer.need ? '' : 'disabled'}>Which to pick?</button>${answer.need === 4 ? '<p class="note">Check both players\' numbers against the phone now: production is done. Click a number to correct it.</p>' : ''}`;
  if (phase === 'pick') return `<h2>Draft: click the card you pick</h2>${kept}<div class="scroll">${answer.picks.map((p, k) => cardBox(p.card, {cls: k ? 'off' : 'on', do: 'draw', note: p.gain === undefined ? 'no M€ to buy it' : `${k ? '' : 'Best. '}${p.gain < 0 ? 'Not worth buying' : 'Worth buying'}: ${signed(p.gain, 1)} against leaving it`})).join('')}
<p class="note">Judged only by what the card does for you, not by what the opponent gets. The net has not played with a draft.</p></div>`;
  if (phase === 'foetook') return `<h2>Draft: a pack came back. Which card did the opponent take?</h2>${kept}<div class="cards">${answer.passed.map(n => cardBox(n, {cls: 'on', do: 'foetook'})).join('')}</div>`;
  if (phase === 'foebuy') {  // asked as the size of their hand now, which the phone shows
    const had = answer.state.p[answer.who].hand.length;
    return `<h2>${count() > 2 ? key(answer.who) : ''}How many cards does ${esc(nameOf(answer.who))} have now?</h2><div class="chips">${[0, 1, 2, 3, 4].map(n => `<button data-do="foebuy" data-x="${n}">${had + n}</button>`).join('')}</div>
<p class="note">After their purchase. They had ${had} before it; if the phone's number is not here, correct their hand first (click its number).</p>`;
  }
  if (phase === 'over') { const list = answer.state.p.map(p => p.points).join(' : '); return `<h2>Game over</h2><div class="plan best"><div class="head"><b>${answer.result > .5 ? 'You won' : answer.result < (count() > 2 ? .01 : .5) ? 'You lost' : 'A draw'}</b><span>${list}</span></div></div>`; }
  if (foes()) return foe();
  const now = answer.view;
  if (phase === 'reveal') {
    const need = limit(), both = answer.draw && answer.look;
    return `<h2>${answer.search ? 'Enter the card Search For Life turned up' : both ? `Enter the ${answer.draw} card(s) you drew, then the ${answer.look} you look at` : `Enter the ${need} card(s) you ${answer.look ? answer.price ? 'may buy' : 'look at' : 'drew'}`}</h2>${picker(need)}<button class="main" data-do="reveal" ${form.picked.length === need ? '' : 'disabled'}>Continue</button>${answer.search ? searchedButtons : ''}`;
  }
  const single = answer.legal.filter(m => m.m[0] !== PLACE).sort((a, b) => (b.score ?? -1e9) - (a.score ?? -1e9));
  return `<div class="now" style="--who:var(--p0)"><h2>${phase === 'place' ? 'Your tile: click an outlined space' : phase === 'discard' ? 'Mars University: discard a card to draw one?' : `Your turn, ${answer.left} action${answer.left > 1 ? 's' : ''} left`}</h2>
<p class="note">${answer.count} ways to finish the turn scored${answer.cut ? ', not all second actions tried' : ''}. Score = ${info.bonus} × chance to win + margin.</p></div><div class="scroll">${whoseMoney()}${plans()}
${single.length ? `<details ${form.more ? 'open' : ''}><summary>Any single action, with what it costs</summary><div class="chips">${single.map(moveButton).join('')}</div></details>` : ''}${phase === 'act' ? foot() : ''}</div>`;
}

const searchedButtons = '<p>Card not shown? Say only whether Search For Life gained a resource:</p><div class="chips"><button data-do="searched" data-x="1">Gained a resource</button><button data-do="searched" data-x="0">Nothing gained</button></div>';

// Flooding beside tiles of several players: the space is chosen, now who pays.
const whoseMoney = () => form.space === undefined ? '' : `<div class="plan best"><b>Space ${form.space}: who loses the money?</b><div class="chips">${answer.legal.filter(m => m.m[1] === form.space).map(moveButton).join('')}</div></div>`;

function foe() {
  const q = answer.state.turn, many = count() > 2, they = many ? esc(nameOf(q)) : 'the opponent';
  const v = answer.view, view = `<p class="note">Now by the net: you win ${percent(v[0])}, margin ${signed(v[1], 1)}</p>`;
  const box = (title, body) => `<div class="now" style="--who:var(--p${q})"><h2>${key(q)}${title}</h2>${view}</div><div class="scroll">${body}</div>`;
  if (answer.phase === 'place') return box(`Where did ${they} put the tile?`, '<p>Click the space on the map.</p>' + whoseMoney());
  if (answer.phase === 'discard') return box((many ? they + ', ' : '') + 'Mars University: did they discard a card to draw one?', '<div class="chips"><button data-do="foediscard" data-x="1">Yes</button><button data-do="foediscard" data-x="0">No</button></div>');
  if (answer.phase === 'reveal') return answer.search ? box((many ? they + ': which' : 'Which') + ' card did Search For Life turn up?', picker(1) + `<button class="main" data-do="reveal" ${form.picked.length ? '' : 'disabled'}>Continue</button>` + searchedButtons)
    : box(`${many ? they + ' looks' : 'They look'} at ${answer.look} card(s): how many did they ${answer.price ? 'buy' : 'keep'}?`, answer.price ? counted('foekeep', 0, answer.keep) : counted('foekeep', answer.keep, answer.keep));
  // A card with several ways to use it, once: which way shows in the numbers asked at our turn, unless one of them places a tile now.
  const ways = m => m.m[0] !== 10 ? [] : answer.legal.filter(o => o.m[0] === 10 && o.m[1] === m.m[1]), later = m => ways(m).length > 1 && !ways(m).some(o => o.tile);
  const once = l => l.filter((m, k) => !later(m) || l.findIndex(o => o.m[0] === 10 && o.m[1] === m.m[1]) === k).map(m => later(m) ? {...m, name: `use ${info.cards[m.m[1]].name}`, note: ''} : m);
  const group = (title, test) => { const l = once(answer.legal.filter(m => test(m.m))); return l.length ? `<h2>${title}</h2><div class="chips">${l.map(moveButton).join('')}</div>` : ''; };
  const plays = form.card && answer.plays[form.card], hand = answer.state.p[q].hand.length;
  const chosen = plays ? `<div class="plan best"><b>${esc(form.card)}: how?</b><div class="chips">${plays.legal.map(moveButton).join('')}</div></div>`
    : form.card && !answer.state.p.some(p => p.played.includes(form.card) || p.events.includes(form.card)) ? `<p class="bad">By the numbers here they cannot play ${esc(form.card)}. Correct their M€, resources or the map first (click a number), or put it in play by hand below.</p><button data-do="force" data-x="${esc(form.card)}">Put it in play without cost or effect</button>` : '';
  return box(`${many ? they + ': turn' : "Opponent's turn"}, ${answer.left} action${answer.left > 1 ? 's' : ''} left: what did they do?`,
    group('', m => m[0] === PASS || m[0] === END || m[0] === 13) + (answer.first ? '' : `<h2>Played a card</h2>${picker(0, 'Type part of the card they played, Enter')}${chosen}`) + group('Used a card', m => m[0] === 10) + group('Projects and conversions', m => m[0] >= 2 && m[0] <= 5) + group('Milestones and awards', m => m[0] === 7 || m[0] === 8) +
    (hand && !answer.first ? `<h2>Sold cards</h2><div class="chips"><input id="sell" type="number" min="1" max="${hand}" value="${form.sell}" style="width:80px"><button data-do="foesell">Sold</button></div>` : '') + foot());
}
actions.force = x => { const q = answer.state.turn; return add([`table ${q} ${id[x]}`, `set ${q} hand ${Math.max(0, answer.state.p[q].hand.length - 1)}`]); };

function render() {
  if (!info) return;
  $('left').innerHTML = column(left(), [1]); $('middle').innerHTML = column(middle(), [2]); $('right').innerHTML = column(right(), [3, 4]);
  $('error').textContent = error;
  const s = answer.state;
  $('where').textContent = s && s.p[0].corp ? `${s.p[0].corp}${s.p[1].corp ? ' against ' + s.p.slice(1).map(p => p.corp).filter(Boolean).join(', ') : ''} · generation ${s.gen}` : `net ${info.net}`;
}
function onClick(e) {
  const at = e.target.closest('[data-do]');
  if (!at || at.disabled || busy) return;
  Promise.resolve(actions[at.dataset.do](at.dataset.x)).catch(() => { busy = false; error = 'the advisor does not answer: is web/server.py --duel running?'; render(); });
}
function onInput(e) {
  if (e.target.id === 'sell') form.sell = Math.max(1, +e.target.value || 1);
  if (e.target.dataset && e.target.dataset.sync) { form.sync = {...form.sync, [e.target.dataset.sync]: e.target.value}; return; }
  if (e.target.id === 'corpsearch') {
    form.corpSearch = e.target.value; form.corpAt = 0; render();
    const box = $('corpsearch'); box.focus(); box.setSelectionRange(form.corpSearch.length, form.corpSearch.length);
  }
  if (e.target.id !== 'search') return;
  form.search = e.target.value; form.at = 0; form.fix = !!e.target.closest('#fix');
  render();
  const box = $('search'); box.focus(); box.setSelectionRange(form.search.length, form.search.length);
}
function onKey(e) {
  if (e.target.dataset && e.target.dataset.sync) { if (e.key === 'Enter') { e.preventDefault(); if (answer.phase === 'oceans') actions.oceans(); else actions.sync(); } return; }
  if (e.target.id === 'search') {
    const list = matches();
    if (e.key === 'ArrowDown') form.at = Math.min(form.at + 1, list.length - 1);
    else if (e.key === 'ArrowUp') form.at = Math.max(form.at - 1, 0);
    else if (e.key === 'Enter' && list.length) { e.preventDefault(); actions.pick(list[form.at]); return; } else return;
    e.preventDefault(); render(); $('search').focus();
  } else if (e.target.id === 'corpsearch') {
    const list = corpMatches();
    if (e.key === 'ArrowDown') form.corpAt = Math.min(form.corpAt + 1, list.length - 1);
    else if (e.key === 'ArrowUp') form.corpAt = Math.max(form.corpAt - 1, 0);
    else if (e.key === 'Enter' && list.length) { e.preventDefault(); actions.pickCorp(list[form.corpAt]); return; } else return;
    e.preventDefault(); render(); $('corpsearch').focus();
  } else if (e.target.id === 'number') {
    if (e.key === 'Escape') { editing = null; render(); }
    if (e.key === 'Enter') {
      const name = editing, value = Math.round(name === '0 temp' ? (+e.target.value + 30) / 2 : +e.target.value);
      editing = null;
      if (Number.isFinite(value) && e.target.value.trim()) add([`set ${name} ${value}`]); else render();
    }
  }
}
async function main() {
  info = await (await fetch('/cards')).json();
  form = blank();
  if (info.seats > 2) { if (document.body) document.body.classList.add('many'); document.title = 'Mars multiplayer advisor'; const h = $('title'); if (h) h.textContent = document.title; }
  info.cards.forEach((c, i) => { id[c.name] = i; }); info.corps.forEach((c, i) => { corpId[c.name] = i; });
  try { const saved = JSON.parse(localStorage.getItem('mars-colors')); if (saved && Object.keys(COLORS).every(c => saved.includes(c)) && saved.length === 5) colors = saved; } catch (e) { /* the usual ones */ }
  paint();
  document.addEventListener('click', onClick); document.addEventListener('input', onInput);
  document.addEventListener('keydown', onKey);
  try { game = JSON.parse(localStorage.getItem('mars-duel-advisor')) || game; } catch (e) { /* start afresh */ }
  await reload();
}
if (typeof module === 'undefined') main();
else module.exports = {main, actions, reload, load(g) { game = g; }, get answer() { return answer; }, get error() { return error; }, get form() { return form; }, get id() { return id; }, get info() { return info; }};
