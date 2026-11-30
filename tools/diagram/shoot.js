// shoot.js -- the drawings of the bench's .diagram.svg files, in PNG (Chromium, as Jet or a browser shows them).
//   node tools/diagram/shoot.js build/diagram
const { chromium } = require ('playwright');
const fs = require ('fs'), path = require ('path');
(async () => {
	const dir = process.argv[2] || '.';
	const browser = await chromium.launch ();
	const page = await browser.newPage ({ deviceScaleFactor: 1 });
	for (const f of fs.readdirSync (dir).filter (f => f.endsWith ('.diagram.svg'))) {
		const svg = fs.readFileSync (path.join (dir, f), 'utf8');
		const m = svg.match (/width="([\d.]+)" height="([\d.]+)"/);
		await page.setViewportSize ({ width: Math.ceil (+m[1]), height: Math.ceil (+m[2]) });
		await page.setContent ('<html><body style="margin:0;background:#fff">' + svg.replace (/^<\?xml[^>]*>/, '') + '</body></html>');
		await page.screenshot ({ path: path.join (dir, f.replace ('.diagram.svg', '.png')) });
	}
	await browser.close ();
}) ();
