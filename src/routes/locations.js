const express = require('express');
const Location = require('../models/location');
const { requireAuth } = require('../middleware/auth');
const { canReadPerson } = require('../services/person-access');
const { pageNumber, validId } = require('../utils/inputs');

const router = express.Router();
router.get('/', requireAuth, async (req, res) => {
  const { personId } = req.query;
  const page = pageNumber(req.query.page);
  if (!validId(personId) || !page) {
    return res.status(400).json({ poruka: 'Unesite valjan identifikator osobe i broj stranice.' });
  }
  const [personAllowed, locationAllowed] = await Promise.all([
    canReadPerson(req.user, personId, 'person:read'),
    canReadPerson(req.user, personId, 'location:read')
  ]);
  if (!personAllowed || !locationAllowed) {
    return res.status(404).json({ poruka: 'Lokacija nije dostupna ili nemate ovlast za pregled.' });
  }
  const locations = await Location.find({ personId }).select('-deviceId').sort({ timestamp: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ locations: locations.slice(0, 50), page, hasMore: locations.length > 50 });
});

module.exports = router;
