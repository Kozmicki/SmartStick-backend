const mongoose = require('mongoose');

const RETENTION_MS = 7 * 24 * 60 * 60 * 1000;
const pointSchema = new mongoose.Schema({
  latitude: { type: Number, min: -90, max: 90, required: true },
  longitude: { type: Number, min: -180, max: 180, required: true }
}, { _id: false });

const navigationSessionSchema = new mongoose.Schema({
  userId: {
    type: mongoose.Schema.Types.ObjectId,
    ref: 'User',
    required() { return !this.deviceId; }
  },
  deviceId: {
    type: mongoose.Schema.Types.ObjectId,
    ref: 'Device',
    required() { return !this.userId; }
  },
  personId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person', required: true },
  origin: {
    label: { type: String, trim: true, maxlength: 200 },
    point: { type: pointSchema, required: true },
    timestamp: { type: Date, required: true },
    source: { type: String, enum: ['device', 'simulation', 'unknown'], required: true }
  },
  destination: {
    point: { type: pointSchema, required: true },
    label: { type: String, trim: true, maxlength: 200, required: true }
  },
  status: { type: String, enum: ['draft', 'planned', 'finished'], default: 'draft', required: true },
  route: {
    type: new mongoose.Schema({
      points: {
        type: [pointSchema],
        required: true,
        validate: (points) => points.length >= 2 && points.length <= 25000
      },
      distanceMeters: { type: Number, min: 0, required: true },
      durationSeconds: { type: Number, min: 0, required: true },
      calculatedAt: { type: Date, required: true }
    }, { _id: false })
  },
  finishedAt: Date,
  expiresAt: { type: Date, required: true, default: () => new Date(Date.now() + RETENTION_MS) }
}, { timestamps: true });

navigationSessionSchema.index({ expiresAt: 1 }, { expireAfterSeconds: 0 });
navigationSessionSchema.index({ userId: 1, personId: 1, createdAt: -1, _id: -1 });
navigationSessionSchema.index({ deviceId: 1, personId: 1, createdAt: -1, _id: -1 });
navigationSessionSchema.index({ personId: 1, status: 1, createdAt: -1, _id: -1 });

module.exports = {
  NavigationSession: mongoose.model('NavigationSession', navigationSessionSchema),
  RETENTION_MS
};
