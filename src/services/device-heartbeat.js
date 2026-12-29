const Device = require('../models/device');
const { recordSystemActivity } = require('./system-activity');

async function recordDeviceHeartbeat(device, updates = {}, timestamp = new Date()) {
  const previous = await Device.findOneAndUpdate(
    {
      _id: device._id,
      tokenHash: device.tokenHash,
      isActive: true,
      assignedPersonId: device.assignedPersonId,
      assignmentId: device.assignmentId === undefined ? { $exists: false } : device.assignmentId
    },
    { $set: { status: 'online', lastSeen: timestamp, ...updates } },
    { returnDocument: 'before', runValidators: true }
  );
  if (!previous) return null;
  const wasOffline = previous.status !== 'online';
  previous.set({ status: 'online', lastSeen: timestamp, ...updates });
  if (wasOffline) await recordSystemActivity('device_online', { deviceId: device._id });
  return previous;
}

module.exports = { recordDeviceHeartbeat };
