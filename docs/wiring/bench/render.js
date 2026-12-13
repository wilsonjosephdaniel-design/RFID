const { chromium } = require('playwright'); const path = require('path');
(async () => { const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1700, height: 1100 }, deviceScaleFactor: 2 });
  await p.goto('file://' + path.resolve(__dirname, 'bench_wiring.svg')); await p.screenshot({ path: path.resolve(__dirname, 'bench_wiring.png') });
  await p.pdf({ path: path.resolve(__dirname, 'bench_wiring.pdf'), width: '17in', height: '11in', printBackground: true, pageRanges: '1' }); await b.close(); })();
