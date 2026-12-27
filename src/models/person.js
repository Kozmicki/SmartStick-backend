const mongoose = require('mongoose');

const personSchema = new mongoose.Schema({
  name: { type: String, required: true, trim: true, maxlength: 100 },
  surname: { type: String, required: true, trim: true, maxlength: 100 },
  isActive: { type: Boolean, default: true }
}, { timestamps: true });

module.exports = mongoose.model('Person', personSchema);
