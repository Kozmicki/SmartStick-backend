const mongoose = require('mongoose');
const { permissionFields, grantFields } = require('./user-person-grant-fields');

const accessSchema = new mongoose.Schema({
  ...grantFields,
  permissions: permissionFields
}, { timestamps: true });

accessSchema.index({ userId: 1, personId: 1 }, { unique: true, partialFilterExpression: { isActive: true } });

module.exports = mongoose.model('UserPersonAccess', accessSchema);
