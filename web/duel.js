'use strict';
// Advice in a two-player game. The game is a list of events (src/duel_advisor.hpp); every change sends
// the whole list, so undo is dropping the last step. We are player 0, the opponent is player 1.
const $ = id => document.getElementById(id);
const RES = ['M€', 'Steel', 'Titanium', 'Plants', 'Energy', 'Heat'];
const TAGS = ['Science', 'Building', 'Space', 'Plant', 'Microbe', 'Animal', 'City', 'Earth', 'Jovian', 'Power'];
const MILESTONES = [['Terraformer', 35], ['Mayor', 3], ['Gardener', 3], ['Builder', 8], ['Planner', 16]];
const AWARDS = ['Landlord', 'Banker', 'Scientist', 'Thermalist', 'Miner'];
const PLACE = 11, PASS = 0, END = 1;
let info = null, id = {}, corpId = {}, answer = {phase: 'empty'}, busy = false, error = '';
let game = {steps: []}, form = blank(), editing = null, preview = 0, tile = null, last = null;

function blank() { return {mode: 1, starter: 0, draft: 0, corps: [], corpSearch: '', corpAt: 0, foeCorp: '', picked: [], take: null, corp: null, search: '', at: 0, sell: 1, card: null, fix: false}; }
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
const line = steps => steps.flat().join(';');
const percent = x => (100 * x).toFixed(x > 0.995 || x < 0.005 ? 1 : 0) + '%';
const signed = (x, n = 0) => (x < 0 ? '−' : '+') + Math.abs(x).toFixed(n);
const key = q => `<i class="key k${q}"></i>`;
const card = n => info.cards[id[n]];
const foes = () => answer.state && answer.state.turn === 1 && ['act', 'place', 'reveal', 'discard'].includes(answer.phase);

async function post(path, body) { return (await fetch(path, {method: 'POST', body})).json(); }
const known = new Map();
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
  try { next = await ask(steps); } catch (e) { next = {error: 'the advisor does not answer: is web/server.py --duel running?'}; }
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
  pack() { return add(['pack ' + form.picked.map(n => id[n]).join(' ')]); },
  draw(x) { return add(['pick ' + id[x]]); },
  foetook(x) { return add(['foetook ' + id[x]]); },
  setup() { return add([`game ${form.mode} ${form.starter} ${form.draft}`, 'mine ' + [...form.corps.map(c => corpId[c]), ...form.picked.map(n => id[n])].join(' ')]); },
  choice(x) { const o = answer.options[+x]; form.take = new Set(o.take); form.corp = o.corp; preview = +x; render(); },
  corp(x) { const k = answer.options.findIndex(o => o.corp === x); if (k >= 0) actions.choice(k); else { form.corp = x; render(); } },
  toggle(x) { form.take.has(x) ? form.take.delete(x) : form.take.add(x); render(); },
  take() { const ids = [...form.take].map(n => id[n]).join(' '); return add([(answer.phase === 'corporation' ? `begin ${corpId[form.corp]} ` : 'take ') .concat(ids).trim()]); },
  foe(x) { return add([`foe ${corpId[form.foeCorp]} ${x}`]); },
  foebuy(x) { return add(['foebuy ' + x]); },
  searched(x) { return add(['searched ' + x]); },
  foekeep(x) { return add(['foekeep ' + x]); },
  foediscard(x) { return add(['foediscard ' + x]); },
  offer() { return add(['offer ' + form.picked.map(n => id[n]).join(' ')]); },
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
    if (foes() && answer.phase === 'act') { const m = answer.plays[x]; if (m && m.legal.length === 1) return add([moveOf(m.legal[0].m)]); form.card = x; render(); return; }
    if (form.picked.length < limit() && !form.picked.includes(x)) form.picked.push(x);
    render(); const box = $('search'); if (box) box.focus();
  },
  pickCorp(x) {
    if (answer.phase === 'foe') form.foeCorp = x; else if (form.corps.length < 2 && !form.corps.includes(x)) form.corps.push(x);
    form.corpSearch = ''; form.corpAt = 0; render();
    const box = $(answer.phase === 'empty' && form.corps.length === 2 ? 'search' : 'corpsearch'); if (box) box.focus();
  },
  unpickCorp(x) { if (answer.phase === 'foe') form.foeCorp = ''; else form.corps = form.corps.filter(n => n !== x); render(); },
  unpick(x) { form.picked = form.picked.filter(n => n !== x); render(); },
  edit(x) { editing = x; render(); const box = $('number'); if (box) { box.focus(); box.select(); } },
  space(x) {
    const at = (answer.legal || []).find(m => m.m[0] === PLACE && m.m[1] === +x);
    if (answer.phase === 'place' && at) return add([moveOf(at.m)]);
    if (answer.phase === 'place' || !answer.state || !answer.state.p[1].corp) return;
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
  goal(x) { return add([`goal ${x} ${(answer.state.milestone[x] + 1) % 3}`]); },
  award(x) { return add([`award ${x} ${(answer.state.award[x] + 1) % 3}`]); },
  hold() { return add(form.picked.map(n => 'hold ' + id[n])); },
  table(x) { return add(form.picked.map(n => `table ${x} ${id[n]}`)); },
  drop(x) { return add(['drop ' + id[x]]); },
  untable(x) { return add(['untable ' + id[x]]); },
  act(x) { const used = answer.state.p.some(p => p.used.includes(x)); return add([`act ${id[x]} ${used ? 0 : 1}`]); },
  count(x) { const n = prompt(`How many resources are on ${x}?`); if (n !== null && /^\d+$/.test(n.trim())) return add([`count ${id[x]} ${n.trim()}`]); },
  turn(x) { return add(['turn ' + x]); },
  inPlay(x) { form.card = form.card === x ? null : x; render(); },
};

