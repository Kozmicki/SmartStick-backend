const test = require('node:test');
const assert = require('node:assert/strict');
const { loadEnvironment } = require('../src/config/environment');

test('učitava obaveznu konfiguraciju i zadane vrijednosti', () => {
  const config = loadEnvironment({ MONGODB_URI: 'mongodb://127.0.0.1/smartstick' });
  assert.equal(config.port, 3000);
  assert.equal(config.host, '0.0.0.0');
  assert.equal(config.nodeEnv, 'development');
});

test('odbacuje neispravnu konfiguraciju', () => {
  assert.throws(() => loadEnvironment({}), /MONGODB_URI/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'https://example.com' }), /MONGODB_URI/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', PORT: '65536' }), /PORT/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', PORT: '3.5' }), /PORT/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', NODE_ENV: 'other' }), /NODE_ENV/);
});
