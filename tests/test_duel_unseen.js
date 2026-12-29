// What the page asks about the unseen parts of another player's turn (web/duel.js, src/duel_advisor.hpp), three players:
// node tests/test_duel_unseen.js NET
const {spawnSync} = require('child_process'), path = require('path'), assert = require('assert'), root = path.join(__dirname, '..');
const run = q => JSON.parse(spawnSync(path.join(root, 'build/table'), ['advise', '--weights', process.argv[2], '--limit', '100'], {input: q + '\n', encoding: 'utf8', maxBuffer: 1e9}).stdout);
const info = run('cards'), id = n => { const k = info.cards.indexOf(n); assert(k >= 0, n); return k; }, els = {};
global.document = {getElementById: i => els[i] ??= {innerHTML: '', focus() {}}, addEventListener() {}};
const full = {...info, cards: info.cards.map(n => ({name: n, cost: 0, type: '', tags: [], text: ''})), corps: info.corps.map(n => ({name: n, text: ''}))};
let saved;
global.localStorage = {getItem: k => k === 'mars-duel-advisor' ? JSON.stringify(saved) : null, setItem() {}};
global.fetch = async (u, o) => ({json: async () => u === '/cards' ? full : run(o.body)});
// We are third; the first opponent to move is player 1 (Interplanetary Cinematics, 20 steel).
const ten = ['Birds', 'Fish', 'Algae', 'Moss', 'Lichen', 'Trees', 'Bushes', 'Heather', 'Grass', 'Farming'].map(id).join(' ');
const start = ['game 1 1 0 3', 'mine 0 9 ' + ten, 'begin 0', 'foe 3 99 1', 'foe 5 99 2'];
const page = require(path.join(root, 'web/duel.js')), at = () => page.answer.state.p;
async function open(...more) { saved = {steps: [...start, ...more].map(e => [e])}; if (page.info) { page.load(saved); await page.reload(); } else await page.main(); }
const known = (...more) => open('hands 5 5', 'synced', ...more);
// The first opponent ends the turn, the second passes: only then, at our turn, something is asked.
async function toUs() {
  for (const m of ['1 0 0 255 255', '0 0 0 255 255']) { assert(!page.answer.ask && !page.answer.unsure && !/data-do="sync"/.test(els.right.innerHTML), 'asked between turns'); await page.actions.move(m); assert.strictEqual(page.error, ''); }
  assert.strictEqual(page.answer.state.turn, 0);
}
(async () => {
  await open(`table 1 ${id('Aquifer Pumping')}`, `table 1 ${id('Predators')}`, `table 1 ${id('Business Network')}`, `table 0 ${id('Birds')}`, `count ${id('Birds')} 2`, `table 2 ${id('Fish')}`, `count ${id('Fish')} 3`);
  const legal = n => page.answer.legal.find(m => m.name.startsWith('use ' + n)).m.join(' '), money = at()[1].stock[0], steel = at()[1].stock[1];
  // Metal: 8 M€ to pay, 4 steel by default; one steel left more means 2 M€ paid.
  await page.actions.move(legal('Aquifer Pumping'));
  const sea = page.answer.legal.find(m => page.info.board[m.m[1]][4] === '').m.join(' ');
  await page.actions.move(sea); assert(!page.answer.unsure, 'asked before the turn is over');
  // Predators: both cards are possible, Birds of ours and Fish of player 2; asked at our turn, with the hands.
  assert.strictEqual((els.right.innerHTML.match(/use Predators/g) || []).length, 1);
  await page.actions.move(legal('Predators'));
  assert(!page.answer.unsure, 'asked between turns'); await page.actions.move('0 0 0 255 255');
  assert.deepStrictEqual([page.answer.phase, page.answer.unsure.length], ['hands', 2]);
  // One block a player: each is named once, with all its rows together.
  const blocks = els.right.innerHTML.split('<h2>').slice(2).map(b => [...b.matchAll(/data-sync="(\d) /g)].map(m => m[1]));
  assert(blocks.length >= 2 && blocks.every(b => b.length && new Set(b).size === 1) && new Set(blocks.map(b => b[0])).size === blocks.length && blocks[0].length >= 2, JSON.stringify(blocks));
  const key = f => { const k = page.answer.ask.findIndex(a => a.f === f); assert(k >= 0, f + ' ' + JSON.stringify(page.answer.ask)); return `${page.answer.ask[k].q} ${f}`; };
  const fish = 'on ' + id('Fish'), birds = 'on ' + id('Birds'), robbed = page.answer.ask[0];
  assert(page.answer.ask.length === 1 && [fish, birds].includes(robbed.f) && /Resources on/.test(els.right.innerHTML) && /Steel now/.test(els.right.innerHTML) && !/Titanium now|Heat now/.test(els.right.innerHTML), JSON.stringify(page.answer.ask));
  page.form.sync = {'1 1': String(steel - 3), [`${robbed.q} ${robbed.f}`]: '2'};  // Fish had 3, Birds 2: 2 now means Fish were robbed
  Object.assign(page.form.sync, {'1 hand': '4', '2 hand': '6'}); await page.actions.sync(); assert.strictEqual(page.error, '');
  assert.deepStrictEqual([page.answer.phase, at()[1].stock[1], at()[2].on.Fish, at()[0].on.Birds, at()[1].on.Predators], ['act', steel - 3, 2, 2, 1]);
  assert.deepStrictEqual([at()[1].hand.length, at()[2].hand.length, at()[1].stock[0]], [4, 6, money - 2 - 12]);
  // Business Network of player 1: nothing is asked then; at our turn the hand tells that a card was bought.
  
  await page.actions.move('0 0 0 255 255'); await page.actions.move(legal('Business Network'));
  assert.deepStrictEqual([page.answer.phase, page.answer.left, page.answer.owed[1]], ['act', 1, 1]);
  await page.actions.undo(); await page.actions.move(legal('Business Network'));
  assert.strictEqual(at()[1].hand.length, 5);
  // Cards whose number kept is fixed: nothing to ask, then or later.
  for (const n of ['Invention Contest', 'Business Contacts']) {
    await open('set 1 stock0 60', 'set 1 hand 5', 'hands 5 5', 'synced', 'set 1 hand 5'); const h = at()[1].hand.length;
    await page.actions.pick(n); assert.strictEqual(page.error, '');
    assert.deepStrictEqual([n, page.answer.phase, page.answer.left, !!page.answer.unsure, at()[1].hand.length], [n, 'act', 1, false, h - 1 + (n === 'Invention Contest' ? 1 : 2)]);
  }
  // Cards with several ways: one button, afterwards the number that tells.
  const bacteria = id('Nitrite Reducing Bacteria'), way = async (n, how) => {
    assert.strictEqual((els.right.innerHTML.match(new RegExp('use ' + n, 'g')) || []).length, 1, n);
    const m = els.right.innerHTML.match(new RegExp('data-x="([^"]*)"[^>]*>(?:(?!</button>).)*use ' + n))[1]; await page.actions.move(m); await toUs();
    const [f, now] = how; assert(page.answer.ask.length === 1 && page.answer.ask[0].f === f, n + JSON.stringify(page.answer.ask));
    page.form.sync = {[`1 ${f}`]: String(now)};
    await page.actions.sync(); assert.deepStrictEqual([page.error, !!page.answer.unsure], ['', false]);
  };
  await known(`table 1 ${bacteria}`, `count ${bacteria} 4`); let tr = at()[1].tr; await way('Nitrite Reducing Bacteria', ['on ' + bacteria, 5]);
  assert.deepStrictEqual([at()[1].on['Nitrite Reducing Bacteria'], at()[1].tr], [5, tr]);
  await known(`table 1 ${bacteria}`, `count ${bacteria} 4`); await way('Nitrite Reducing Bacteria', ['on ' + bacteria, 1]);
  assert.deepStrictEqual([at()[1].on['Nitrite Reducing Bacteria'], at()[1].tr], [1, tr + 1]);
  await known(`table 1 ${id('Power Infrastructure')}`, 'set 1 stock4 5', 'set 1 stock0 10'); await way('Power Infrastructure', ['stock4', 3]);
  assert.deepStrictEqual([at()[1].stock[4], at()[1].stock[0]], [3, 12]);
  await known(`table 1 ${id('Electro Catapult')}`, 'set 1 stock3 2', 'set 1 stock0 10'); await way('Electro Catapult', ['stock3', 2]);
  assert.deepStrictEqual([at()[1].stock[0], at()[1].stock[1], at()[1].stock[3]], [17, 19, 2]);
  // Before 0 degrees one way of GHG Producing Bacteria places an ocean: both ways are offered at once.
  await open(`table 1 ${id('GHG Producing Bacteria')}`, `count ${id('GHG Producing Bacteria')} 4`, 'set 0 temp 14');
  assert.strictEqual((els.right.innerHTML.match(/use GHG/g) || []).length, 2);
  // Insulation: one click, the amount afterwards.
  await known('set 1 prod5 4');
  await page.actions.pick('Insulation'); assert.strictEqual(page.error, ''); const prod = at()[1].prod[0] + at()[1].prod[5];
  await toUs();
  assert(page.answer.ask.length === 1 && /Heat production now/.test(els.right.innerHTML)); page.form.sync = {[key('prod5')]: '1'};
  await page.actions.sync(); assert.strictEqual(page.error, '');
  assert.deepStrictEqual([at()[1].prod[5], at()[1].prod[0] + at()[1].prod[5]], [1, prod]);
  // Robotic Workforce: one click, and the production now tells which card was copied. Sabotage: the stock of the one hit.
  const own = [`table 1 ${id('Strip Mine')}`, `table 1 ${id('Mine')}`, `table 1 ${id('Titanium Mine')}`, 'set 1 stock0 60', 'set 1 prod4 4'];
  for (const [n, want] of [['Strip Mine', [2, 1, 2]], ['Mine', [1, 0, 4]], ['Titanium Mine', [0, 1, 4]]]) {
    await known(...own); const was = at()[1].prod; await page.actions.pick('Robotic Workforce'); assert.strictEqual(page.error, ''); await toUs();
    assert(page.answer.ask.every(a => a.q === 1 && a.f.startsWith('prod')) && /production now/.test(els.right.innerHTML), JSON.stringify(page.answer.ask));
    const now = [was[0], was[1] + want[0], was[2] + want[1], was[3], want[2], was[5]];
    page.form.sync = Object.fromEntries(page.answer.ask.map(a => [`1 ${a.f}`, String(now[+a.f[4]])])); await page.actions.sync();
    assert.deepStrictEqual([n, page.error, at()[1].prod], [n, '', now]);
  }
  await known('set 1 stock0 60', 'set 2 stock1 9', 'set 2 stock2 9', 'set 2 stock0 30'); await page.actions.pick('Sabotage'); assert.strictEqual(page.error, ''); await toUs();
  { const real = {stock0: 30, stock1: 5, stock2: 9}; assert(page.answer.ask.every(a => a.q === 2 && a.f in real), JSON.stringify(page.answer.ask));
    page.form.sync = Object.fromEntries(page.answer.ask.map(a => [`2 ${a.f}`, String(real[a.f])])); await page.actions.sync(); assert.deepStrictEqual([page.error, at()[2].stock.slice(0, 3)], ['', [30, 5, 9]]); }
  // Helion paid for cards with heat: asked with the hands, only for Helion.
  const helion = info.corps.indexOf('Helion'); start[3] = `foe ${helion} 99 1`;
  await open('set 1 stock5 9', 'move 0 0 0 255 255', 'move 0 0 0 255 255');
  assert.deepStrictEqual([page.answer.phase, page.answer.warm], ['hands', [1]]); assert.strictEqual((els.right.innerHTML.match(/Heat now/g) || []).length, 1);
  const cash = at()[1].stock[0]; page.form.sync = {'1 hand': '4', '2 hand': '3', '1 5': '3'};
  await page.actions.sync(); assert.strictEqual(page.error, '');
  assert.deepStrictEqual([at()[1].stock[5], at()[1].stock[0]], [3, cash - 12 + 6]);
  start[3] = 'foe 3 99 1';
  // Two players place an ocean each: the M€ of one tell which is whose. Space 3 lies beside the ocean on 4, 1 and 10 do not.
  const pumps = [`table 1 ${id('Aquifer Pumping')}`, 'set 1 stock1 0', 'set 2 stock0 60', 'set 1 stock0 60'], board = page.info.board;
  const wet = board.map((b, k) => k).filter(k => board[k][2]), near = (a, b) => Math.abs(board[a][0] - board[b][0]) + Math.abs(board[a][1] - board[b][1]);
  await open(...pumps);
  let found = 0;
  for (const one of wet) for (const two of wet) {
    if (found > 1 || one === two || /C/.test(board[one][4] + board[two][4])) continue;
    const beside = (a, b) => { const [u, v] = board[a][0] <= board[b][0] ? [board[a], board[b]] : [board[b], board[a]], dx = v[1] - u[1]; return u[0] === v[0] ? Math.abs(dx) === 1 : v[0] === u[0] + 1 && (u[0] < 4 ? dx === 0 || dx === -1 : dx === 0 || dx === 1); };
    const third = wet.find(k => k !== one && k !== two && !/C/.test(board[k][4]) && beside(k, one) && !beside(k, two)); if (third === undefined) continue;
    ++found;
    await open(...pumps, `tile ${third} 1 0`, 'move 2 2 0 255 255', `move 11 ${one} 0 255 255`, 'move 1 0 0 255 255', 'move 2 2 0 255 255', `move 11 ${two} 0 255 255`, 'move 1 0 0 255 255', 'hands 0 0', 'synced');
    assert.strictEqual(page.error, '');
    if (page.answer.phase !== 'oceans') throw Error('oceans not asked: ' + page.answer.phase);
    assert(page.answer.ask.length === 1 && page.answer.ways.length === 2 && /who placed which/.test(els.right.innerHTML));
    const [{q, f}] = page.answer.ask, [as, swapped] = page.answer.ways.map(w => w.have[0]); assert(f === 'stock0' && as !== swapped);
    page.form.sync = {[`${q} stock0`]: String(swapped)}; await page.actions.oceans(); assert.strictEqual(page.error, '');
    assert.deepStrictEqual([page.answer.phase, at()[q].stock[0]], ['act', swapped]);
  }
  assert(found, 'no spaces to test with');
  // We have passed: player 1 pumps with steel, all pass, production, asked before our research; then player 1 pumps again before our turn.
  // We start this game, so that player 1 starts the next generation.
  start[0] = 'game 1 0 0 3';
  await open(`table 1 ${id('Aquifer Pumping')}`, 'set 1 prod1 3', 'set 1 stock0 40', 'set 2 passed 1', 'hands 0 0', 'synced');
  const pump = async () => { await page.actions.move(legal('Aquifer Pumping')); await page.actions.move(page.answer.legal.find(m => !/[^p]/i.test(page.info.board[m.m[1]][4])).m.join(' ')); };
  assert.deepStrictEqual([page.error, page.answer.state.turn], ['', 0]);
  await page.actions.move('0 0 0 255 255'); assert.strictEqual(page.answer.state.turn, 1);
  await pump(); await page.actions.move('1 0 0 255 255'); assert(!page.answer.unsure, 'asked though we have passed');
  await page.actions.move('0 0 0 255 255'); assert.strictEqual(page.answer.phase, 'offer');
  // Before our research, with production in the numbers expected.
  assert.strictEqual(at()[1].stock[1], 20 - 4 + 3); assert.strictEqual(page.answer.unsure.length, 1);
  assert(/Steel now/.test(els.right.innerHTML) && !/four cards/.test(els.right.innerHTML));
  page.form.sync = {'1 1': '21'}; const cash2 = at()[1].stock[0]; await page.actions.sync(); assert.strictEqual(page.error, '');
  assert.deepStrictEqual([at()[1].stock[1], cash2 - at()[1].stock[0], !!page.answer.unsure], [21, 4, false]); assert(/four cards/.test(els.right.innerHTML));
  page.form.picked = ['Mangrove', 'Ants', 'Tardigrades', 'Decomposers']; await page.actions.offer();
  page.form.take = new Set(); await page.actions.take(); assert.strictEqual(page.answer.phase, 'act');
  while (page.answer.state.turn !== 1) await page.actions.move('0 0 0 255 255');
  await pump(); await toUs();
  assert.strictEqual(page.answer.unsure.length, 1); assert.strictEqual(at()[1].stock[1], 17);
  page.form.sync = {'1 1': '20', '1 hand': '0', '2 hand': '0'};
  const rich = at()[1].stock[0]; await page.actions.sync(); assert.strictEqual(page.error, '');
  assert.deepStrictEqual([at()[1].stock[1], rich - at()[1].stock[0]], [20, 6]);
  // A game saved when each turn was asked about: what was answered then is not asked again.
  start[0] = 'game 1 1 0 3';
  await known(`table 1 ${id('Electro Catapult')}`, 'set 1 stock3 2', `move 10 ${id('Electro Catapult')} 0 255 255`, 'move 1 0 0 255 255', 'synced', 'move 0 0 0 255 255');
  assert.deepStrictEqual([page.error, page.answer.phase, !!page.answer.ask], ['', 'act', false]);
  console.log('ok');
})().catch(e => { console.log('FAILED', page.error, e.message.slice(0, 400), e.stack.split('\n').find(l => l.includes('test_duel_unseen'))); process.exit(1); });