// ---------------------------------------------------------------- drawing

// The tile on a space as [kind, owner] of the event `tile`, or null.
function tileAt(i) {
  const s = answer.state;
  if (s.ocean.includes(i)) return [1, 0];
  for (const q of [0, 1]) { const k = ['green', 'city', 'special'].findIndex(n => s.p[q][n].includes(i)); if (k >= 0) return [k + 2, q]; }
  return null;
}
const spacesOf = o => (o && o.moves || []).filter(m => m[0] === PLACE).map(m => m[1]);
function hexes() {
  const s = answer.state, kind = {}, claim = {}, old = new Set(last ? [...last.ocean, ...last.p.flatMap(p => [...p.green, ...p.city, ...p.special])] : []);
  if (s) {
    s.ocean.forEach(i => { kind[i] = ['ocean']; });
    s.p.forEach((p, q) => { ['green', 'city', 'special'].forEach(k => p[k].forEach(i => { kind[i] = [k, q]; })); p.claim.forEach(i => { claim[i] = q; }); });
  }
  const fill = {ocean: 'var(--sea)', green: 'var(--leaf)', city: 'var(--city)', special: 'var(--own)'}, word = {ocean: 'ocean', green: 'green', city: 'city', special: 'tile'};
  const legal = {}, plan = answer.options && !answer.options[0].take ? spacesOf(answer.options[preview]) : [];
  if (answer.phase === 'place') answer.legal.forEach(m => { legal[m.m[1]] = m; });
  const best = Math.max(...Object.values(legal).map(m => m.score ?? -1e9));
  return info.board.map(([row, x, sea, noctis, bonus], i) => {
    const cx = 34 + (x - Math.abs(row - 4) / 2) * 60, cy = 34 + row * 52, t = kind[i], owner = t ? t[1] : claim[i];
    const points = [0, 1, 2, 3, 4, 5].map(k => { const a = Math.PI / 180 * (60 * k - 90); return `${(cx + 32 * Math.cos(a)).toFixed(1)},${(cy + 32 * Math.sin(a)).toFixed(1)}`; }).join(' ');
    const hot = tile === i || plan.includes(i) || legal[i], strong = tile === i || plan.includes(i);
    const edge = hot ? `stroke="var(--hot)" stroke-width="${strong ? 5 : 2}"` : t && last && !old.has(i) ? 'stroke="#fff" stroke-width="3"' : `stroke="${sea ? 'var(--sea)' : 'var(--line)'}" stroke-width="1.5"`;
    const note = legal[i] && legal[i].score !== undefined ? (legal[i].score === best ? 'best' : signed(legal[i].score - best, 1)) : t ? word[t[0]] : noctis ? 'Noctis' : bonus;
    return `<g class="space" data-do="space" data-x="${i}"><title>space ${i}</title><polygon points="${points}" fill="${t ? fill[t[0]] : 'var(--deep)'}" ${edge}/><text x="${cx}" y="${cy + 1}" ${t ? 'style="fill:#1b0805"' : ''}>${note}</text>` +
      (owner === undefined ? `<text x="${cx}" y="${cy + 18}" style="font-size:9px;opacity:.6">${i}</text>` : `<rect x="${cx - 6}" y="${cy + 7}" width="12" height="12" rx="2" fill="var(--p${owner})" stroke="#1b0805"/>`) + '</g>';
  }).join('');
}
function number(name, value, shown) {
  if (editing === name) return `<input id="number" data-name="${name}" inputmode="numeric" value="${value}">`;
  return `<button class="edit" data-do="edit" data-x="${name}" title="Click to correct">${shown ?? value}</button>`;
}
function side(q) {
  const p = answer.state.p[q];
  const res = RES.map((n, r) => `<div class="box"><small>${n}</small><b>${number(`${q} stock${r}`, p.stock[r])}</b> <em>${number(`${q} prod${r}`, p.prod[r], signed(p.prod[r]))}</em></div>`).join('');
  const names = [...p.played, ...p.events].map(n => `<button class="edit" data-do="inPlay" data-x="${esc(n)}" title="${esc(card(n).text)}">${esc(n)}${p.on[n] ? ` (${p.on[n]})` : ''}${p.used.includes(n) ? ' ✓' : ''}</button>`).join(', ') || 'nothing yet';
  const wrong = form.card && [...p.played, ...p.events].includes(form.card) ? `<div class="chips">${q ? '' : `<button data-do="back" data-x="${esc(form.card)}">Not played: back to my hand</button>`}<button data-do="untable" data-x="${esc(form.card)}">Remove ${esc(form.card)}</button>${info.holders.includes(form.card) ? `<button data-do="count" data-x="${esc(form.card)}">Correct its resources</button>` : ''}${info.actions.includes(form.card) ? `<button data-do="act" data-x="${esc(form.card)}">Action ${p.used.includes(form.card) ? 'not used' : 'already used'}</button>` : ''}</div>` : '';
  return `<div class="side"><h2>${key(q)}${q ? 'Opponent' : 'You'}: ${esc(p.corp)} · TR ${number(`${q} tr`, p.tr)} · ${p.points} points${q ? ` · hand ${number('1 hand', p.hand.length)}` : ''}${p.passed ? ' · passed' : ''}</h2><div class="row">${res}</div>
<p class="tag">${p.tags.map((n, t) => n ? `${TAGS[t]} ${n}` : '').filter(Boolean).join(' · ') || 'no tags'}</p><p class="tag">In play (✓ action used): ${names}</p>${wrong}</div>`;
}
function left() {
  const s = answer.state;
  if (!s || !s.p[0].corp) return `<svg viewBox="0 0 548 486" aria-label="Map">${hexes()}</svg>`;
  const by = x => x ? key(x - 1) : '';
  const goals = MILESTONES.map(([n, g], k) => `<button class="goal ${s.milestone[k] ? 'on' : ''}" data-do="goal" data-x="${k}" title="Click to correct who has it">${by(s.milestone[k])}${n} ${s.p[0].goals[k][0]} : ${s.p[1].goals[k][0]} / ${g}</button>`).join('') +
    AWARDS.map((n, k) => `<button class="goal ${s.award[k] ? 'on' : ''}" data-do="award" data-x="${k}" title="Award; click to correct who funded it">${by(s.award[k])}${n} ${s.p[0].goals[k][1]} : ${s.p[1].goals[k][1]}</button>`).join('');
  const kinds = [['Nothing', '0 0'], ['Ocean', '1 0'], ['My greenery', '2 0'], ['My city', '3 0'], ['My special tile', '4 0'], ['Their greenery', '2 1'], ['Their city', '3 1'], ['Their special tile', '4 1']];
  return `<p>Temperature <b>${number('0 temp', s.temp)} °C</b> · oxygen <b>${number('0 oxygen', s.oxygen)}%</b> · oceans <b>${s.ocean.length}/9</b></p><svg viewBox="0 0 548 486" aria-label="Map">${hexes()}</svg>` +
    (tile !== null ? `<div class="chips"><b>${tileAt(tile) ? 'Click where this tile really is (bonuses follow). Or space' : 'Space'} ${tile} is really:</b>${kinds.map(([n, x]) => `<button data-do="settile" data-x="${x}">${n}</button>`).join('')}</div>` : '<p class="note">Outlined yellow: the selected advice. White: just placed. Tile on the wrong space? Click it, then the right space.</p>') +
    `<div class="chips">${goals}</div>${s.p[1].corp ? side(1) : ''}`;
}

