require('dotenv').config();
const fs = require('node:fs/promises');
const path = require('node:path');

const origin = 'https://tiles.openfreemap.org';
const bounds = [17.39, 43.035, 17.47, 43.08];
const fonts = ['Noto Sans Regular', 'Noto Sans Bold', 'Noto Sans Italic'];
const ranges = ['0-255', '256-511', '8192-8447'];
const limit = 50_000_000;
let downloadedBytes = 0;

async function download(url) {
  const parsed = new URL(url);
  if (parsed.origin !== origin) throw new Error('Kartografski izvor nije dopušten.');
  const response = await fetch(parsed, {
    headers: { 'User-Agent': 'SmartStick-LocalMap/1.0' },
    redirect: 'error',
    signal: AbortSignal.timeout(30_000)
  });
  if (!response.ok) throw new Error(`Preuzimanje kartografskih podataka nije uspjelo (HTTP ${response.status}).`);
  const data = Buffer.from(await response.arrayBuffer());
  downloadedBytes += data.length;
  if (downloadedBytes > limit) throw new Error('Preuzimanje premašuje dopuštenu veličinu.');
  return data;
}

async function save(root, parts, data) {
  const file = path.join(root, ...parts);
  await fs.mkdir(path.dirname(file), { recursive: true });
  await fs.writeFile(file, data);
}

function tileAt(longitude, latitude, zoom) {
  const size = 2 ** zoom;
  const radians = latitude * Math.PI / 180;
  return {
    x: Math.floor((longitude + 180) / 360 * size),
    y: Math.floor((1 - Math.asinh(Math.tan(radians)) / Math.PI) / 2 * size)
  };
}

async function prepare() {
  if (process.env.POTVRDA_PREUZIMANJA !== 'da') {
    throw new Error('Za preuzimanje postavite POTVRDA_PREUZIMANJA=da.');
  }
  const root = path.resolve(process.env.OSM_TILES_DIR || 'tiles');
  const destination = path.join(root, 'ploce-vector');
  await fs.mkdir(root, { recursive: true });
  try {
    await fs.access(destination);
    throw new Error('Lokalna karta Ploča već postoji; postojeći podaci nisu promijenjeni.');
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }

  const temporary = await fs.mkdtemp(path.join(root, '.ploce-preuzimanje-'));
  let published = false;
  try {
    const style = JSON.parse(await download(`${origin}/styles/liberty`));
    const metadata = JSON.parse(await download(`${origin}/planet`));
    const template = metadata.tiles?.[0];
    if (!/^https:\/\/tiles\.openfreemap\.org\/planet\/[a-zA-Z0-9_-]+\/\{z\}\/\{x\}\/\{y\}\.pbf$/.test(template) ||
        metadata.maxzoom !== 14 ||
        !/^https:\/\/tiles\.openfreemap\.org\/sprites\/[a-zA-Z0-9_-]+\/ofm$/.test(style.sprite)) {
      throw new Error('Format javnih kartografskih podataka nije podržan.');
    }
    const usedFonts = style.layers.flatMap((layer) => layer.layout?.['text-font'] || []);
    if (usedFonts.some((font) => !fonts.includes(font))) throw new Error('Kartografski stil koristi nepodržani font.');
    if (Object.keys(style.sources).some((source) => !['openmaptiles', 'ne2_shaded'].includes(source))) {
      throw new Error('Kartografski stil koristi nepodržani izvor.');
    }

    for (const suffix of ['.json', '.png', '@2x.json', '@2x.png']) {
      await save(temporary, ['sprites', `ofm${suffix}`], await download(`${style.sprite}${suffix}`));
    }
    for (const font of fonts) {
      for (const range of ranges) {
        await save(temporary, ['fonts', font, `${range}.pbf`], await download(`${origin}/fonts/${encodeURIComponent(font)}/${range}.pbf`));
      }
    }

    let count = 0;
    for (let zoom = 0; zoom <= 14; zoom++) {
      const southWest = tileAt(bounds[0], bounds[1], zoom);
      const northEast = tileAt(bounds[2], bounds[3], zoom);
      const max = 2 ** zoom - 1;
      for (let x = Math.max(0, southWest.x - 1); x <= Math.min(max, northEast.x + 1); x++) {
        for (let y = Math.max(0, northEast.y - 1); y <= Math.min(max, southWest.y + 1); y++) {
          if (++count > 3000) throw new Error('Preuzimanje premašuje dopušteni broj pločica.');
          const url = template.replace('{z}', zoom).replace('{x}', x).replace('{y}', y);
          await save(temporary, ['tiles', String(zoom), String(x), `${y}.pbf`], await download(url));
        }
      }
      console.log(`Preuzete su pločice za razinu ${zoom}/14.`);
    }

    style.layers = style.layers.filter((layer) => layer.source !== 'ne2_shaded');
    style.sources = {
      openmaptiles: {
        type: 'vector',
        tiles: ['/user/map-data/tiles/{z}/{x}/{y}.pbf'],
        minzoom: 0,
        maxzoom: 14,
        bounds
      }
    };
    style.sprite = '/user/map-data/sprites/ofm';
    style.glyphs = '/user/map-data/fonts/{fontstack}/{range}.pbf';
    await save(temporary, ['style.json'], JSON.stringify(style));
    await fs.rename(temporary, destination);
    published = true;
    console.log(`Lokalna karta Ploča je spremna (${count} pločica).`);
  } finally {
    if (!published) await fs.rm(temporary, { recursive: true, force: true });
  }
}

prepare().catch((error) => {
  console.error(`Priprema lokalne karte nije uspjela: ${error.message}`);
  process.exitCode = 1;
});
