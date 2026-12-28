// Replays of two-player games with the scores of the search. Data: `make duel-games`.
'use strict';
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));
const RES = ['M€', 'Steel', 'Titanium', 'Plants', 'Energy', 'Heat'];
const MILESTONES = ['Terraformer', 'Mayor', 'Gardener', 'Builder', 'Planner'];
const AWARDS = ['Landlord', 'Banker', 'Scientist', 'Thermalist', 'Miner'];
const pct = x => (100 * x).toFixed(1) + '%';
const sign = (x, n = 1) => (x >= 0 ? '+' : '−') + Math.abs(x).toFixed(n);
let game, at = 0;

const key = p => `<i class="key k${p}"></i>`;
const who = p => `${key(p)}Player ${p + 1}`;
// Chance that player 1 wins, as player 1's net and as player 2's net see it.
const chance = (s, q) => q ? 1 - s.views[1][0] : s.views[0][0];
const total = v => DATA.bonus * v[0] + v[1];
const step = m => m[0] === '@' ? 'on space ' + m.slice(1) : m;
const path = l => esc(l.map(step).join(', ')).replace(/, on space/g, ' on space') || 'nothing';
const chips = (names, got = [], old = '') => `<div class="cards">${names.map(n => `<span class="${old}${got.includes(n) ? ' got' : ''}" title="${esc(tip(n))}">${esc(n)}</span>`).join('') || '<em class="note">none</em>'}</div>`;
const tip = n => { const c = CARDS[n]; return c ? `${c.cost} M€ · ${c.tags || 'no tags'} · ${c.text}` : n; };

function title(s) {
  if (s.kind === 'start') return `starts as ${esc(s.options[0].corp)}, keeps ${s.took.length} of 10 cards`;
  if (s.kind === 'buy') return `buys ${s.took.length} of ${s.offered.length} cards`;
  if (s.kind === 'draw') return `draws ${s.drew.length + s.turned.length} card(s)`;
  if (s.kind === 'choose') return `keeps ${s.took.length} of ${s.offered.length} cards`;
  return path(s.path);
}
const forced = s => s.kind === 'turn' && s.count === 1;

// The largest changes of a net's own score from one step to the next.
function jumps() {
  const last = [null, null], out = [];
  game.steps.forEach((s, i) => {
    if (i && (s.kind !== 'start')) {
      [0, 1].forEach(q => { if (last[q] !== null) out.push({i, q, by: total(s.views[q]) - last[q]}); });
    }
    [0, 1].forEach(q => { last[q] = total(s.views[q]); });
  });
  return out.sort((a, b) => Math.abs(b.by) - Math.abs(a.by)).slice(0, 12);
}

const W = 1200, H = 170, L = 40, R = 110, T = 12, B = 22;
const px = i => L + (W - L - R) * i / Math.max(1, game.steps.length - 1), py = v => T + (H - T - B) * (1 - v);
function chart() {
  const line = q => game.steps.map((s, i) => `${i ? 'L' : 'M'}${px(i).toFixed(1)} ${py(chance(s, q)).toFixed(1)}`).join('');
  let gens = '', g = 0;
  game.steps.forEach((s, i) => { if (s.state.gen !== g) { g = s.state.gen; gens += `<line x1="${px(i)}" x2="${px(i)}" y1="${T}" y2="${H - B}" stroke="#7a3a2a" stroke-width=".6"/><text x="${px(i) + 2}" y="${H - 6}">${g}</text>`; } });
  $('chart').innerHTML = `<p class="note">Chance that player 1 wins after each step, as seen by ${key(0)}player 1's net and ${key(1)}player 2's net (one minus its own chance). Each knows only its own hand. Numbers below: generation. Click to go there.</p>
<svg viewBox="0 0 ${W} ${H}" role="img" aria-label="Chance of player 1 to win over the game">
${[0, .5, 1].map(v => `<line x1="${L}" x2="${W - R}" y1="${py(v)}" y2="${py(v)}" stroke="#7a3a2a"/><text x="4" y="${py(v) + 4}">${100 * v}%</text>`).join('')}${gens}
<path d="${line(0)}" fill="none" stroke="var(--p0)" stroke-width="2" vector-effect="non-scaling-stroke"/><path d="${line(1)}" fill="none" stroke="var(--p1)" stroke-width="2" vector-effect="non-scaling-stroke"/>
<line id="cursor" y1="${T}" y2="${H - B}" stroke="var(--hot)" stroke-width="2" vector-effect="non-scaling-stroke"/></svg><p id="hover" class="note">&nbsp;</p>`;
  const svg = $('chart').querySelector('svg');
  const find = e => { const r = svg.getBoundingClientRect(); return Math.max(0, Math.min(game.steps.length - 1, Math.round(((e.clientX - r.left) / r.width * W - L) / (W - L - R) * (game.steps.length - 1)))); };
  svg.onclick = e => go(find(e));
  svg.onmousemove = e => { const i = find(e), s = game.steps[i]; $('hover').innerHTML = `Generation ${s.state.gen}: ${who(s.p)} ${title(s)}. Player 1 wins: ${pct(chance(s, 0))} by net 1, ${pct(chance(s, 1))} by net 2`; };
}

