const mongoose = require('mongoose');

const RETENTION_SECONDS = 7 * 24 * 60 * 60;
const ACTIVITY_TYPES = [
  'sos', 'fall', 'device_online', 'device_offline',
  'user_created', 'user_updated', 'person_created', 'person_updated',
  'device_created', 'device_updated', 'device_config_updated',
  'device_assignment_updated', 'device_token_rotated',
  'access_created', 'access_revoked', 'consent_created', 'consent_revoked'
];

const systemActivitySchema = new mongoose.Schema({
  type: { type: String, enum: ACTIVITY_TYPES, required: true },
  deviceId: { type: mongoose.Schema.Types.ObjectId, ref: 'Device' },
  dedupeKey: { type: String, select: false },
  createdAt: { type: Date, default: Date.now, required: true }
});

systemActivitySchema.index({ createdAt: 1 }, { expireAfterSeconds: RETENTION_SECONDS });
systemActivitySchema.index(
  { dedupeKey: 1 },
  { unique: true, partialFilterExpression: { dedupeKey: { $type: 'string' } } }
);

module.exports = {
  SystemActivity: mongoose.model('SystemActivity', systemActivitySchema),
  RETENTION_SECONDS
};
