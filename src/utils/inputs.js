const mongoose = require('mongoose');
const { PERMISSIONS } = require('../models/user-person-grant-fields');

function validId(id) {
  return typeof id === 'string' && mongoose.isObjectIdOrHexString(id);
}

function validText(value, maxLength = 100) {
  return typeof value === 'string' && value.trim().length > 0 && value.trim().length <= maxLength;
}

function validPermissions(permissions) {
  return Array.isArray(permissions) && permissions.length > 0 &&
    permissions.every((permission) => PERMISSIONS.includes(permission)) &&
    new Set(permissions).size === permissions.length;
}

function pageNumber(value) {
  const text = value === undefined ? '1' : value;
  return typeof text === 'string' && /^[1-9]\d{0,3}$/.test(text) ? Number(text) : null;
}

module.exports = { pageNumber, validId, validPermissions, validText };
