const mongoose = require('mongoose');

const deviceSchema = new mongoose.Schema({
  deviceId: { type: String, required: true, trim: true, maxlength: 100, unique: true },
  serialNumber: { type: String, required: true, trim: true, maxlength: 100, unique: true },
  tokenHash: { type: String, required: true, select: false, unique: true },
  assignedPersonId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person' },
  firmwareVersion: { type: String, trim: true, maxlength: 100 },
  batteryLevel: { type: Number, min: 0, max: 100 },
  status: { type: String, enum: ['online', 'offline'], default: 'offline' },
  lastSeen: Date,
  lastLocation: {
    type: new mongoose.Schema({
      latitude: { type: Number, min: -90, max: 90 },
      longitude: { type: Number, min: -180, max: 180 },
      timestamp: Date
    }, { _id: false }),
    select: false
  },
  isActive: { type: Boolean, default: true }
}, { timestamps: true });

deviceSchema.index(
  { assignedPersonId: 1 },
  { unique: true, partialFilterExpression: { assignedPersonId: { $type: 'objectId' } } }
);
deviceSchema.index({ status: 1, lastSeen: 1 });

module.exports = mongoose.model('Device', deviceSchema);
