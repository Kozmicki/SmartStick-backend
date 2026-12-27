const mongoose = require('mongoose');
const { permissionFields, grantFields } = require('./user-person-grant-fields');

const consentSchema = new mongoose.Schema({
  ...grantFields,
  permissions: permissionFields,
  attested: { type: Boolean, required: true, enum: [true] },
  notice: { type: String, required: true, trim: true, minlength: 10, maxlength: 2000 },
  evidenceReference: { type: String, required: true, trim: true, maxlength: 200 },
  consentedAt: { type: Date, required: true }
}, { timestamps: true });

consentSchema.index({ userId: 1, personId: 1 }, { unique: true, partialFilterExpression: { isActive: true } });

module.exports = mongoose.model('Consent', consentSchema);
