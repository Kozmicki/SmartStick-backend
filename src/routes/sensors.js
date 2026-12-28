const express = require('express');
const SensorReading = require('../models/sensor-reading');
const { requireAuth, requireRole } = require('../middleware/auth');
const { canReadPerson } = require('../services/person-access');
const { pageNumber, validId } = require('../utils/inputs');

const router = express.Router();

router.get('/', requireAuth, requireRole('user'), async (req, res) => {
  const { personId } = req.query;
  const page = pageNumber(req.query.page);
  if (!validId(personId) || !page) {
    return res.status(400).json({ poruka: 'Unesite valjan identifikator osobe i broj stranice.' });
  }
  const [personAllowed, sensorAllowed] = await Promise.all([
    canReadPerson(req.user, personId, 'person:read'),
    canReadPerson(req.user, personId, 'sensor:read')
  ]);
  if (!personAllowed || !sensorAllowed) {
    return res.status(404).json({ poruka: 'Senzorski podaci nisu dostupni ili nemate ovlast za pregled.' });
  }
  const readings = await SensorReading.find({ personId })
    .select('-deviceId').sort({ timestamp: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ readings: readings.slice(0, 50), page, hasMore: readings.length > 50 });
});

module.exports = router;