function cardBox(n, how = {}) {
  const c = card(n);
  return `<button class="card ${how.cls || ''}" ${how.do ? `data-do="${how.do}" data-x="${esc(how.x ?? n)}"` : 'disabled'}><b><span>${esc(n)}</span><span>${c.cost} M€</span></b><small>${c.tags.map(t => t.toLowerCase()).join(', ')}${c.type === 'EVENT' ? ' (event)' : ''}</small><small>${esc(c.text)}</small>${how.note ? `<small><strong>${esc(how.note)}</strong></small>` : ''}</button>`;
}
const pool = () => { const s = answer.state, deck = (s ? answer.corporate : form.mode) ? info.corporate : info.base; return deck; };
const inGame = () => { const s = answer.state; return new Set(s ? [...s.p[0].hand, ...s.p.flatMap(p => [...p.played, ...p.events]), ...(answer.offered || []), ...(answer.kept || []), ...(answer.passed || [])] : []); };
const limit = () => answer.phase === 'empty' ? 10 : answer.phase === 'offer' ? 4 : answer.phase === 'pack' ? answer.need : answer.phase === 'reveal' ? foes() ? 1 : answer.draw + answer.look + answer.search : 10;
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
  const p = answer.state.p[0], mine = answer.phase === 'act' && !foes();
  const hand = p.hand.map(n => {
    const plays = mine ? answer.legal.filter(m => m.m[0] === 9 && m.m[1] === id[n]) : [];
    const best = plays.reduce((a, b) => (b.score ?? -1e9) > (a ? a.score ?? -1e9 : -2e9) ? b : a, null);
    return cardBox(n, {cls: plays.length ? 'on' : 'off', do: plays.length > 1 ? 'inPlay' : plays.length ? 'move' : '', x: plays.length > 1 ? n : best ? best.m.join(' ') : '', note: [best && best.score !== undefined ? 'Played first: ' + loss(best.score) : '', plays.length === 1 ? best.note : ''].filter(Boolean).join(' · ')}) +
      (plays.length > 1 && form.card === n ? `<div class="chips">${plays.map(m => moveButton(m)).join('')}</div>` : '');
  }).join('');
  const extra = ['offer', 'pack'].includes(answer.phase) || answer.phase === 'reveal' || foes() ? '<p class="note">To correct cards, first finish the step on the right.</p>' :
    `<details id="fix" ${form.fix ? 'open' : ''}><summary>Correct the cards</summary>${picker(10)}<div class="chips"><button data-do="hold" ${form.picked.length ? '' : 'disabled'}>Add to my hand</button><button data-do="table" data-x="0" ${form.picked.length ? '' : 'disabled'}>Put in play for me</button><button data-do="table" data-x="1" ${form.picked.length ? '' : 'disabled'}>Put in play for the opponent</button></div>
<p class="note">No costs, no effects: correct numbers and tiles by clicking them.</p><div class="chips">${p.hand.map(n => `<button data-do="drop" data-x="${esc(n)}">Discard ${esc(n)}</button>`).join('')}</div></details>`;
  return `${side(0)}<h2>Hand: ${p.hand.length}${mine ? ' (bright: playable now)' : ''}</h2><div class="scroll"><div class="cards">${hand}</div>${extra}</div>`;
}