function map(s, before) {
  const [a, b] = s.state.p, tile = {};
  s.state.ocean.forEach(i => { tile[i] = ['ocean', 'var(--sea)']; });
  [a, b].forEach((p, q) => ['green', 'city', 'special'].forEach(k => p[k].forEach(i => { tile[i] = [k === 'special' ? 'tile' : k, `var(--p${q})`]; })));
  const had = new Set(before ? [...before.state.ocean, ...before.state.p.flatMap(p => [...p.green, ...p.city, ...p.special])] : []);
  const claim = {};
  [a, b].forEach((p, q) => p.claim.forEach(i => { claim[i] = q; }));
  return `<svg viewBox="0 0 548 486" role="img" aria-label="Map">${DATA.map.map(([row, x, sea, noctis, bonus], i) => {
    const cx = 34 + (x - Math.abs(row - 4) / 2) * 60, cy = 34 + row * 52, t = tile[i];
    const pts = [0, 1, 2, 3, 4, 5].map(k => { const r = Math.PI / 180 * (60 * k - 90); return `${(cx + 32 * Math.cos(r)).toFixed(1)},${(cy + 32 * Math.sin(r)).toFixed(1)}`; }).join(' ');
    const edge = t && !had.has(i) ? 'stroke="var(--hot)" stroke-width="4"' : `stroke="${claim[i] !== undefined ? `var(--p${claim[i]})` : sea ? '#3d9be0' : 'var(--line)'}" stroke-width="1.5"`;
    return `<g><title>space ${i}${bonus ? ', bonus ' + bonus : ''}</title><polygon points="${pts}" fill="${t ? t[1] : 'var(--deep)'}" ${edge}/><text x="${cx}" y="${cy + 3}">${t ? t[0] : noctis ? 'Noctis' : bonus}</text><text x="${cx}" y="${cy + 19}" style="font-size:9px;opacity:.75">${i}</text></g>`;
  }).join('')}</svg>`;
}

function side(s, before, q) {
  const p = s.state.p[q], o = before && before.state.p[q], v = s.views[q];
  const fresh = k => o ? p[k].filter(n => !o[k].includes(n)) : [];
  return `<div class="side ${s.p === q ? 'on' : ''}"><h2>${who(q)} ${esc(p.corp)}${p.passed ? ' · passed' : ''}${s.state.starter === q ? ' · starts' : ''}</h2>
<p>TR ${p.tr} · points now <b>${p.points}</b> · its net: win <b>${pct(v[0])}</b>, margin ${sign(v[1])}, ${v[2].toFixed(1)} generations left</p>
<div class="stores">${RES.map((n, r) => `<div><small>${n}</small><b>${p.stock[r]}</b> <span class="note">${sign(p.prod[r], 0)}</span></div>`).join('')}</div>
<p class="note">Hand (${p.hand.length})</p>${chips(p.hand, fresh('hand'))}
<p class="note">Played (${p.played.length + p.events.length})</p>${chips([...p.played.map(n => n), ...p.events], [...fresh('played'), ...fresh('events')], 'old')}
${Object.keys(p.on).length ? `<p class="note">Resources: ${Object.entries(p.on).map(([n, c]) => `${esc(n)} ${c}`).join(', ')}</p>` : ''}</div>`;
}

function goals(s) {
  const [a, b] = s.state.p, name = v => v ? key(v - 1) + 'player ' + v : '–';
  return `<details><summary>Milestones and awards</summary><table><tr><th></th><th>Name</th><th>Taken by</th><th>P1</th><th>P2</th></tr>
${MILESTONES.map((n, k) => `<tr><td></td><td>${n}</td><td>${name(s.state.milestone[k])}</td><td>${a.goals[k][0]}</td><td>${b.goals[k][0]}</td></tr>`).join('')}
${AWARDS.map((n, k) => `<tr><td></td><td>${n} (award)</td><td>${name(s.state.award[k])}</td><td>${a.goals[k][1]}</td><td>${b.goals[k][1]}</td></tr>`).join('')}</table></details>`;
}

