function validEmail(value) {
  return typeof value === 'string' &&
    value.length <= 254 &&
    /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(value);
}

function validPassword(value) {
  return typeof value === 'string' &&
    value.length >= 12 &&
    Buffer.byteLength(value, 'utf8') <= 72;
}

module.exports = { validEmail, validPassword };
