const express = require('express');
const fs = require('node:fs/promises');
const path = require('node:path');
const { requireAuth, requireRole } = require('../middleware/auth');
const { tilesDirectory } = require('./user-pages');

const router = express.Router();
router.get('/config', requireAuth, requireRole('user'), async (req, res, next) => {
  try {
    const info = await fs.stat(tilesDirectory());
    if (!info.isDirectory()) return res.status(503).json({ poruka: 'Direktorij pločica karte nije valjan.' });
    let vectorAvailable = false;
    try {
      vectorAvailable = (await fs.stat(path.join(tilesDirectory(), 'ploce-vector', 'style.json'))).isFile();
    } catch (error) {
      if (error.code !== 'ENOENT' && error.code !== 'ENOTDIR') throw error;
    }
    return res.json({ tilesAvailable: true, vectorAvailable });
  } catch (error) {
    if (error.code === 'ENOENT') return res.json({ tilesAvailable: false, vectorAvailable: false });
    return next(error);
  }
});

module.exports = router;