const bestScore = () => { const o = answer.options[0]; return o.played ?? o.score; };
const loss = x => Math.abs(x - bestScore()) < 0.05 ? 'as good as the best' : `${signed(x - bestScore(), 1)} against the best`;
// Which option a card is played with is in the note.
const stepName = m => m[0] === '@' ? 'on space ' + m.slice(1) : m.replace(/ \(\d+\)$/, '');
const step = (m, note) => esc(stepName(m)) + (note ? ` <span class="tag">(${esc(note)})</span>` : '');
const moveButton = m => `<button data-do="move" data-x="${m.m.join(' ')}">${step(m.name, m.note)}${m.score !== undefined ? ` <span class="tag">${signed(m.score - bestScore(), 1)}</span>` : ''}</button>`;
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
const corpPool = () => info.corps.map(c => c.name).slice(0, (answer.phase === 'empty' ? form.mode : answer.corporate) ? 12 : 10).filter(n => answer.phase === 'empty' ? !form.corps.includes(n) : n !== answer.state.p[0].corp);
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
const foot = '<details><summary>Whose turn it is, is wrong</summary><div class="chips"><button data-do="turn" data-x="0 2">My turn, 2 actions</button><button data-do="turn" data-x="0 1">Mine, 1 action left</button><button data-do="turn" data-x="1 2">Opponent\'s, 2 actions</button><button data-do="turn" data-x="1 1">Theirs, 1 left</button></div></details>';

