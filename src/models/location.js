const mongoose = require('mongoose');

const locationSchema = new mongoose.Schema({
  deviceId: { type: mongoose.Schema.Types.ObjectId, ref: 'Device', required: true },
  personId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person', required: true },
  latitude: { type: Number, min: -90, max: 90, required: true },
  longitude: { type: Number, min: -180, max: 180, required: true },
  accuracy: { type: Number, min: 0 },
  speed: { type: Number, min: 0 },
  heading: { type: Number, min: 0, max: 360 },
  source: { type: String, enum: ['device', 'simulation'] },
  simulationKind: { type: String, enum: ['firmware_gps'] },
  timestamp: { type: Date, required: true }
});

locationSchema.index({ personId: 1, timestamp: -1, _id: -1 });

module.exports = mongoose.model('Location', locationSchema);
