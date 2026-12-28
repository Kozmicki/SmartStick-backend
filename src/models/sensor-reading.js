const mongoose = require('mongoose');

const sensorReadingSchema = new mongoose.Schema({
  deviceId: { type: mongoose.Schema.Types.ObjectId, ref: 'Device', required: true },
  personId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person', required: true },
  type: { type: String, required: true, trim: true, maxlength: 40 },
  value: { type: Number, required: true, min: -1000000, max: 1000000 },
  unit: { type: String, trim: true, maxlength: 16 },
  source: { type: String, enum: ['device', 'simulation'] },
  timestamp: { type: Date, required: true }
}, { timestamps: true });

sensorReadingSchema.index({ personId: 1, timestamp: -1, _id: -1 });
sensorReadingSchema.index({ createdAt: 1 }, { expireAfterSeconds: 7 * 24 * 60 * 60 });

module.exports = mongoose.model('SensorReading', sensorReadingSchema);