function right() {
  if (busy) return '<h2>Scoring…</h2>';
  const phase = answer.phase;
  if (phase === 'empty') {
    const tab = (what, x, on, text) => `<button data-do="${what}" data-x="${x}" class="${on ? 'main' : ''}">${text}</button>`;
    const ready = form.picked.length === 10 && form.corps.length === 2;
    return `<h2>Game</h2><div class="chips">${tab('mode', 0, !form.mode, 'Base')}${tab('mode', 1, form.mode, 'Corporate Era')}</div><h2>Who starts?</h2><div class="chips">${tab('starter', 0, !form.starter, 'I do')}${tab('starter', 1, form.starter, 'The opponent')}</div>
<h2>Draft?</h2><div class="chips">${tab('draft', 0, !form.draft, 'No draft')}${tab('draft', 1, form.draft, 'Draft')}</div>
<h2>Your two corporations</h2>${corpPicker(form.corps, 2)}
<button class="main" data-do="setup" ${ready ? '' : 'disabled'}>Which corporation and cards?</button><p class="note">Set the phone game to 2 players, Tharsis map, no Prelude. The draft is taken to begin with generation 2, not with your ten cards. In Base, all productions start at 1.</p>`;
  }
  if (phase === 'corporation' || phase === 'buy' || phase === 'choose') {
    const cost = phase === 'choose' && !answer.price ? '' : ` (3 M€ each)`, most = answer.most ?? 10;
    return (phase === 'corporation' ? `<h2>Choose a corporation, then cards</h2><div class="chips">${answer.corps.map(c => `<button data-do="corp" data-x="${esc(c)}" class="${c === form.corp ? 'main' : ''}">${esc(c)}</button>`).join('')}</div><p class="note">${esc((info.corps.find(c => c.name === form.corp) || {}).text)}</p>`
      : `<h2>${phase === 'buy' ? 'Research' : 'Cards turned up'}: click to take or leave${cost}</h2><div class="cards">${answer.offered.map(n => cardBox(n, {cls: form.take.has(n) ? 'on' : 'off', do: 'toggle'})).join('')}</div>`) +
      `<button class="main" data-do="take" ${form.take.size > most ? 'disabled' : ''}>${phase === 'corporation' ? `Start as ${esc(form.corp)} with` : 'Take'} ${form.take.size} card(s)</button>${buying()}<h2>Best choices of ${answer.count}</h2><div class="scroll">${sets()}</div>`;
  }
  if (phase === 'foe') return `<h2>The opponent's corporation</h2>${corpPicker(form.foeCorp ? [form.foeCorp] : [], 1)}<h2>How many cards did they keep?</h2>${form.foeCorp ? counted('foe', 0, 10) : '<p class="note">Choose the corporation first.</p>'}`;
  if (phase === 'offer') return `<h2>Generation ${answer.state.gen}: the four cards you may buy</h2>${picker(4)}<button class="main" data-do="offer" ${form.picked.length === 4 ? '' : 'disabled'}>Which to buy?</button><p class="note">Check both players' numbers against the phone now: production is done. Click a number to correct it.</p>`;
  const kept = answer.kept && answer.kept.length ? `<p class="note">Picked so far: ${answer.kept.map(esc).join(', ')}</p>` : '';
  if (phase === 'pack') return `<h2>Generation ${answer.state.gen}, draft: ${answer.need === 4 ? 'your four cards' : 'the three cards passed to you'}</h2>${kept}${picker(answer.need)}<button class="main" data-do="pack" ${form.picked.length === answer.need ? '' : 'disabled'}>Which to pick?</button>${answer.need === 4 ? '<p class="note">Check both players\' numbers against the phone now: production is done. Click a number to correct it.</p>' : ''}`;
  if (phase === 'pick') return `<h2>Draft: click the card you pick</h2>${kept}<div class="scroll">${answer.picks.map((p, k) => cardBox(p.card, {cls: k ? 'off' : 'on', do: 'draw', note: p.gain === undefined ? 'no M€ to buy it' : `${k ? '' : 'Best. '}${p.gain < 0 ? 'Not worth buying' : 'Worth buying'}: ${signed(p.gain, 1)} against leaving it`})).join('')}
<p class="note">Judged only by what the card does for you, not by what the opponent gets. The net has not played with a draft.</p></div>`;
  if (phase === 'foetook') return `<h2>Draft: a pack came back. Which card did the opponent take?</h2>${kept}<div class="cards">${answer.passed.map(n => cardBox(n, {cls: 'on', do: 'foetook'})).join('')}</div>`;
  if (phase === 'foebuy') {  // asked as the size of their hand now, which the phone shows
    const had = answer.state.p[1].hand.length;
    return `<h2>How many cards does the opponent have now?</h2><div class="chips">${[0, 1, 2, 3, 4].map(n => `<button data-do="foebuy" data-x="${n}">${had + n}</button>`).join('')}</div>
<p class="note">After their purchase. They had ${had} before it; if the phone's number is not here, correct their hand first (click its number).</p>`;
  }
  if (phase === 'over') { const [a, b] = answer.state.p.map(p => p.points); return `<h2>Game over</h2><div class="plan best"><div class="head"><b>${answer.result > .5 ? 'You won' : answer.result < .5 ? 'You lost' : 'A draw'}</b><span>${a} : ${b}</span></div></div>`; }
  if (foes()) return foe();
  const now = answer.view;
  if (phase === 'reveal') {
    const need = limit(), both = answer.draw && answer.look;
    return `<h2>${answer.search ? 'Enter the card Search For Life turned up' : both ? `Enter the ${answer.draw} card(s) you drew, then the ${answer.look} you look at` : `Enter the ${need} card(s) you ${answer.look ? answer.price ? 'may buy' : 'look at' : 'drew'}`}</h2>${picker(need)}<button class="main" data-do="reveal" ${form.picked.length === need ? '' : 'disabled'}>Continue</button>${answer.search ? searchedButtons : ''}`;
  }
  const others = answer.legal.filter(m => m.m[0] !== PLACE).sort((a, b) => (b.score ?? -1e9) - (a.score ?? -1e9));
  return `<div class="now" style="--who:var(--p0)"><h2>${phase === 'place' ? 'Your tile: click an outlined space' : phase === 'discard' ? 'Mars University: discard a card to draw one?' : `Your turn, ${answer.left} action${answer.left > 1 ? 's' : ''} left`}</h2>
<p class="note">${answer.count} ways to finish the turn scored${answer.cut ? ', not all second actions tried' : ''}. Score = ${info.bonus} × chance to win + margin.</p></div><div class="scroll">${plans()}
${others.length ? `<details ${form.more ? 'open' : ''}><summary>Any single action, with what it costs</summary><div class="chips">${others.map(moveButton).join('')}</div></details>` : ''}${phase === 'act' ? foot : ''}</div>`;
}

