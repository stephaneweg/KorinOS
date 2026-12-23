// previews.js : l'image de chaque modele de site, montree par « Nouveau site » (preview.png, 480 x 300) :
//     node tools/webstudio/previews.js [MODELE...]
// Chaque modele est rempli (nom, annee, sa premiere palette), servi, et photographie dans Chromium.
const fs = require ('fs'), path = require ('path'), http = require ('http'), os = require ('os');
const { chromium } = require ('playwright');
const T = path.join (__dirname, '../../src/apps/webstudio/data/templates');
const NAMES = { travel: 'Escapades', chalkboard: 'La Table', darkroom: 'Lumière', watercolor: 'Lou et Sam', gazette: 'Valmont', studio: 'Atelier Nord', software: 'Orbe', maker: 'Copeaux', project: 'Orbe', stage: 'Vesper', resume: 'Camille Roy', docs: 'Orbe' };
const TYPES = { '.html': 'text/html', '.css': 'text/css', '.js': 'text/javascript', '.svg': 'image/svg+xml', '.png': 'image/png', '.jpg': 'image/jpeg', '.woff2': 'font/woff2', '.ttf': 'font/ttf', '.webp': 'image/webp' };
(async () => {
	const ids = process.argv.length > 2 ? process.argv.slice (2) : fs.readdirSync (T).filter (d => fs.existsSync (path.join (T, d, 'template.ini')));
	const browser = await chromium.launch ();
	await Promise.all (ids.map (async id => {
		const dir = path.join (T, id), pal = /^palette\s*=\s*([\w-]+)/m.exec (fs.readFileSync (path.join (dir, 'template.ini'), 'utf8'));
		const site = NAMES[id] || id;
		const srv = http.createServer ((q, r) => {
			let p = decodeURIComponent (new URL (q.url, 'http://x').pathname);
			if (p.endsWith ('/')) p += 'index.html';
			let f = path.join (dir, path.normalize (p));
			if (p === '/css/palette.css' && pal) f = path.join (dir, 'palettes', pal[1] + '.css');
			if (!f.startsWith (dir) || !fs.existsSync (f)) { r.writeHead (404); r.end (); return; }
			let b = fs.readFileSync (f), t = TYPES[path.extname (f)] || 'application/octet-stream';
			if (/text|svg/.test (t)) b = b.toString ('utf8').replaceAll ('{{SITE}}', site).replaceAll ('{{YEAR}}', '2026').replaceAll ('{{INITIAL}}', site[0]);
			r.writeHead (200, { 'content-type': t + (/text/.test (t) ? '; charset=utf-8' : '') });
			r.end (b);
		}).listen (0, '127.0.0.1');
		await new Promise (k => srv.once ('listening', k));
		const page = await browser.newPage ({ viewport: { width: 1280, height: 800 }, deviceScaleFactor: 0.375, reducedMotion: 'reduce' });
		await page.goto ('http://127.0.0.1:' + srv.address ().port + '/', { waitUntil: 'networkidle' });
		await page.waitForTimeout (1200);
		await page.screenshot ({ path: path.join (dir, 'preview.png') });
		srv.close ();
	}));
	await browser.close ();
	for (const id of ids) console.log (id, fs.statSync (path.join (T, id, 'preview.png')).size);
	process.exit (0);
}) ();
