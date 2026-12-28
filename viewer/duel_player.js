// A two-player game as one player sees it, in the layout of the solo replays (index.html).
// Icons come from the page, games and scores from `tools/duel_games.py`.
const $ = i => document.getElementById(i);
const esc = t => String(t).replace(/[&<>"']/g, c => '&#' + c.charCodeAt(0) + ';');
const RES = ['M€', 'Steel', 'Titanium', 'Plants', 'Energy', 'Heat'];
const TAGS = ['Science', 'Building', 'Space', 'Plant', 'Microbe', 'Animal', 'City', 'Earth', 'Jovian', 'Power'];
const MILESTONES = [['Terraformer', 35], ['Mayor', 3], ['Gardener', 3], ['Builder', 8], ['Planner', 16]];
const AWARDS = ['Landlord', 'Banker', 'Scientist', 'Thermalist', 'Miner'];
const PROJECT = {
  'power plant': 'Pay 11 M€ (ThorGate 8) for +1 energy production.', asteroid: 'Pay 14 M€ to raise temperature 1 step.', aquifer: 'Pay 18 M€ to place an ocean.',
  greenery: 'Pay 23 M€ to place a greenery and raise oxygen 1 step.', city: 'Pay 25 M€ to place a city, +1 M€ production.'};
const OTHER = {
  'plants to greenery': ['Plants to greenery', 'Spend 8 plants (Ecoline 7) to place a greenery and raise oxygen 1 step.'],
  'heat to temperature': ['Heat to temperature', 'Spend 8 heat to raise temperature 1 step.'],
  'UNMI raises TR': ['Corporation action: raise TR', 'Pay 3 M€ for +1 TR, if TR already rose this generation.'],
  'first action': ['Corporation\'s first action', 'The free first action printed on the corporation.'],
  'end turn': ['End of turn', 'No second action.'], pass: ['Pass', 'Takes no more actions this generation.'], 'keep hand': ['Discards nothing', '']};
let game, me = 0, frames = [], at = 0;

const sign = (n, digits = 0) => (n < 0 ? '−' : '+') + Math.abs(n).toFixed(digits);
const pct = x => (100 * x).toFixed(0) + '%';
const key = q => `<i class="key k${q}"></i>`;
const total = v => DATA.bonus * v[0] + v[1];
const icons = n => tagIcons(CARDS[n]);

// [title, text, card, short name] of one step of a turn.
function describe(m) {
  let hit;
  if (OTHER[m]) return [...OTHER[m], null, OTHER[m][0]];
  if ((hit = m.match(/^project (.*)/))) return ['Standard project: ' + hit[1], PROJECT[hit[1]], null, hit[1][0].toUpperCase() + hit[1].slice(1) + ' (project)'];
  if ((hit = m.match(/^(play|use) (.*)/))) {
    const [name, ...on] = hit[2].replace(/ \(\d+\)$/, '').split(' > '), verb = hit[1] === 'play' ? 'Play ' : 'Use ';
    return [verb + name + (on.length ? ', on ' + on.join(' and ') : ''), CARDS[name].text, name, (verb === 'Use ' ? verb : '') + name];
  }
  if ((hit = m.match(/^claim (.*)/))) return ['Claim milestone: ' + hit[1], 'Pay 8 M€ for 5 VP at the end.', null, hit[1]];
  if ((hit = m.match(/^fund (.*)/))) return ['Fund award: ' + hit[1], 'Pay 8, 14 or 20 M€. The leader at the end gets 5 VP.', null, 'Fund ' + hit[1]];
  if ((hit = m.match(/^(sell|discard) (.*)/))) return [(hit[1] === 'sell' ? 'Sell ' : 'Discard ') + hit[2], hit[1] === 'sell' ? 'Discard it for 1 M€.' : '', hit[2], (hit[1] === 'sell' ? 'Sell ' : 'Discard ') + hit[2]];
  throw Error('unknown step ' + m);
}

// One frame an action. Both players buy at the same time: one frame, with my choice.
function build() {
  frames = [];
  let from = null;
  const steps = game.steps;
  const add = f => { frames.push({...f, from}); from = f.state; };
  steps.forEach((s, i) => {
    if (s.kind === 'start' || s.kind === 'buy') {
      if (s.p !== me) return;
      const foe = steps[i + (me ? -1 : 1)];
      add({s, q: me, state: s.state, end: true, gen: s.state.gen, foe: foe.took.length,
        title: s.kind === 'start' ? `Start as ${s.options[0].corp}, keep ${s.took.length} of 10 cards` : `Buy ${s.took.length} of ${s.offered.length} cards`,
        text: s.kind === 'start' ? CORPS[s.options[0].corp] : '', short: s.kind === 'start' ? 'Start' : `Buy ${s.took.length}`});
    } else if (s.kind === 'turn') {
      let done = 0;
      [...s.mid, {to: s.path.length, state: s.state}].forEach((part, k) => {
        const all = s.path.slice(done, part.to), acts = all.filter(m => m[0] !== '@' && (m !== 'end turn' || all.length === 1));
        const told = (acts.length ? acts : ['end turn']).map(describe), end = part.to === s.path.length;
        const over = end && (part.state.gen > from.gen || i === steps.length - 1);
        done = part.to;
        add({s, q: s.p, state: part.state, end, first: k === 0, gen: from.gen, card: told[0][2], title: told.map(t => t[0]).join(', ') + (over && acts[0] === 'pass' ? `: end of ${i === steps.length - 1 ? 'the game' : 'generation ' + from.gen}` : ''),
          text: told[0][1] + (over && acts[0] === 'pass' ? ' Production: leftover energy becomes heat, then TR + M€ production and all other production.' : ''),
          short: told.length > 1 ? `Sell ${told.length} cards` : told[0][3]});
      });
    } else {
      const mine = s.p === me, names = s.kind === 'draw' ? [...s.drew, ...s.turned] : s.took;
      const verb = s.kind === 'draw' ? 'Draw' : 'Keep';
      add({s, q: s.p, state: s.state, end: true, gen: s.state.gen, short: `${verb} ${names.length}`, text: '',
        title: `${verb} ${names.length} card${names.length === 1 ? '' : 's'}${(mine || $('peek').checked) && names.length ? ': ' + names.join(', ') : ''}`});
    }
  });
}

function changes(f, q) {
  if (!f.from) return '';
  const a = f.from.p[q], b = f.state.p[q], out = [];
  RES.forEach((r, k) => { const d = b.stock[k] - a.stock[k]; if (d) out.push(sign(d) + ' ' + (k ? r.toLowerCase() : r)); });
  RES.forEach((r, k) => { const d = b.prod[k] - a.prod[k]; if (d) out.push(sign(d) + ' ' + (k ? r.toLowerCase() : r) + ' production'); });
  if (b.tr - a.tr) out.push(sign(b.tr - a.tr) + ' TR');
  if (b.hand.length - a.hand.length) out.push(sign(b.hand.length - a.hand.length) + ' cards in hand');
  [['green', 'greenery'], ['city', 'city'], ['special', 'special tile'], ['claim', 'claim']].forEach(([k, n]) => b[k].filter(i => !a[k].includes(i)).forEach(i => {
    const bonus = DATA.map[i][4];
    out.push(`placed ${n}${bonus && k !== 'claim' ? ' on ' + bonus : ''}`);
  }));
  return out.join(', ');
}
function shared(f) {
  if (!f.from) return '';
  const a = f.from, b = f.state, out = [];
  if (b.temp - a.temp) out.push(sign(b.temp - a.temp) + ' °C');
  if (b.oxygen - a.oxygen) out.push(sign(b.oxygen - a.oxygen) + '% oxygen');
  if (b.ocean.length - a.ocean.length) out.push(sign(b.ocean.length - a.ocean.length) + ' ocean');
  return out.join(', ');
}

const SIZE = 32, hex = (x, y, r) => [0, 1, 2, 3, 4, 5].map(k => { const t = Math.PI / 3 * k + Math.PI / 6; return (x + r * Math.cos(t)).toFixed(1) + ',' + (y + r * Math.sin(t)).toFixed(1); }).join(' ');
const first = [0, 1, 2, 3, 4, 5, 6, 7, 8].map(r => DATA.map.findIndex(s => s[0] === r));
const pos = DATA.map.map(([row], i) => [280 + SIZE * Math.sqrt(3) * (i - first[row] - (8 - Math.abs(row - 4)) / 2), 250 + SIZE * 1.5 * (row - 4)]);
function drawMap(f) {
  const tiles = {}, COLOR = {ocean: 'var(--sea)', green: 'var(--leaf)', city: 'var(--city)', special: 'var(--own)'}, claim = {};
  const read = (d, to) => { d.ocean.forEach(i => { to[i] = ['ocean']; }); d.p.forEach((p, q) => ['green', 'city', 'special'].forEach(k => p[k].forEach(i => { to[i] = [k, q]; }))); };
  const old = {};
  read(f.state, tiles); if (f.from) read(f.from, old);
  f.state.p.forEach((p, q) => p.claim.forEach(i => { claim[i] = q; }));
  $('map').innerHTML = pos.map(([x, y], i) => {
    const [, , sea, noctis, bonus] = DATA.map[i], t = tiles[i], fresh = t && !old[i] && f.from;
    const mark = t ? {ocean: '', green: '', city: 'City', special: 'Card'}[t[0]] : (noctis ? 'N ' : '') + bonus, owner = t ? t[1] : claim[i];
    return `<polygon points="${hex(x, y, 30)}" fill="${t ? COLOR[t[0]] : sea ? '#1d3650' : '#6a2a1c'}" stroke="${fresh ? 'var(--hot)' : sea ? 'var(--sea)' : '#8f4936'}" stroke-width="${fresh ? 5 : 1.5}"/>` +
      `<text x="${x}" y="${y + 1}"${t && t[0] === 'city' ? ' style="fill:#1a0b08"' : ''}>${mark}</text>` + (owner === undefined ? '' : `<rect x="${x - 6.5}" y="${y + 6}" width="13" height="13" rx="2" fill="var(--p${owner})" stroke="#1a0b08" stroke-width="1.5"/>`);
  }).join('');
}

const stores = (p, old) => RES.map((r, k) => {
  const d = old ? p.stock[k] - old.stock[k] : 0, e = old ? p.prod[k] - old.prod[k] : 0, made = (p.prod[k] < 0 ? '' : '+') + p.prod[k];
  return `<div title="${r}: ${p.stock[k]} in stock, ${made} production">${icon(r)}<b>${p.stock[k]} <em>/ ${made}</em></b><small>${d || e ? (d ? sign(d) : '0') + (e ? ' / ' + sign(e) : '') : ''}</small></div>`;
}).join('');
const isActive = n => DATA.actions.includes(n) || DATA.holders.includes(n);
const kind = n => /animal/.test(CARDS[n].tags) ? 'animal' : /microbe/.test(CARDS[n].tags) ? 'microbe' : 'science';

function draw() {
  const f = frames[at], p = f.state.p[me], o = f.state.p[1 - me], was = f.from && f.from.p[me], foeWas = f.from && f.from.p[1 - me], mine = f.q === me;
  drawMap(f);
  $('now').style.setProperty('--who', `var(--p${f.q})`);
  $('move').innerHTML = `${key(f.q)}${mine ? 'You' : 'Opponent'}: ${esc(f.title)}`;
  const parts = [[shared(f), ''], [changes(f, me), 'You: '], [changes(f, 1 - me), 'Opponent: ']].filter(x => x[0]);
  $('chg').innerHTML = f.s.kind === 'start' ? '' : parts.map(([t, who]) => who + esc(t)).join('<br>') || 'No change';
  const card = f.card && CARDS[f.card];
  $('txt').innerHTML = (card ? `<span class="meta" title="Printed cost, tags, card type">${icon('M€')}<b>${card.cost}</b>${icons(f.card)}<span>${card.type}</span></span>` : '') + esc(f.text) +
    (f.foe !== undefined ? `${f.text ? '<br>' : ''}The opponent keeps ${f.foe}.` : '') +
    (f.s.offered && mine ? `<br>Not kept: ${esc(f.s.offered.filter(n => !f.s.took.includes(n)).join(', ') || 'none')}` : '');
  const v = f.s.views[me], before = frames.slice(0, at).reverse().find(x => x.end && x.s !== f.s), change = before ? total(v) - total(before.s.views[me]) : 0;
  $('net').innerHTML = f.end ? `Your net after this: win <b>${pct(v[0])}</b>, margin <b>${sign(v[1], 1)}</b>${before ? `, score ${sign(change, 1)} since the turn before` : ''}` : 'Your net: scored at the end of the turn';
  $('track').innerHTML = [['Generation', f.state.gen, ''], ['Temperature', f.state.temp, '/ 8 °C', f.state.temp >= 8], ['Oxygen', f.state.oxygen, '/ 14%', f.state.oxygen >= 14], ['Oceans', f.state.ocean.length, '/ 9', f.state.ocean.length >= 9], ['TR', p.tr, `· ${p.points} points`]]
    .map(([n, x, goal, done]) => `<div>${icon(n)}<span>${n === 'TR' ? 'Terraform rating' : n}</span><span class="big${done ? ' done' : ''}">${x} <em>${goal}</em></span></div>`).join('');
  $('res').innerHTML = stores(p, was);
  $('handn').textContent = p.hand.length ? `Your hand after this step: ${p.hand.length} card${p.hand.length > 1 ? 's' : ''}` : 'Your hand after this step: empty';
  $('hand').innerHTML = p.hand.map(n => `<li class="${was && !was.hand.includes(n) ? 'new' : ''}" title="${esc(CARDS[n].text)}">${icons(n)}${esc(n)} <b>${CARDS[n].cost}</b></li>`).join('');
  $('tags').innerHTML = TAGS.map((t, k) => `<div class="${was && p.tags[k] > was.tags[k] ? 'up' : p.tags[k] ? '' : 'zero'}">${icon(t)}<b>${p.tags[k]}</b><span>${t}</span></div>`).join('');
  $('play').innerHTML = p.played.filter(isActive).map(n => {
    const r = p.on[n] || 0, d = was ? r - (was.on[n] || 0) : 0, act = DATA.actions.includes(n), used = p.used.includes(n);
    return `<li class="${act ? used ? 'used' : 'ready' : ''}" title="${esc(CARDS[n].text)}">${DATA.holders.includes(n) ? `<span class="res ${kind(n)}${r ? '' : ' none'}">${r} ${kind(n)}${d > 0 ? ' (+' + d + ')' : ''}</span>` : ''}${icons(n)}${esc(n)}<small>${act ? used ? 'Action used this generation' : 'Action ready' : 'Collects resources'}</small></li>`;
  }).join('') || '<li>None played yet</li>';
  $('other').textContent = [...p.played.filter(n => !isActive(n)), ...p.events.map(n => n + ' (event)')].join(', ') || 'None';
  const list = names => names.map(n => `<span title="${esc(CARDS[n].text)}">${icons(n)} ${esc(n)}${o.on[n] ? ` (${o.on[n]})` : ''}${DATA.actions.includes(n) ? o.used.includes(n) ? ' · used' : ' · action ready' : ''}</span>`).join(', ') || 'none';
  $('foe').innerHTML = `<h2>${key(1 - me)}Opponent: ${esc(o.corp)}</h2><p>TR <b>${o.tr}</b> · ${o.points} points · ${o.hand.length} cards in hand${o.passed ? ' · passed' : ''}${f.state.starter === me ? '' : ' · first player'}</p>
<div class="stores">${stores(o, foeWas)}</div><p>${TAGS.map((t, k) => o.tags[k] ? `${icon(t)} ${o.tags[k]}` : '').filter(Boolean).join(' &nbsp;')}</p>
${$('peek').checked ? `<p class="names"><b>Hand:</b> ${esc(o.hand.join(', ')) || 'empty'}</p>` : ''}<p class="names"><b>Played:</b> ${list(o.played)}</p>${o.events.length ? `<p class="names"><b>Events:</b> ${o.events.length}</p>` : ''}`;
  const by = x => x ? key(x - 1) + (x - 1 === me ? 'you' : 'opponent') : null;
  $('goals').innerHTML = MILESTONES.map(([n, goal], k) => `<span class="${f.state.milestone[k] ? 'taken' : ''}">${n} ${by(f.state.milestone[k]) || `${p.goals[k][0]} : ${o.goals[k][0]} of ${goal}`}</span>`).join('') +
    AWARDS.map((n, k) => `<span class="${f.state.award[k] ? 'taken' : ''}">${n} award ${p.goals[k][1]} : ${o.goals[k][1]}${f.state.award[k] ? ', funded by ' + by(f.state.award[k]) : ''}</span>`).join('');
  drawSearch(f);
  $('slider').value = at;
  $('ps').disabled = $('pg').disabled = !at; $('ns').disabled = $('ng').disabled = at === frames.length - 1;
  document.querySelectorAll('.moves button').forEach(b => b.setAttribute('aria-current', +b.dataset.i === at));
  const cur = document.querySelector('.moves [aria-current=true]'), box = $('moves');
  if (cur) box.scrollTop = cur.offsetTop - box.clientHeight / 2;
  $('cursor').setAttribute('x1', px(at)); $('cursor').setAttribute('x2', px(at));
}

const told = path => esc(path.filter(m => m[0] !== '@').map(m => describe(m)[3]).join(', then ')) + (path.some(m => m[0] === '@') ? ` <small>space ${path.filter(m => m[0] === '@').map(m => m.slice(1)).join(', ')}</small>` : '');
function drawSearch(f) {
  const s = f.s;
  if (f.q !== me || !s.options) { $('search').innerHTML = `<p style="color:var(--soft)">${f.q === me ? 'Nothing to choose here.' : 'The opponent\'s move. Step to one of yours to see the turns you compared.'}</p>`; return; }
  const cards = s.kind !== 'turn', value = o => o.played ?? o.score, best = value(s.options[0]), played = s.options.some(o => o.played !== undefined);
  $('search').innerHTML = `<p style="color:var(--soft)">${s.count} ${cards ? 'sets of cards' : 'whole turns of one or two actions'} scored before this ${cards ? 'purchase' : 'turn'}${s.cut ? '; <span class="late">list cut at the limit</span>' : ''}. Score = ${DATA.bonus} × win chance + margin.${played ? ' You move first, so the best 5 sets are judged by the best turn that follows.' : ''}</p>
<div class="opts"><table><tr><th></th><th>${cards ? 'Keep' : 'Turn'}</th><th>Against best</th><th>Score</th><th>Win</th><th>Margin</th><th>M€ after</th></tr>${s.options.slice(0, 15).map((o, k) => `<tr class="${k ? '' : 'best'}"><td>${k + 1}</td><td>${cards
    ? (s.kind === 'start' ? `<b>${esc(o.corp)}</b>: ` : '') + (esc(o.take.join(', ')) || 'no cards') + (o.next ? `<br><small>then ${told(o.next)}</small>` : '') : told(o.path)}</td><td>${k ? played && o.played === undefined ? 'not played on' : sign(value(o) - best, 1) : 'chosen'}</td><td>${value(o).toFixed(1)}</td><td>${pct(o.win)}</td><td>${sign(o.margin, 1)}</td><td>${o.money}</td></tr>`).join('')}</table></div>`;
}

const W = 1200, H = 150, px = i => 44 + (W - 60) * i / Math.max(1, frames.length - 1) * .985, py = v => 10 + (H - 34) * (1 - v);
function drawLine() {
  const ends = frames.map((f, i) => [f, i]).filter(([f]) => f.end);
  let g = 0;
  $('line').innerHTML = `<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="Your chance to win over the game">${[0, .5, 1].map(v => `<line x1="44" x2="${W}" y1="${py(v)}" y2="${py(v)}" stroke="#7a3a2a"/><text x="4" y="${py(v) + 4}">${100 * v}%</text>`).join('')}
${frames.map((f, i) => f.gen === g ? '' : (g = f.gen, `<text x="${px(i)}" y="${H - 6}">${i ? '' : 'gen '}${g}</text>`)).join('')}
<path d="${ends.map(([f, i], k) => `${k ? 'L' : 'M'}${px(i).toFixed(1)} ${py(f.s.views[me][0]).toFixed(1)}`).join('')}" fill="none" stroke="var(--p${me})" stroke-width="2"/><line id="cursor" y1="10" y2="${H - 24}" stroke="var(--hot)" stroke-width="2"/>
${ends.map(([f, i]) => `<rect data-i="${i}" x="${px(i) - 5}" y="0" width="10" height="${H}" fill="transparent"><title>Generation ${f.gen}: ${esc((f.q === me ? 'you: ' : 'opponent: ') + f.title)}, win ${pct(f.s.views[me][0])}</title></rect>`).join('')}</svg>`;
}

const go = i => { at = Math.max(0, Math.min(frames.length - 1, i)); draw(); };
function load(keep) {
  const spot = keep && frames[at] && frames[at].s;
  build();
  const p = game.steps.at(-1).state.p, mine = game.points[me], other = game.points[1 - me], won = me ? 1 - game.result : game.result;
  $('verdict').textContent = `You ${won > .5 ? 'win' : won < .5 ? 'lose' : 'draw'} ${mine} : ${other} after ${game.generations} generations.`;
  const view = q => `<option value="${q}"${q === me ? ' selected' : ''}>You are player ${q + 1}: ${esc(p[q].corp)}</option>`;
  $('pov').innerHTML = view(0) + view(1);
  $('slider').max = frames.length - 1;
  const gens = {};
  frames.forEach((f, i) => (gens[f.gen] ??= []).push(i));
  $('moves').innerHTML = Object.entries(gens).map(([g, is]) => `<h2>Generation ${g}</h2>` + is.map(i => `<button data-i="${i}" title="${frames[i].q === me ? 'You' : 'Opponent'}">${key(frames[i].q)}${esc(frames[i].short)}</button>`).join('')).join('');
  drawLine();
  go(keep ? Math.max(0, frames.findIndex(f => f.s === spot || f.s.state === spot?.state)) : 0);
}

$('intro').innerHTML = `The strongest net so far (${esc(DATA.nets[0].split('/').slice(-2).join('/'))}) plays both sides. You see what one of them sees. <a href="duel.html">Both sides and all scores</a>`;
$('game').innerHTML = DATA.games.map((g, k) => `<option value="${k}">${g.corporate ? 'Corporate Era' : 'Base game'}: ${esc(g.steps.at(-1).state.p.map(p => p.corp).join(' vs '))}, ${g.points.join(' : ')}</option>`).join('');
const open = k => { game = DATA.games[k]; load(false); };
$('game').onchange = e => open(+e.target.value);
$('pov').onchange = e => { me = +e.target.value; load(true); };
$('peek').onchange = () => load(true);
$('slider').oninput = e => go(+e.target.value);
$('ps').onclick = () => go(at - 1); $('ns').onclick = () => go(at + 1);
$('pg').onclick = () => { const g = frames[at].gen, i = frames.findIndex(f => f.gen === g); go(i < at ? i : frames.findIndex(f => f.gen === g - 1)); };
$('ng').onclick = () => { const i = frames.findIndex(f => f.gen > frames[at].gen); go(i < 0 ? frames.length - 1 : i); };
$('moves').onclick = $('line').onclick = e => { const b = e.target.closest('[data-i]'); if (b) go(+b.dataset.i); };
document.addEventListener('keydown', e => { if (/INPUT|SELECT/.test(e.target.tagName) && e.target.type !== 'checkbox') return; if (e.key === 'ArrowRight') go(at + 1); if (e.key === 'ArrowLeft') go(at - 1); });
open(0);