const searchedButtons = '<p>Card not shown? Say only whether Search For Life gained a resource:</p><div class="chips"><button data-do="searched" data-x="1">Gained a resource</button><button data-do="searched" data-x="0">Nothing gained</button></div>';

function foe() {
  const v = answer.view, view = `<p class="note">Now by the net: you win ${percent(v[0])}, margin ${signed(v[1], 1)}</p>`;
  const box = (title, body) => `<div class="now" style="--who:var(--p1)"><h2>${key(1)}${title}</h2>${view}</div><div class="scroll">${body}</div>`;
  if (answer.phase === 'place') return box('Where did the opponent put the tile?', '<p>Click the space on the map.</p>');
  if (answer.phase === 'discard') return box('Mars University: did they discard a card to draw one?', '<div class="chips"><button data-do="foediscard" data-x="1">Yes</button><button data-do="foediscard" data-x="0">No</button></div>');
  if (answer.phase === 'reveal') return answer.search ? box('Which card did Search For Life turn up?', picker(1) + `<button class="main" data-do="reveal" ${form.picked.length ? '' : 'disabled'}>Continue</button>` + searchedButtons)
    : box(`They look at ${answer.look} card(s): how many did they ${answer.price ? 'buy' : 'keep'}?`, answer.price ? counted('foekeep', 0, answer.keep) : counted('foekeep', answer.keep, answer.keep));
  const group = (title, test) => { const l = answer.legal.filter(m => test(m.m)); return l.length ? `<h2>${title}</h2><div class="chips">${l.map(moveButton).join('')}</div>` : ''; };
  const plays = form.card && answer.plays[form.card], hand = answer.state.p[1].hand.length;
  const chosen = plays ? `<div class="plan best"><b>${esc(form.card)}: how?</b><div class="chips">${plays.legal.map(moveButton).join('')}</div></div>`
    : form.card && !answer.state.p.some(p => p.played.includes(form.card) || p.events.includes(form.card)) ? `<p class="bad">By the numbers here they cannot play ${esc(form.card)}. Correct their M€, resources or the map first (click a number), or put it in play by hand below.</p><button data-do="force" data-x="${esc(form.card)}">Put it in play without cost or effect</button>` : '';
  return box(`Opponent's turn, ${answer.left} action${answer.left > 1 ? 's' : ''} left: what did they do?`,
    group('', m => m[0] === PASS || m[0] === END || m[0] === 13) + (answer.first ? '' : `<h2>Played a card</h2>${picker(0, 'Type part of the card they played, Enter')}${chosen}`) + group('Used a card', m => m[0] === 10) + group('Projects and conversions', m => m[0] >= 2 && m[0] <= 5) + group('Milestones and awards', m => m[0] === 7 || m[0] === 8) +
    (hand && !answer.first ? `<h2>Sold cards</h2><div class="chips"><input id="sell" type="number" min="1" max="${hand}" value="${form.sell}" style="width:80px"><button data-do="foesell">Sold</button></div>` : '') + foot);
}
actions.force = x => add([`table 1 ${id[x]}`, `set 1 hand ${Math.max(0, answer.state.p[1].hand.length - 1)}`]);

