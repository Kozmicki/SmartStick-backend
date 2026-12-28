const { createHash } = require('node:crypto');
const Device = require('../models/device');
const Person = require('../models/person');

async function requireDeviceAuth(req, res, next) {
  const authorization = req.get('Authorization');
  const bearer = authorization && /^Bearer ([A-Za-z0-9_-]{43})$/.exec(authorization);
  if (!bearer) return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });

  const tokenHash = createHash('sha256').update(bearer[1]).digest('hex');
  const device = await Device.findOne({ tokenHash, isActive: true }).select('+tokenHash');
  if (!device || !device.assignedPersonId ||
      !await Person.exists({ _id: device.assignedPersonId, isActive: true })) {
    return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });
  }

  req.device = device;
  next();
}

module.exports = { requireDeviceAuth };
