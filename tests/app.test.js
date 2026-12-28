const test = require('node:test');
const assert = require('node:assert/strict');
const { createApp } = require('../src/app');

async function withServer(databaseState, run) {
  const server = createApp({ getDatabaseState: () => databaseState }).listen(0, '127.0.0.1');
  await new Promise((resolve, reject) => {
    server.once('listening', resolve);
    server.once('error', reject);
  });
  try {
    await run(`http://127.0.0.1:${server.address().port}`);
  } finally {
    await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
  }
}

test('provjera zdravlja razlikuje povezanu i nepovezanu bazu', async () => {
  await withServer(1, async (url) => {
    const response = await fetch(`${url}/api/health`);
    assert.equal(response.status, 200);
    assert.deepEqual(await response.json(), { status: 'ispravno', baza: 'povezana' });
    assert.equal(response.headers.get('x-powered-by'), null);
  });
  await withServer(0, async (url) => {
    const response = await fetch(`${url}/api/health`);
    assert.equal(response.status, 503);
    assert.deepEqual(await response.json(), { status: 'nedostupno', baza: 'nepovezana' });
  });
});

test('izlaže neobavezni Whisper servis samo unutar Express aplikacije', () => {
  const whisper = Object.freeze({ enabled: false });
  const app = createApp({ whisper });
  assert.equal(app.locals.whisper, whisper);
});

test('povjerava samo eksplicitno konfigurirani proxy', () => {
  assert.equal(createApp().get('trust proxy'), false);
  assert.equal(createApp({ trustProxy: 'loopback' }).get('trust proxy'), 'loopback');
});

test('vraća hrvatske poruke za nepostojeće adrese i neispravan JSON', async () => {
  await withServer(1, async (url) => {
    const missing = await fetch(`${url}/nepoznato`);
    assert.equal(missing.status, 404);
    assert.deepEqual(await missing.json(), { poruka: 'Tražena adresa nije pronađena.' });

    const invalid = await fetch(`${url}/api/health`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: '{'
    });
    assert.equal(invalid.status, 400);
    assert.deepEqual(await invalid.json(), { poruka: 'Neispravan JSON zahtjev.' });

    const oversized = await fetch(`${url}/api/health`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ podatak: 'x'.repeat(102400) })
    });
    assert.equal(oversized.status, 413);
    assert.deepEqual(await oversized.json(), { poruka: 'Zahtjev je prevelik.' });
  });
});