function render() {
  if (!info) return;
  $('left').innerHTML = left(); $('middle').innerHTML = middle(); $('right').innerHTML = right();
  $('error').textContent = error;
  const s = answer.state;
  $('where').textContent = s && s.p[0].corp ? `${s.p[0].corp}${s.p[1].corp ? ' against ' + s.p[1].corp : ''} · generation ${s.gen}` : `net ${info.net}`;
}
function onClick(e) {
  const at = e.target.closest('[data-do]');
  if (!at || at.disabled || busy) return;
  Promise.resolve(actions[at.dataset.do](at.dataset.x)).catch(() => { busy = false; error = 'the advisor does not answer: is web/server.py --duel running?'; render(); });
}
function onInput(e) {
  if (e.target.id === 'sell') form.sell = Math.max(1, +e.target.value || 1);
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
  info.cards.forEach((c, i) => { id[c.name] = i; }); info.corps.forEach((c, i) => { corpId[c.name] = i; });
  document.addEventListener('click', onClick); document.addEventListener('input', onInput);
  document.addEventListener('keydown', onKey);
  try { game = JSON.parse(localStorage.getItem('mars-duel-advisor')) || game; } catch (e) { /* start afresh */ }
  await reload();
}
if (typeof module === 'undefined') main();
else module.exports = {main, actions, get answer() { return answer; }, get error() { return error; }, get form() { return form; }, get id() { return id; }, get info() { return info; }};
