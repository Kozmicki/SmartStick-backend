const test = require('node:test');
const assert = require('node:assert/strict');
const { spawnSync } = require('node:child_process');
const mongoose = require('mongoose');
const Location = require('../src/models/location');

test('simulator zahtijeva potvrdu i oznaku uređaja prije spajanja na bazu', () => {
  for (const [args, confirmation] of [[['testni-uredaj'], ''], [[], 'da']]) {
    const result = spawnSync(process.execPath, ['scripts/simulate-ploce.js', ...args], {
      cwd: require('node:path').join(__dirname, '..'),
      env: { ...process.env, MONGODB_URI: 'mongodb://127.0.0.1:1/test', POTVRDA_SIMULACIJE: confirmation },
      encoding: 'utf8',
      timeout: 5000
    });
    assert.equal(result.status, 1);
    assert.match(result.stderr, /Potrebni su oznaka uređaja i POTVRDA_SIMULACIJE=da/);
  }
});

test('lokacija prihvaća poznate izvore, a stariji zapis može biti bez izvora', async () => {
  const fields = {
    deviceId: new mongoose.Types.ObjectId(),
    personId: new mongoose.Types.ObjectId(),
    latitude: 43.05,
    longitude: 17.43,
    timestamp: new Date()
  };
  await new Location({ ...fields, source: 'simulation' }).validate();
  await new Location(fields).validate();
  await assert.rejects(new Location({ ...fields, source: 'drugo' }).validate(), (error) => error.errors.source.kind === 'enum');
});
