// Browsers refuse a whole script that declares a name of the window that cannot be redefined, such as `top`.
// node tests/test_page_names.js [FILE..]; one process per file, as each page has its own names.
const fs = require('fs'), path = require('path'), vm = require('vm'), {spawnSync} = require('child_process');
const root = path.join(__dirname, '..'), files = process.argv.slice(2);
if (files.length === 1) {
  for (const n of ['window', 'document', 'location', 'top']) Object.defineProperty(globalThis, n, {value: {}, configurable: false});
  // Names are checked before the first statement runs, and that one stops the script.
  try { vm.runInThisContext('throw "stopped";\n' + fs.readFileSync(files[0], 'utf8')); } catch (e) {
    console.log(e === 'stopped' ? 'ok' : 'FAILED', files[0], e === 'stopped' ? '' : e.message);
    process.exit(e === 'stopped' ? 0 : 1);
  }
}
const list = files.length ? files : ['web/app.js', 'web/duel.js', 'viewer/duel.js', 'viewer/duel_player.js'].map(f => path.join(root, f));
process.exit(Math.max(...list.map(f => spawnSync(process.execPath, [__filename, f], {stdio: 'inherit'}).status)));
