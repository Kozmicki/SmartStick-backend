const mongoose = require('mongoose');

const notificationSchema = new mongoose.Schema({
  userId: { type: mongoose.Schema.Types.ObjectId, ref: 'User', required: true },
  personId: { type: mongoose.Schema.Types.ObjectId, ref: 'Person', required: true },
  deviceId: { type: mongoose.Schema.Types.ObjectId, ref: 'Device' },
  sourceEventId: { type: String, maxlength: 140 },
  type: { type: String, required: true, maxlength: 100 },
  title: { type: String, required: true, maxlength: 200 },
  message: { type: String, required: true, maxlength: 2000 },
  isRead: { type: Boolean, default: false }
}, { timestamps: true });

notificationSchema.index({ userId: 1, personId: 1, createdAt: -1, _id: -1 });
notificationSchema.index(
  { userId: 1, deviceId: 1, sourceEventId: 1 },
  { unique: true, partialFilterExpression: { sourceEventId: { $type: 'string' } } }
);

module.exports = mongoose.model('Notification', notificationSchema);
