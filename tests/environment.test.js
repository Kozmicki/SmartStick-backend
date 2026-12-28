const test = require('node:test');
const assert = require('node:assert/strict');
const { loadEnvironment } = require('../src/config/environment');

test('učitava obaveznu konfiguraciju i zadane vrijednosti', () => {
  const config = loadEnvironment({ MONGODB_URI: 'mongodb://127.0.0.1/smartstick' });
  assert.equal(config.port, 3000);
  assert.equal(config.host, '0.0.0.0');
  assert.equal(config.nodeEnv, 'development');
  assert.equal(config.trustProxy, false);
  assert.equal(config.whisper.enabled, false);
  assert.equal(config.whisper.language, 'hr');
  assert.equal(config.whisper.threads, 2);
});

test('odbacuje neispravnu konfiguraciju', () => {
  assert.throws(() => loadEnvironment({}), /MONGODB_URI/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'https://example.com' }), /MONGODB_URI/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', PORT: '65536' }), /PORT/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', PORT: '3.5' }), /PORT/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', NODE_ENV: 'other' }), /NODE_ENV/);
  assert.throws(() => loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test', TRUST_PROXY: 'true'
  }), /TRUST_PROXY/);
  assert.throws(() => loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test', TRUST_PROXY: 'loopback'
  }), /HOST na loopback/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', WHISPER_ENABLED: 'yes' }), /WHISPER_ENABLED/);
  assert.throws(() => loadEnvironment({ MONGODB_URI: 'mongodb://localhost/test', WHISPER_ENABLED: 'true' }), /WHISPER_MODEL_PATH/);
  assert.throws(() => loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test', WHISPER_LANGUAGE: '../model'
  }), /WHISPER_LANGUAGE/);
  assert.throws(() => loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test', WHISPER_THREADS: '0'
  }), /WHISPER_THREADS/);
  const enabled = loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test',
    WHISPER_ENABLED: 'true',
    WHISPER_MODEL_PATH: '/models/whisper.bin'
  });
  assert.equal(enabled.whisper.enabled, true);
  assert.equal(loadEnvironment({
    MONGODB_URI: 'mongodb://localhost/test',
    HOST: '127.0.0.1',
    TRUST_PROXY: 'loopback'
  }).trustProxy, 'loopback');
});
