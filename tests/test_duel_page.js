// Plays whole games through web/duel.js with a stand-in for the browser and its own engine:
// node tests/test_duel_page.js NET [SEED] [GAMES] [PLAYERS] (3 to 5: build/table). We follow the first advice, the others move at random.
const {spawn, spawnSync} = require('child_process'), path = require('path'), readline = require('readline');
const root = path.join(__dirname, '..'), [net, seed = '1', games = '2', players = '2'] = process.argv.slice(2);
const engine = spawn(path.join(root, +players > 2 ? 'build/table' : 'build/duel'), ['advise', '--weights', net, '--limit', '30000', '--sets', '16'], {stdio: ['pipe', 'pipe', 'inherit']});
const waiting = [];
readline.createInterface({input: engine.stdout}).on('line', l => waiting.shift()(l));
engine.on('exit', c => { if (waiting.length) { console.log('ENGINE DIED', c, asked); process.exit(1); } });
let asked = '', slowest = 0;
const ask = q => new Promise(r => { asked = q; waiting.push(r); engine.stdin.write(q + '\n'); });
const info = JSON.parse(spawnSync('python3', ['-c', `import sys; sys.path.insert(0, '${root}/web'); import server; from pathlib import Path; print(server.card_info(server.Engine(Path('${path.resolve(net)}'), True, ${+players > 2 ? 'True' : 'False'})))`], {encoding: 'utf8'}).stdout);
const els = {}, bad = /undefined|NaN|\[object/;
global.document = {getElementById: i => els[i] ??= {innerHTML: '', textContent: '', focus() {}, select() {}, setSelectionRange() {}}, addEventListener() {}};
global.localStorage = {getItem: () => null, setItem() {}};
global.confirm = () => true;
global.fetch = async (url, o) => ({json: async () => {
  if (url === '/cards') return info;
  const t = Date.now(), reply = JSON.parse(await ask(o.body));
  slowest = Math.max(slowest, Date.now() - t);
  return reply;
}});
let state = +seed * 7919 + 1;
const rnd = n => { state = (state * 48271) % 2147483647; return state % n; };
const page = require(path.join(root, 'web/duel.js'));
const look = () => { for (const i of ['left', 'middle', 'right']) { const m = els[i].innerHTML.match(/.{0,80}(undefined|NaN|\[object).{0,40}/); if (m) throw Error(i + ' ' + m[0] + ' after ' + asked); } };
async function act(name, x, may) {
  const before = page.error;  // may still be shown
  await page.actions[name](x); look();
  if (page.error && page.error !== before && !may) throw Error(`${name} ${x}: ${page.error} after ${asked}`);
}
const unseen = () => { const a = page.answer, s = a.state, gone = new Set(s ? [...s.p[0].hand, ...s.p.flatMap(p => [...p.played, ...p.events]), ...(a.offered || []), ...(a.kept || []), ...(a.passed || [])] : []); return (s ? a.corporate : page.form.mode) ? page.info.corporate.filter(n => !gone.has(n)) : page.info.base.filter(n => !gone.has(n)); };
async function enter(n) { for (let k = 0; k < n; ++k) { const l = unseen().filter(c => !page.form.picked.includes(c)); await act('pick', l[rnd(l.length)]); } }
const notes = new Set(), moved = [0, 0];
async function play(number) {
  await act('fresh'); await act('mode', number % 2); if (+players > 2) await act('players', players); await act('starter', rnd(+players)); if (+players === 2) await act('draft', number % 4 > 1 ? 1 : 0);
  const corps = page.info.corps.map(c => c.name).slice(0, number % 2 ? 12 : 10).sort(() => rnd(3) - 1);
  for (const c of corps.slice(0, 2)) { page.form.corpSearch = c.slice(1, 6); await act('pickCorp', c); } await enter(10); await act('setup');
  let steps = 0, picks = 0, asks = 0, waited = 0, robbed = 0, poor = 0, several = 0, drew = 0, shared = 0;
  for (; page.answer.phase !== 'over' && steps < 1500; ++steps) {
    const a = page.answer, foe = a.state.turn > 0;
    if (rnd(25) === 0 && steps > 3) { await act('undo'); continue; }
    if (rnd(15) === 0 && a.phase === 'act') {  // a tile that went elsewhere, a card that was not played
      const tiles = [...a.state.ocean, ...a.state.p.flatMap(p => [...p.green, ...p.city, ...p.special])], from = tiles[rnd(tiles.length)], to = rnd(61);
      if (tiles.length && !tiles.includes(to)) {
        await act('space', from); await act('space', to, true);
        const s = page.answer.state, now = [...s.ocean, ...s.p.flatMap(p => [...p.green, ...p.city, ...p.special])];
        if (!now.includes(to) || now.includes(from)) throw Error('tile not moved'); 
        ++moved[/bonuses/.test(page.error) ? 1 : 0]; continue;
      }
    }
    if (rnd(60) === 0 && a.phase === 'act' && !foe && a.state.p[0].played.length) { const c = a.state.p[0].played[0]; await act('back', c); if (!page.answer.state.p[0].hand.includes(c)) throw Error('not back in hand'); continue; }
    for (const o of a.options || []) for (const n of [...(o.notes || []), ...(o.next_notes || [])]) if (n) notes.add(n);
    if (a.phase === 'corporation' || a.phase === 'buy' || a.phase === 'choose') await act('take');
    else if (a.phase === 'foe') { if (a.state.p[a.who].corp) throw Error('asked twice'); await act('pickCorp', corps[1 + a.who]); }
    else if (a.phase === 'hands' || (a.phase !== 'oceans' && (a.ask || /data-do="sync"/.test(els.right.innerHTML)))) {
      if (foe && !['offer', 'pack'].includes(a.phase)) throw Error('asked between the turns of others');
      const way = a.ask && a.ways[rnd(a.ways.length)];
      if (a.phase !== 'hands' && !/Go on/.test(els.right.innerHTML.replace(/<button class="main"/, ''))) throw Error('no form');
      if (!/<input/.test(els.right.innerHTML)) throw Error('an empty form');
      const now = page.answer, typed = {}, list = way ? [] : now.unsure || [], want = [];
      if (way) { ++robbed; a.ask.forEach((q, k) => { typed[`${q.q} ${q.f}`] = way.have[k]; }); }
      if (list.length) ++waited;
      if (new Set(list.map(u => u.q)).size > 1) ++several;
      for (const q of new Set(list.map(u => u.q))) {
        const sum = n => list.filter(u => u.q === q).reduce((s, u) => s + u[n], 0), had = now.state.p[q].stock, heat = Math.min(sum('heat'), had[5]);
        if (sum('steel')) want.push([q, 1, had[1] + rnd(sum('steel') + 1)]);
        if (sum('titanium')) want.push([q, 2, had[2] + rnd(sum('titanium') + 1)]);
        if (heat) want.push([q, 5, had[5] - rnd(heat + 1)]);
      }
      for (const [q, r, n] of want) typed[`${q} ${r}`] = n;
      for (const q of now.warm || []) if (typed[`${q} 5`] === undefined) { const n = now.state.p[q].stock[5]; typed[`${q} 5`] = n - rnd(n + 1); want.push([q, 5, typed[`${q} 5`]]); }
      if (a.phase === 'hands') { ++asks; now.state.p.forEach((p, k) => { if (k && now.owed[k]) typed[`${k} hand`] = Math.max(0, p.hand.length - rnd(now.owed[k] + 1)); }); }
      page.form.sync = typed; await act('sync', undefined, true);
      if (/No way to pay/.test(page.error)) ++poor; else if (page.error && page.answer === now) throw Error(page.error);
      {
        const p = page.answer.state.p;
        if (way && a.phase !== 'hands' && !/No way/.test(page.error)) a.ask.forEach((q, k) => { const P = p[q.q], v = q.f.startsWith('stock') ? P.stock[+q.f[5]] : q.f.startsWith('prod') ? P.prod[+q.f[4]] : q.f === 'tr' ? P.tr : P.on[page.info.cards[+q.f.slice(3)].name] || 0; if (v !== way.have[k]) throw Error(`${JSON.stringify(q)} is ${v}, typed ${way.have[k]}`); });
        for (const [q, r, n] of want) if (p[q].stock[r] !== n) throw Error(`player ${q} has ${p[q].stock}, typed ${JSON.stringify(typed)}`);
        for (let k = 1; k < p.length; ++k) if (typed[`${k} hand`] !== undefined && p[k].hand.length !== typed[`${k} hand`]) throw Error('hand');
      }
      if (page.answer.phase === 'hands' || (page.answer.unsure || []).length >= Math.max(1, (a.unsure || []).length)) throw Error('still asking');
    }
    else if (a.phase === 'offer') { await enter(4); await act('offer'); }
    else if (a.phase === 'pack') { await enter(a.need); await act('pack'); }
    else if (a.phase === 'pick') { ++picks; await act('draw', a.picks[rnd(4) ? 0 : rnd(a.picks.length)].card); }
    else if (a.phase === 'foetook') { await act('foetook', a.passed[rnd(a.passed.length)]); if (page.answer.phase === 'buy' && page.answer.offered.length !== 4) throw Error('not four cards'); }
    else if (a.phase === 'foebuy') await act('foebuy', Math.min(rnd(5), Math.floor(a.state.p[a.who].stock[0] / 3)));
    else if (a.phase === 'oceans') {
      ++shared; const w = a.ways[rnd(a.ways.length)]; page.form.sync = Object.fromEntries(a.ask.map((q, k) => [`${q.q} ${q.f}`, w.have[k]]));
      await act('oceans'); if (page.answer.phase === 'oceans') throw Error('still asking');
      a.ask.forEach((q, k) => { if (page.answer.state.p[q.q].stock[+q.f[5]] !== w.have[k]) throw Error('oceans not moved'); });
      if (a.state.ocean.length !== page.answer.state.ocean.length) throw Error('an ocean lost');
    }
    else if (a.phase === 'drew') { ++drew; const n = a.state.p[0].hand.length; await enter(a.late); await act('drew'); if (page.answer.state.p[0].hand.length !== n + a.late) throw Error('drawn cards lost'); }
    else if (a.phase === 'reveal') {
      if (!foe && !a.left && !a.look && !a.search) throw Error('asked for cards that are not seen yet');
      if (foe && !a.search) throw Error('asked what they kept');
      else if (a.search && rnd(2)) await act('searched', rnd(2));
      else { await enter(foe ? 1 : a.draw + a.look + a.search); await act('reveal'); }
    } else if (a.phase === 'discard' && foe) await act('foediscard', rnd(2));
    else if (a.phase === 'place' && (foe || rnd(2))) { const to = a.legal[rnd(a.legal.length)].m; await act('space', to[1]); if (page.answer === a) await act('move', to.join(' ')); }
    else if (!foe) {
      if (rnd(12) === 0) { await act('edit', '0 stock0'); await act('look', rnd(a.options.length)); }
      if (rnd(6) === 0) await act('first', rnd(a.options.length)); else await act('plan', 0);
    } else {
      const s = a.state.p[a.state.turn], cards = Object.keys(a.plays || {}), r = rnd(10);
      if (r === 0) { const q = rnd(+players), hand = a.state.p[0].hand; await [() => act('goal', rnd(5), true), () => act('settile', '0 0', true), () => hand.length ? act('drop', hand[0]) : 0, () => s.played.length ? act('untable', s.played[0]) : 0,
        () => act('force', unseen()[0], true), () => s.played.length ? act('act', s.played.at(-1), true) : 0, () => act('turn', `${q} ${1 + rnd(2)}`)][rnd(6)](); }
      else if (r < 5 && cards.length) { await act('pick', cards[rnd(cards.length)]); if (page.form.card && page.answer === a) { const l = a.plays[page.form.card].legal; await act('move', l[rnd(l.length)].m.join(' ')); } }
      else if (r === 5 && s.hand.length && !a.first) { page.form.sell = 1 + rnd(Math.min(3, s.hand.length)); await act('foesell'); }
      else await act('move', a.legal[rnd(a.legal.length)].m.join(' '));
    }
  }
  if (page.answer.phase !== 'over') throw Error('not finished');
  if (!asks) throw Error('hands not asked');
  console.log(`asked: hands ${asks}, payments or robberies ${waited} (ways ${robbed}, several players ${several}), not affordable ${poor}, drawn cards later ${drew}, oceans shared ${shared}`);
  console.log(`ok: ${steps} steps, ${page.answer.state.p.map(p => p.points).join(' : ')} in ${page.answer.state.gen - 1} generations, ${picks} draft picks`);
  if (+players === 2 && number % 4 > 1 !== picks > 0) throw Error('draft setting ignored');
}
(async () => { await page.main(); for (let g = 0; g < +games; ++g) await play(g + +seed); console.log(`slowest answer ${slowest} ms; tiles moved with bonuses ${moved[0]}, without ${moved[1]}; ${notes.size} notes`); if (process.env.NOTES) console.log([...notes].join('\n')); engine.kill(); process.exit(0); })()
  .catch(e => { console.log('FAILED', e.message.slice(0, 200), '\n...', asked.slice(-300)); process.exit(1); });
