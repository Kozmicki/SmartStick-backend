const express = require('express');
const { createHash, randomBytes } = require('node:crypto');
const mongoose = require('mongoose');
const Device = require('../models/device');
const Person = require('../models/person');
const { requireAuth, requireRole } = require('../middleware/auth');
const { canReadPerson, permittedPersonIds } = require('../services/person-access');
const { pageNumber, validId, validText } = require('../utils/inputs');

const router = express.Router();
router.use(requireAuth);
const deviceConfigurationFields = new Set([
  'telemetryIntervalSeconds', 'gpsIntervalSeconds', 'sensorIntervalSeconds'
]);

function validDeviceConfiguration(body, current) {
  if (!body || typeof body !== 'object' || Array.isArray(body) || !Object.keys(body).length ||
      Object.keys(body).some((key) => !deviceConfigurationFields.has(key))) return false;
  for (const [key, value] of Object.entries(body)) {
    const max = key === 'telemetryIntervalSeconds' ? 90 : 3600;
    if (!Number.isInteger(value) || value < 15 || value > max) return false;
  }
  const next = { ...current.toObject(), ...body };
  return next.gpsIntervalSeconds >= next.telemetryIntervalSeconds &&
    next.sensorIntervalSeconds >= next.telemetryIntervalSeconds;
}

function newDeviceToken() {
  const token = randomBytes(32).toString('base64url');
  return { token, tokenHash: createHash('sha256').update(token).digest('hex') };
}

router.get('/', async (req, res) => {
  const page = pageNumber(req.query.page);
  if (!page) return res.status(400).json({ poruka: 'Broj stranice mora biti od 1 do 9999.' });
  if (req.query.personId !== undefined && !validId(req.query.personId)) {
    return res.status(400).json({ poruka: 'Identifikator osobe nije valjan.' });
  }
  let filter = {};
  if (req.user.role !== 'admin') {
    const ids = await permittedPersonIds(req.user._id, 'device:read');
    const activePersonIds = await Person.distinct('_id', { _id: { $in: ids }, isActive: true });
    filter = { assignedPersonId: { $in: activePersonIds }, isActive: true };
  }
  if (req.query.personId) {
    filter = { $and: [filter, { assignedPersonId: req.query.personId }] };
  }
  const devices = await Device.find(filter).sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ devices: devices.slice(0, 50), page, hasMore: devices.length > 50 });
});

router.get('/:id', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator uređaja nije valjan.' });
  const device = await Device.findById(req.params.id);
  if (!device || (req.user.role !== 'admin' && (
    !device.isActive || !device.assignedPersonId ||
    !await canReadPerson(req.user, device.assignedPersonId, 'device:read')
  ))) {
    return res.status(404).json({ poruka: 'Uređaj nije pronađen.' });
  }
  res.json({ device });
});

router.post('/', requireRole('admin'), async (req, res) => {
  const { deviceId, serialNumber, firmwareVersion } = req.body || {};
  if (!validText(deviceId) || !validText(serialNumber) ||
      (firmwareVersion !== undefined && !validText(firmwareVersion))) {
    return res.status(400).json({ poruka: 'Unesite valjane podatke uređaja.' });
  }
  const { token, tokenHash } = newDeviceToken();
  const device = await Device.create({ deviceId, serialNumber, firmwareVersion, tokenHash });
  const result = device.toObject();
  delete result.tokenHash;
  res.status(201).json({ device: result, token });
});

router.patch('/:id', requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator uređaja nije valjan.' });
  const body = req.body;
  if (!body || typeof body !== 'object' || Array.isArray(body) || !Object.keys(body).length ||
      Object.keys(body).some((key) => !['deviceId', 'serialNumber', 'firmwareVersion', 'isActive'].includes(key)) ||
      (body.deviceId !== undefined && !validText(body.deviceId)) ||
      (body.serialNumber !== undefined && !validText(body.serialNumber)) ||
      (body.firmwareVersion !== undefined && body.firmwareVersion !== null && !validText(body.firmwareVersion)) ||
      (body.isActive !== undefined && typeof body.isActive !== 'boolean')) {
    return res.status(400).json({ poruka: 'Unesite valjane podatke uređaja.' });
  }
  const updates = { ...body };
  const clearFirmware = updates.firmwareVersion === null;
  if (clearFirmware) delete updates.firmwareVersion;
  const update = clearFirmware ? { $set: updates, $unset: { firmwareVersion: 1 } } : { $set: updates };
  const device = await Device.findByIdAndUpdate(req.params.id, update, { returnDocument: 'after', runValidators: true });
  if (!device) return res.status(404).json({ poruka: 'Uređaj nije pronađen.' });
  res.json({ device });
});

router.patch('/:id/config', requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator uređaja nije valjan.' });
  const device = await Device.findById(req.params.id);
  if (!device) return res.status(404).json({ poruka: 'Uređaj nije pronađen.' });
  if (!validDeviceConfiguration(req.body, device.configuration)) {
    return res.status(400).json({ poruka: 'Intervali konfiguracije moraju biti cijeli brojevi u dopuštenom rasponu.' });
  }
  device.configuration.set(req.body);
  await device.save();
  res.set('Cache-Control', 'no-store').json({ configuration: device.configuration });
});

router.put('/:id/person', requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator uređaja nije valjan.' });
  const personId = req.body?.personId;
  if (personId !== null && !validId(personId)) {
    return res.status(400).json({ poruka: 'Odaberite valjanu osobu ili pošaljite null za odspajanje.' });
  }
  if (personId !== null && !await Person.exists({ _id: personId, isActive: true })) {
    return res.status(404).json({ poruka: 'Aktivna osoba nije pronađena.' });
  }
  const current = await Device.findOne({ _id: req.params.id, isActive: true });
  if (!current) return res.status(404).json({ poruka: 'Aktivni uređaj nije pronađen.' });
  const samePerson = personId !== null && String(current.assignedPersonId) === personId.toLowerCase();
  const update = personId === null
    ? { $unset: { assignedPersonId: 1, assignmentId: 1 } }
    : { $set: {
      assignedPersonId: personId,
      assignmentId: samePerson && current.assignmentId ? current.assignmentId : new mongoose.Types.ObjectId()
    } };
  const device = await Device.findOneAndUpdate({
    _id: current._id,
    isActive: true,
    assignedPersonId: current.assignedPersonId === undefined ? { $exists: false } : current.assignedPersonId,
    assignmentId: current.assignmentId === undefined ? { $exists: false } : current.assignmentId
  }, update, { returnDocument: 'after', runValidators: true });
  if (!device) return res.status(409).json({ poruka: 'Dodjela uređaja se promijenila; pokušajte ponovno.' });
  res.json({ device });
});

router.post('/:id/rotate-token', requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator uređaja nije valjan.' });
  const { token, tokenHash } = newDeviceToken();
  const device = await Device.findByIdAndUpdate(req.params.id, { tokenHash }, { returnDocument: 'after', runValidators: true });
  if (!device) return res.status(404).json({ poruka: 'Uređaj nije pronađen.' });
  res.json({ device, token });
});

module.exports = router;
