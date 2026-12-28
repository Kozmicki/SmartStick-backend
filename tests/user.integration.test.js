const test = require('node:test');
const assert = require('node:assert/strict');
const { randomBytes } = require('node:crypto');
const { spawnSync } = require('node:child_process');
const fs = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');
const mongoose = require('mongoose');
const { createApp } = require('../src/app');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');
const User = require('../src/models/user');
const Session = require('../src/models/session');
const Person = require('../src/models/person');
const Device = require('../src/models/device');
const UserPersonAccess = require('../src/models/user-person-access');
const Consent = require('../src/models/consent');
const Location = require('../src/models/location');
const Notification = require('../src/models/notification');

test('preuzimanje karte zahtijeva izričitu potvrdu', () => {
  const result = spawnSync(process.execPath, ['scripts/download-ploce-map.js'], {
    cwd: path.join(__dirname, '..'),
    env: { ...process.env, POTVRDA_PREUZIMANJA: '', OSM_TILES_DIR: path.join(__filename, 'nedostupno') },
    encoding: 'utf8',
    timeout: 5000
  });
  assert.equal(result.status, 1);
  assert.match(result.stderr, /POTVRDA_PREUZIMANJA=da/);
});

test('korisničko sučelje, privatnost lokacija i obavijesti uz MongoDB', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_test_${randomBytes(12).toString('hex')}`;
  const temporary = await fs.mkdtemp(path.join(os.tmpdir(), 'smartstick-tiles-'));
  const root = path.join(temporary, '.tiles');
  const tileDirectory = path.join(root, '0', '0');
  const escapeDirectory = path.join(root, '1', '0');
  const vectorRoot = path.join(root, 'ploce-vector');
  const vectorTileDirectory = path.join(vectorRoot, 'tiles', '0', '0');
  const vectorEscapeDirectory = path.join(vectorRoot, 'tiles', '1', '0');
  const vectorSpriteDirectory = path.join(vectorRoot, 'sprites');
  const vectorFontDirectory = path.join(vectorRoot, 'fonts', 'Noto Sans Regular');
  const vectorStyle = path.join(vectorRoot, 'style.json');
  const vectorTile = path.join(vectorTileDirectory, '0.pbf');
  const vectorEscape = path.join(vectorEscapeDirectory, '0.pbf');
  const vectorSprite = path.join(vectorSpriteDirectory, 'ofm.json');
  const vectorFont = path.join(vectorFontDirectory, '0-255.pbf');
  const tileFile = path.join(tileDirectory, '0.png');
  const outsideFile = path.join(temporary, 'outside.png');
  const escapeFile = path.join(escapeDirectory, '0.png');
  const previousTiles = process.env.OSM_TILES_DIR;
  let server;
  let connected = false;
  try {
    await mongoose.connect(process.env.TEST_MONGODB_URI, { dbName: databaseName, serverSelectionTimeoutMS: 5000 });
    connected = true;
    await Promise.all([User, Session, Device, UserPersonAccess, Consent, Location, Notification].map((model) => model.createIndexes()));
    await createInitialAdmin({ name: 'Ana', surname: 'Ivić', email: 'admin@example.com', password: 'sigurnalozinka123' });
    server = createApp().listen(0, '127.0.0.1');
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
    });
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (url, { method = 'GET', body, cookies, context, browserHeader = false } = {}) => fetch(`${base}${url}`, {
      method,
      redirect: 'manual',
      headers: {
        ...(body !== undefined ? { 'content-type': 'application/json' } : {}),
        ...(cookies ? { cookie: cookies } : {}),
        ...(context ? { 'x-smartstick-context': context } : {}),
        ...(browserHeader ? { 'x-smartstick-request': '1' } : {})
      },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
    const adminLogin = await request('/api/auth/web-login', {
      method: 'POST', browserHeader: true, body: { email: 'admin@example.com', password: 'sigurnalozinka123' }
    });
    const adminCookie = adminLogin.headers.get('set-cookie').split(';')[0];
    const createUser = async (email) => {
      const response = await request('/api/users', {
        method: 'POST', cookies: adminCookie, browserHeader: true,
        body: { name: 'Ivo', surname: 'Ivić', email, password: 'drugalozinka123' }
      });
      assert.equal(response.status, 201);
      return (await response.json()).user;
    };
    const user = await createUser('ivo@example.com');
    const other = await createUser('drugi@example.com');
    const person = await Person.create({ name: 'Marko', surname: 'Marić' });
    const otherPerson = await Person.create({ name: 'Ana', surname: 'Anić' });
    const device = await Device.create({ deviceId: 'stap', serialNumber: 'broj', tokenHash: randomBytes(32).toString('hex'), assignedPersonId: person._id });
    await Location.create({ personId: person._id, deviceId: device._id, latitude: 45.81, longitude: 15.98, timestamp: new Date() });
    await Location.create({ personId: person._id, deviceId: device._id, latitude: 45.82, longitude: 15.99, source: 'simulation', timestamp: new Date(Date.now() + 1000) });
    const ownNotification = await Notification.create({ userId: user.id, personId: person._id, deviceId: device._id, type: 'alert', title: 'Upozorenje', message: 'Testna poruka.' });
    const otherNotification = await Notification.create({ userId: other.id, personId: person._id, type: 'alert', title: 'Druga obavijest', message: 'Samo drugom korisniku.' });

    assert.equal((await request('/user')).status, 302);
    assert.equal((await request('/user/assets/user.js')).status, 302);
    assert.equal((await request('/user/map-data/style.json')).status, 302);
    assert.equal((await request('/user/maplibre/maplibre-gl-csp-worker.js')).status, 302);
    const userLogin = await request('/api/auth/user-web-login', {
      method: 'POST', browserHeader: true, body: { email: 'ivo@example.com', password: 'drugalozinka123' }
    });
    assert.equal(userLogin.status, 200);
    assert.equal((await userLogin.clone().json()).token, undefined);
    const userCookie = userLogin.headers.get('set-cookie').split(';')[0];
    const socketAsset = await request('/user/assets/socket.io.js', { cookies: userCookie });
    assert.equal(socketAsset.status, 200);
    assert.match(socketAsset.headers.get('content-type'), /javascript/);
    const bothCookies = `${adminCookie}; ${userCookie}`;
    assert.equal((await request('/admin', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user', { cookies: bothCookies })).status, 200);
    assert.equal((await (await request('/api/auth/me', { cookies: bothCookies })).json()).user.role, 'admin');
    assert.equal((await (await request('/api/auth/me', { cookies: bothCookies, context: 'user' })).json()).user.role, 'user');
    assert.equal((await request('/api/auth/user-web-login', {
      method: 'POST', browserHeader: true, body: { email: 'admin@example.com', password: 'sigurnalozinka123' }
    })).status, 401);

    const grant = await request('/api/access', {
      method: 'POST', cookies: adminCookie, browserHeader: true,
      body: { userId: user.id, personId: String(person._id), permissions: ['person:read', 'device:read'] }
    });
    assert.equal(grant.status, 201);
    const grantId = (await grant.json()).record._id;
    assert.equal((await request(`/api/locations?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).status, 404);
    assert.equal((await (await request('/api/notifications', { cookies: bothCookies, context: 'user' })).json()).notifications.length, 0);
    assert.equal((await request(`/api/notifications/${ownNotification._id}/read`, {
      method: 'PATCH', cookies: bothCookies, context: 'user', browserHeader: true
    })).status, 404);

    assert.equal((await request(`/api/access/${grantId}`, { method: 'DELETE', cookies: adminCookie, browserHeader: true })).status, 200);
    const fullGrant = await request('/api/access', {
      method: 'POST', cookies: adminCookie, browserHeader: true,
      body: { userId: user.id, personId: String(person._id), permissions: ['person:read', 'device:read', 'location:read', 'notification:read'] }
    });
    assert.equal(fullGrant.status, 201);
    const fullGrantId = (await fullGrant.json()).record._id;
    const locations = await (await request(`/api/locations?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).json();
    assert.equal(locations.locations.length, 2);
    assert.equal(locations.locations[0].deviceId, undefined);
    assert.equal(locations.locations[0].source, 'simulation');
    assert.equal(locations.locations[1].source, undefined);
    assert.equal((await request(`/api/locations?personId=${otherPerson._id}`, { cookies: bothCookies, context: 'user' })).status, 404);
    const notifications = await (await request('/api/notifications', { cookies: bothCookies, context: 'user' })).json();
    assert.equal(notifications.notifications.length, 1);
    assert.equal(notifications.notifications[0].deviceId, undefined);
    assert.equal((await request(`/api/notifications/${otherNotification._id}/read`, {
      method: 'PATCH', cookies: bothCookies, context: 'user', browserHeader: true
    })).status, 404);
    assert.equal((await request(`/api/notifications/${ownNotification._id}/read`, {
      method: 'PATCH', cookies: bothCookies, context: 'user'
    })).status, 403);
    assert.equal((await request(`/api/notifications/${ownNotification._id}/read`, {
      method: 'PATCH', cookies: bothCookies, context: 'user', browserHeader: true
    })).status, 200);
    assert.equal((await Notification.findById(ownNotification._id)).isRead, true);

    process.env.OSM_TILES_DIR = path.join(temporary, 'missing');
    assert.equal((await (await request('/api/map/config', { cookies: bothCookies, context: 'user' })).json()).tilesAvailable, false);
    await fs.mkdir(tileDirectory, { recursive: true });
    await fs.mkdir(escapeDirectory, { recursive: true });
    await fs.writeFile(tileFile, Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+/lMkAAAAASUVORK5CYII=', 'base64'));
    await fs.writeFile(outsideFile, 'privatno');
    await fs.symlink(outsideFile, escapeFile);
    process.env.OSM_TILES_DIR = root;
    assert.equal((await (await request('/api/map/config', { cookies: bothCookies, context: 'user' })).json()).tilesAvailable, true);
    assert.equal((await request('/user/tiles/0/0/0.png', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user/tiles/1/0/0.png', { cookies: bothCookies })).status, 404);
    assert.equal((await request('/user/tiles/99/0/0.png', { cookies: bothCookies })).status, 404);
    await fs.mkdir(vectorTileDirectory, { recursive: true });
    await fs.mkdir(vectorEscapeDirectory, { recursive: true });
    await fs.mkdir(vectorSpriteDirectory, { recursive: true });
    await fs.mkdir(vectorFontDirectory, { recursive: true });
    await fs.writeFile(vectorStyle, '{"version":8}');
    await fs.writeFile(vectorTile, 'vektorska pločica');
    await fs.writeFile(vectorSprite, '{}');
    await fs.writeFile(vectorFont, 'font');
    await fs.symlink(outsideFile, vectorEscape);
    assert.equal((await (await request('/api/map/config', { cookies: bothCookies, context: 'user' })).json()).vectorAvailable, true);
    assert.equal((await request('/user/map-data/style.json', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user/map-data/tiles/0/0/0.pbf', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user/map-data/tiles/1/0/0.pbf', { cookies: bothCookies })).status, 404);
    assert.equal((await request('/user/map-data/tiles/15/0/0.pbf', { cookies: bothCookies })).status, 404);
    assert.equal((await request('/user/map-data/sprites/ofm.json', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user/map-data/fonts/Noto%20Sans%20Regular/0-255.pbf', { cookies: bothCookies })).status, 200);
    assert.equal((await request('/user/map-data/fonts/nepoznat/0-255.pbf', { cookies: bothCookies })).status, 404);
    assert.equal((await request('/user/maplibre/maplibre-gl-csp-worker.js', { cookies: bothCookies })).status, 200);

    const consent = await request('/api/consents', {
      method: 'POST', cookies: adminCookie, browserHeader: true,
      body: {
        userId: user.id, personId: String(person._id),
        permissions: ['person:read', 'location:read', 'notification:read'],
        attested: true, notice: 'Dopuštam pregled lokacije i obavijesti.',
        evidenceReference: 'testni-obrazac', consentedAt: new Date().toISOString()
      }
    });
    assert.equal(consent.status, 201);
    const consentId = (await consent.json()).record._id;
    assert.equal((await request(`/api/access/${fullGrantId}`, { method: 'DELETE', cookies: adminCookie, browserHeader: true })).status, 200);
    assert.equal((await request(`/api/locations?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).status, 200);
    assert.equal((await (await request('/api/notifications', { cookies: bothCookies, context: 'user' })).json()).notifications.length, 1);
    assert.equal((await (await request(`/api/devices?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).json()).devices.length, 0);
    await Person.updateOne({ _id: person._id }, { isActive: false });
    assert.equal((await request(`/api/locations?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).status, 404);
    assert.equal((await (await request('/api/notifications', { cookies: bothCookies, context: 'user' })).json()).notifications.length, 0);
    await Person.updateOne({ _id: person._id }, { isActive: true });
    assert.equal((await request(`/api/consents/${consentId}`, { method: 'DELETE', cookies: adminCookie, browserHeader: true })).status, 200);
    assert.equal((await request(`/api/locations?personId=${person._id}`, { cookies: bothCookies, context: 'user' })).status, 404);
    assert.equal((await (await request('/api/notifications', { cookies: bothCookies, context: 'user' })).json()).notifications.length, 0);
    assert.equal((await request(`/api/notifications/${ownNotification._id}/read`, {
      method: 'PATCH', cookies: bothCookies, context: 'user', browserHeader: true
    })).status, 404);
    assert.equal((await request('/api/auth/logout', { method: 'POST', cookies: bothCookies, context: 'user', browserHeader: true })).status, 200);
    assert.equal((await request('/api/auth/me', { cookies: bothCookies, context: 'user' })).status, 401);
    assert.equal((await request('/api/auth/me', { cookies: bothCookies })).status, 200);
  } finally {
    if (server) await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
    if (connected) {
      await mongoose.connection.dropDatabase();
      await mongoose.disconnect();
    }
    if (previousTiles === undefined) delete process.env.OSM_TILES_DIR;
    else process.env.OSM_TILES_DIR = previousTiles;
    for (const file of [tileFile, escapeFile, vectorStyle, vectorTile, vectorEscape, vectorSprite, vectorFont, outsideFile]) await fs.rm(file, { force: true });
    for (const directory of [tileDirectory, path.dirname(tileDirectory), escapeDirectory, path.dirname(escapeDirectory), vectorTileDirectory, path.dirname(vectorTileDirectory), vectorEscapeDirectory, path.dirname(vectorEscapeDirectory), path.join(vectorRoot, 'tiles'), vectorSpriteDirectory, vectorFontDirectory, path.dirname(vectorFontDirectory), vectorRoot, root, temporary]) {
      try { await fs.rmdir(directory); } catch (error) { if (error.code !== 'ENOENT') throw error; }
    }
  }
});
