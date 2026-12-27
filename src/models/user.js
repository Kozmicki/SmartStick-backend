const mongoose = require('mongoose');
const { validEmail } = require('../utils/validation');

const userSchema = new mongoose.Schema({
  name: { type: String, required: true, trim: true, maxlength: 100 },
  surname: { type: String, required: true, trim: true, maxlength: 100 },
  email: {
    type: String,
    required: true,
    trim: true,
    lowercase: true,
    unique: true,
    validate: validEmail
  },
  passwordHash: { type: String, required: true, select: false },
  role: { type: String, enum: ['admin', 'user'], required: true, default: 'user' },
  phone: { type: String, trim: true, maxlength: 30 },
  isActive: { type: Boolean, default: true },
  notificationSettings: { type: mongoose.Schema.Types.Mixed, default: () => ({}) }
}, { timestamps: true });

module.exports = mongoose.model('User', userSchema);
