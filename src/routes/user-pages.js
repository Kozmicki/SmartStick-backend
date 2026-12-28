const express = require('express');
const path = require('node:path');
const fs = require('node:fs/promises');
const { requireUserPage } = require('../middleware/auth');

const router = express.Router();
const publicDir = path.join(__dirname, '../public/user');
const leafletDir = path.join(path.dirname(require.resolve('leaflet/package.json')), 'dist');
const maplibreDir = path.join(path.dirname(require.resolve('maplibre-gl/package.json')), 'dist');
const maplibreLeaflet = require.resolve('@maplibre/maplibre-gl-leaflet');
const socketClient = path.join(path.dirname(require.resolve('socket.io')), '../client-dist/socket.io.js');

function tilesDirectory() {
  return path.resolve(process.env.OSM_TILES_DIR || 'tiles');
}

function validTile(z, x, tile, extension, maxZoom) {
  const match = new RegExp(`^(0|[1-9]\\d*)\\.${extension}$`).exec(tile);
  return /^(0|[1-9]\d*)$/.test(z) && /^(0|[1-9]\d*)$/.test(x) && match &&
    Number(z) <= maxZoom && Number(x) < 2 ** Number(z) && Number(match[1]) < 2 ** Number(z);
}

async function sendContainedFile(rootDirectory, parts, res, next) {
  try {
    const root = await fs.realpath(rootDirectory);
    const target = await fs.realpath(path.join(root, ...parts));
    if (!target.startsWith(`${root}${path.sep}`)) return res.status(404).end();
    return res.sendFile(target, { dotfiles: 'allow', headers: { 'Cache-Control': 'private, no-store' } }, (error) => {
      if (!error) return;
      if (error.status === 404) return res.status(404).end();
      next(error);
    });
  } catch (error) {
    if (error.code === 'ENOENT' || error.code === 'ENOTDIR') return res.status(404).end();
    return next(error);
  }
}

router.get('/prijava', (req, res) => res.set('Cache-Control', 'no-store').sendFile(path.join(publicDir, 'login.html')));
router.get('/assets/user.css', (req, res) => res.sendFile(path.join(publicDir, 'user.css')));
router.get('/assets/login.js', (req, res) => res.sendFile(path.join(publicDir, 'login.js')));
router.get('/', requireUserPage, (req, res) => res.sendFile(path.join(publicDir, 'index.html')));
router.get('/assets/user.js', requireUserPage, (req, res) => res.sendFile(path.join(publicDir, 'user.js')));
router.get('/assets/socket.io.js', requireUserPage, (req, res) => res.sendFile(socketClient));
router.use('/leaflet', requireUserPage, express.static(leafletDir, { index: false, fallthrough: false }));
router.get('/maplibre/:asset', requireUserPage, (req, res) => {
  const assets = {
    'maplibre-gl.css': path.join(maplibreDir, 'maplibre-gl.css'),
    'maplibre-gl-csp.js': path.join(maplibreDir, 'maplibre-gl-csp.js'),
    'maplibre-gl-csp-worker.js': path.join(maplibreDir, 'maplibre-gl-csp-worker.js'),
    'leaflet-maplibre-gl.js': maplibreLeaflet
  };
  if (!Object.hasOwn(assets, req.params.asset)) return res.status(404).end();
  return res.sendFile(assets[req.params.asset]);
});

router.get('/tiles/:z/:x/:tile', requireUserPage, async (req, res, next) => {
  const { z, x, tile } = req.params;
  if (!validTile(z, x, tile, 'png', 19)) return res.status(404).end();
  return sendContainedFile(tilesDirectory(), [z, x, tile], res, next);
});

router.get('/map-data/style.json', requireUserPage, (req, res, next) => {
  return sendContainedFile(tilesDirectory(), ['ploce-vector', 'style.json'], res, next);
});

router.get('/map-data/sprites/:asset', requireUserPage, (req, res, next) => {
  if (!/^ofm(?:@2x)?\.(?:png|json)$/.test(req.params.asset)) return res.status(404).end();
  return sendContainedFile(tilesDirectory(), ['ploce-vector', 'sprites', req.params.asset], res, next);
});

router.get('/map-data/fonts/:font/:range', requireUserPage, (req, res, next) => {
  if (!['Noto Sans Regular', 'Noto Sans Bold', 'Noto Sans Italic'].includes(req.params.font) ||
      !/^(?:0-255|256-511|8192-8447)\.pbf$/.test(req.params.range)) return res.status(404).end();
  return sendContainedFile(tilesDirectory(), ['ploce-vector', 'fonts', req.params.font, req.params.range], res, next);
});

router.get('/map-data/tiles/:z/:x/:tile', requireUserPage, (req, res, next) => {
  const { z, x, tile } = req.params;
  if (!validTile(z, x, tile, 'pbf', 14)) return res.status(404).end();
  return sendContainedFile(tilesDirectory(), ['ploce-vector', 'tiles', z, x, tile], res, next);
});

module.exports = { userPages: router, tilesDirectory };
