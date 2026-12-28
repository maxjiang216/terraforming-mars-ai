// Plays whole games through web/duel.js with a stand-in for the browser and its own engine:
// node tests/test_duel_page.js NET [SEED] [GAMES]. We follow the first advice, the opponent moves at random.
const {spawn, spawnSync} = require('child_process'), path = require('path'), readline = require('readline');
const root = path.join(__dirname, '..'), [net, seed = '1', games = '2'] = process.argv.slice(2);
const engine = spawn(path.join(root, 'build/duel'), ['advise', '--weights', net, '--limit', '30000', '--sets', '16'], {stdio: ['pipe', 'pipe', 'inherit']});
const waiting = [];
readline.createInterface({input: engine.stdout}).on('line', l => waiting.shift()(l));
engine.on('exit', c => { if (waiting.length) { console.log('ENGINE DIED', c, asked); process.exit(1); } });
let asked = '', slowest = 0;
const ask = q => new Promise(r => { asked = q; waiting.push(r); engine.stdin.write(q + '\n'); });
const info = JSON.parse(spawnSync('python3', ['-c', `import sys; sys.path.insert(0, '${root}/web'); import server; from pathlib import Path; print(server.card_info(server.Engine(Path('${path.resolve(net)}'), True)))`], {encoding: 'utf8'}).stdout);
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
  await act('fresh'); await act('mode', number % 2); await act('starter', rnd(2)); await act('draft', number % 4 > 1 ? 1 : 0);
  const corps = page.info.corps.map(c => c.name).slice(0, number % 2 ? 12 : 10).sort(() => rnd(3) - 1);
  for (const c of corps.slice(0, 2)) { page.form.corpSearch = c.slice(1, 6); await act('pickCorp', c); } await enter(10); await act('setup');
  let steps = 0, picks = 0;
  for (; page.answer.phase !== 'over' && steps < 1500; ++steps) {
    const a = page.answer, foe = a.state.turn === 1;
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
    else if (a.phase === 'foe') { await act('pickCorp', corps[2]); await act('foe', rnd(7)); }
    else if (a.phase === 'offer') { await enter(4); await act('offer'); }
    else if (a.phase === 'pack') { await enter(a.need); await act('pack'); }
    else if (a.phase === 'pick') { ++picks; await act('draw', a.picks[rnd(4) ? 0 : rnd(a.picks.length)].card); }
    else if (a.phase === 'foetook') { await act('foetook', a.passed[rnd(a.passed.length)]); if (page.answer.phase === 'buy' && page.answer.offered.length !== 4) throw Error('not four cards'); }
    else if (a.phase === 'foebuy') await act('foebuy', Math.min(rnd(5), Math.floor(a.state.p[1].stock[0] / 3)));
    else if (a.phase === 'reveal') {
      if (foe && !a.search) await act('foekeep', a.price ? (a.state.p[1].stock[0] >= 3 ? rnd(2) : 0) : a.keep);
      else if (a.search && rnd(2)) await act('searched', rnd(2));
      else { await enter(foe ? 1 : a.draw + a.look + a.search); await act('reveal'); }
    } else if (a.phase === 'discard' && foe) await act('foediscard', rnd(2));
    else if (a.phase === 'place' && (foe || rnd(2))) await act('space', a.legal[rnd(a.legal.length)].m[1]);
    else if (!foe) {
      if (rnd(12) === 0) { await act('edit', '0 stock0'); await act('look', rnd(a.options.length)); }
      if (rnd(6) === 0) await act('first', rnd(a.options.length)); else await act('plan', 0);
    } else {
      const s = a.state.p[1], cards = Object.keys(a.plays || {}), r = rnd(10);
      if (r === 0) { const q = rnd(2), hand = a.state.p[0].hand; await [() => act('goal', rnd(5), true), () => act('settile', '0 0', true), () => hand.length ? act('drop', hand[0]) : 0, () => s.played.length ? act('untable', s.played[0]) : 0,
        () => act('force', unseen()[0], true), () => s.played.length ? act('act', s.played.at(-1), true) : 0, () => act('turn', `${q} ${1 + rnd(2)}`)][rnd(6)](); }
      else if (r < 5 && cards.length) { await act('pick', cards[rnd(cards.length)]); if (page.form.card && page.answer === a) { const l = a.plays[page.form.card].legal; await act('move', l[rnd(l.length)].m.join(' ')); } }
      else if (r === 5 && s.hand.length && !a.first) { page.form.sell = 1 + rnd(Math.min(3, s.hand.length)); await act('foesell'); }
      else await act('move', a.legal[rnd(a.legal.length)].m.join(' '));
    }
  }
  if (page.answer.phase !== 'over') throw Error('not finished');
  console.log(`ok: ${steps} steps, ${page.answer.state.p.map(p => p.points).join(' : ')} in ${page.answer.state.gen - 1} generations, ${picks} draft picks`);
  if (number % 4 > 1 !== picks > 0) throw Error('draft setting ignored');
}
(async () => { await page.main(); for (let g = 0; g < +games; ++g) await play(g + +seed); console.log(`slowest answer ${slowest} ms; tiles moved with bonuses ${moved[0]}, without ${moved[1]}; ${notes.size} notes`); if (process.env.NOTES) console.log([...notes].join('\n')); engine.kill(); process.exit(0); })()
  .catch(e => { console.log('FAILED', e.message.slice(0, 200), '\n...', asked.slice(-300)); process.exit(1); });
