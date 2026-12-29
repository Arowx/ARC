// tests/voice_test.py web: DIR RELAY_URL ROOM PORT. The netarena web build in full Chromium with its fake microphone: permission granted (a player in the room), then refused (offline)
const { chromium } = require('playwright'), http = require('http'), fs = require('fs'), path = require('path');
const [dir, relay, room, port] = process.argv.slice(2), TYPE = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const wait = ms => new Promise(r => setTimeout(r, ms));
(async () => {
  const srv = http.createServer((q, s) => { const f = path.join(dir, path.basename(q.url.split('?')[0])); fs.readFile(f, (e, d) => { s.writeHead(e ? 404 : 200, { 'Content-Type': TYPE[path.extname(f)] || 'text/plain' }); s.end(d); }); }).listen(+port);
  for (const grant of [true, false]) {
    const args = ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--use-fake-device-for-media-stream', grant ? '--use-fake-ui-for-media-stream' : '--deny-permission-prompts'];
    const b = await chromium.launch({ args, channel: 'chromium' }), c = await b.newContext({ permissions: grant ? ['microphone'] : [], viewport: { width: 640, height: 480 } }), p = await c.newPage(); let dump = null;
    p.on('console', m => { const t = m.text(), k = t.match(/ARC dump (\{.*\})/); if (k) dump = JSON.parse(k[1]); else if (/ARC error|PAGEERROR/.test(t)) console.log('log ' + t.slice(0, 200)); });
    const cmd = grant ? `net join_online ${room}; net wait started 60; bot 2` : '';
    await p.goto(`http://localhost:${port}/netarena.html?args=` + ['--net-name', 'web', '--net-relay', relay, '--set', 'netarena.players=16', ...(cmd ? ['--cmd', cmd] : [])].map(encodeURIComponent).join('&'));
    await wait(5000); await p.mouse.click(200, 200);
    const say = s => p.evaluate(s => Module.arcCommand(s), s);
    await say('net voice open'); await wait(1000); if (grant) await say('net voice 1'); if (grant) { await say('dump'); await wait(300); console.log('early ' + JSON.stringify(dump.net.voice.players)); } await wait(grant ? 4000 : 500); if (grant) console.log('fps ' + await p.evaluate(() => new Promise(r => { let n = 0, t = performance.now(); const f = () => { n++; const d = performance.now() - t; d > 1500 ? r((n * 1000 / d).toFixed(1)) : requestAnimationFrame(f); }; requestAnimationFrame(f); }))); await say('dump'); await wait(500);
    console.log((grant ? 'granted ' : 'refused ') + JSON.stringify(dump && dump.net ? dump.net.voice || {} : {})); await b.close();
  }
  srv.close(); process.exit(0);
})();
