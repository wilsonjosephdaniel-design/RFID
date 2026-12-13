const { chromium } = require('playwright'); const path = require('path');
(async () => { const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 1700, height: 1100 }, deviceScaleFactor: 2 });
  await p.goto('file://' + path.resolve(__dirname, 'r700_trigger.svg')); await p.screenshot({ path: path.resolve(__dirname, 'r700_trigger.png') });
  await p.pdf({ path: path.resolve(__dirname, 'r700_trigger.pdf'), width: '17in', height: '11in', printBackground: true, pageRanges: '1' }); await b.close(); })();