function options(s) {
  if (!s.options) return '';
  const cards = s.kind !== 'turn', played = s.options.some(o => o.played !== undefined);
  const value = o => played ? o.played : o.score, best = value(s.options[0]);
  const rows = s.options.map((o, k) => {
    const what = cards ? (s.kind === 'start' ? `<b>${esc(o.corp)}</b>: ` : '') + (esc(o.take.join(', ')) || 'no cards') + (o.next ? `<div class="note">then ${path(o.next)}</div>` : '')
      : path(o.path) + (o.spaces ? `<div class="note">other spaces: ${o.spaces.map(([at, v]) => `${at.join('+')} (${sign(v - o.score, 2)})`).join(', ')}</div>` : '');
    const loss = value(o) === undefined ? '–' : k ? sign(value(o) - best, 2) : 'chosen';
    return `<tr class="${k ? '' : 'best'}"><td>${k + 1}</td><td>${what}</td><td>${loss}</td>${played ? `<td>${o.played === undefined ? '–' : o.played.toFixed(1)}</td>` : ''}<td>${o.score.toFixed(1)}</td><td>${pct(o.win)}</td><td>${sign(o.margin)}</td><td>${o.left.toFixed(1)}</td><td>${o.money}</td></tr>`;
  }).join('');
  return `<p class="note">${s.count} ${cards ? 'sets' : 'turns'} scored${s.cut ? ', <b class="hot">list cut at the limit: not every second action was tried</b>' : ''}. Score = ${DATA.bonus} × win chance + margin.
${played ? 'The best 5 sets were also scored after their best first turn; that score decides.' : ''}${cards ? '' : ' Shown: the best 20, then the best turn with each action not yet in the list.'}</p>
<div class="scroll"><table><tr><th></th><th>${cards ? 'Cards kept' : 'Turn'}</th><th>Against best</th>${played ? '<th>After first turn</th>' : ''}<th>Score</th><th>Win</th><th>Margin</th><th>Gens left</th><th>M€ after</th></tr>${rows}</table></div>`;
}

function show() {
  const s = game.steps[at], before = game.steps[at - 1];
  $('where').textContent = `step ${at + 1} of ${game.steps.length}, generation ${s.state.gen}`;
  $('cursor').setAttribute('x1', px(at)), $('cursor').setAttribute('x2', px(at));
  $('left').innerHTML = `<p>Temperature <b>${s.state.temp} °C</b> · oxygen <b>${s.state.oxygen}%</b> · oceans <b>${s.state.ocean.length}/9</b></p>${map(s, before)}
<div class="sides">${side(s, before, 0)}${side(s, before, 1)}</div>${goals(s)}`;
  const change = before && s.kind !== 'start' ? [0, 1].map(q => `player ${q + 1} ${sign(total(s.views[q]) - total(before.views[q]))}`).join(', ') : '';
  $('right').innerHTML = `<div class="now"><p class="note">${who(s.p)} ${esc(s.state.p[s.p].corp)}</p><p class="what">${title(s)}</p>
${s.offered ? '<p class="note">Offered, kept ones outlined</p>' + chips(s.offered, s.took) : ''}${s.kind === 'draw' ? chips([...s.drew, ...s.turned]) : ''}
${change ? `<p class="note">Score in each net's own eyes since the step before: ${change}</p>` : ''}</div>${options(s)}
<details open><summary>Largest changes of score in one step (where a net was surprised, or wrong)</summary><div class="jumps">${jumps().map(j => `<button data-at="${j.i}">${key(j.q)}${sign(j.by, 0)} · gen ${game.steps[j.i].state.gen}, step ${j.i + 1}</button>`).join('')}</div></details>`;
}

function go(i) { at = Math.max(0, Math.min(game.steps.length - 1, i)); show(); }
function move(by) {
  let i = at + by;
  while ($('skip').checked && game.steps[i] && forced(game.steps[i]) && game.steps[i + by]) i += by;
  go(i);
}
function generation(by) {
  const g = game.steps[at].state.gen;
  if (by > 0) { const i = game.steps.findIndex(s => s.state.gen > g); go(i < 0 ? game.steps.length - 1 : i); }
  else { const first = game.steps.findIndex(s => s.state.gen === g); go(first < at ? first : game.steps.findIndex(s => s.state.gen === g - 1)); }
}
function open(k) { game = DATA.games[k]; at = 0; chart(); show(); }

$('game').innerHTML = DATA.games.map((g, k) => `<option value="${k}">${g.corporate ? 'Corporate Era' : 'Base'} ${k + 1}: ${esc(g.steps.at(-1).state.p.map(p => p.corp).join(' vs '))}, ${g.points.join(' : ')}, ${g.generations} generations</option>`).join('');
$('game').onchange = e => open(+e.target.value);
$('ps').onclick = () => move(-1); $('ns').onclick = () => move(1); $('pg').onclick = () => generation(-1); $('ng').onclick = () => generation(1);
$('right').onclick = e => { const b = e.target.closest('[data-at]'); if (b) go(+b.dataset.at); };
document.onkeydown = e => {
  if (e.target.tagName === 'SELECT') return;
  if (e.key === 'ArrowRight') move(1); else if (e.key === 'ArrowLeft') move(-1); else return;
  e.preventDefault();
};
open(0);
