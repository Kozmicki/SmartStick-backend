const mongoose = require('mongoose');

const PERMISSIONS = ['person:read', 'device:read', 'location:read', 'sensor:read', 'notification:read', 'navigation:read', 'navigation:write'];
const grantFields = {
  userId: { type: mongoose.Schema.Types.ObjectId, ref: 'User', required: true, index: true },
  personId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person', required: true, index: true },
  isActive: { type: Boolean, default: true, required: true },
  grantedBy: { type: mongoose.Schema.Types.ObjectId, ref: 'User', required: true },
  grantedAt: { type: Date, default: Date.now, required: true },
  revokedBy: { type: mongoose.Schema.Types.ObjectId, ref: 'User' },
  revokedAt: Date
};
const permissionFields = {
  type: [{ type: String, enum: PERMISSIONS }],
  required: true,
  validate: (permissions) => permissions.length > 0 && new Set(permissions).size === permissions.length
};

module.exports = { PERMISSIONS, grantFields, permissionFields };
