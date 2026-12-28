const { createHash } = require('node:crypto');
const { SystemActivity } = require('../models/system-activity');

async function recordSystemActivity(type, { deviceId, dedupeKey } = {}) {
  try {
    if (dedupeKey) {
      await SystemActivity.updateOne(
        { dedupeKey },
        { $setOnInsert: { type, deviceId, dedupeKey } },
        { upsert: true, runValidators: true, setDefaultsOnInsert: true }
      );
    } else {
      await SystemActivity.create({ type, deviceId });
    }
  } catch (error) {
    if (dedupeKey && error.code === 11000) return;
    console.error(JSON.stringify({ razina: 'pogreška', događaj: 'bilježenje_aktivnosti_nije_uspjelo' }));
  }
}

function alertActivityKey(deviceId, eventId) {
  return createHash('sha256').update(`${deviceId}:${eventId}`).digest('hex');
}

module.exports = { alertActivityKey, recordSystemActivity };
