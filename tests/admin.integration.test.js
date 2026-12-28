const test = require('node:test');
const assert = require('node:assert/strict');
const { randomBytes } = require('node:crypto');
const mongoose = require('mongoose');
const { createApp } = require('../src/app');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');
const User = require('../src/models/user');
const Session = require('../src/models/session');
const Device = require('../src/models/device');
const UserPersonAccess = require('../src/models/user-person-access');
const Consent = require('../src/models/consent');
const { SystemActivity, RETENTION_SECONDS } = require('../src/models/system-activity');

test('administratorske stranice i prijava preglednika zaštićene su uz MongoDB', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_test_${randomBytes(12).toString('hex')}`;
  await mongoose.connect(process.env.TEST_MONGODB_URI, { dbName: databaseName, serverSelectionTimeoutMS: 5000 });
  let server;
  try {
    await Promise.all([User, Session, Device, UserPersonAccess, Consent, SystemActivity].map((model) => model.createIndexes()));
    await createInitialAdmin({ name: 'Ana', surname: 'Ivić', email: 'admin@example.com', password: 'sigurnalozinka123' });
    server = createApp().listen(0, '127.0.0.1');
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
    });
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (path, { method = 'GET', body, sessionCookie, browserHeader = false, token } = {}) => fetch(`${base}${path}`, {
      method,
      redirect: 'manual',
      headers: {
        ...(body !== undefined ? { 'content-type': 'application/json' } : {}),
        ...(sessionCookie ? { cookie: sessionCookie } : {}),
        ...(browserHeader ? { 'x-smartstick-request': '1' } : {}),
        ...(token ? { authorization: `Bearer ${token}` } : {})
      },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
    const credentials = { email: 'admin@example.com', password: 'sigurnalozinka123' };
    const protectedPage = await request('/admin');
    assert.equal(protectedPage.status, 302);
    assert.equal(protectedPage.headers.get('location'), '/admin/prijava');
    assert.equal((await request('/admin/assets/admin.js')).status, 302);
    const loginPage = await request('/admin/prijava');
    assert.equal(loginPage.status, 200);
    assert.match(await loginPage.text(), /method="post"/);
    assert.equal((await request('/api/auth/web-login', { method: 'POST', body: credentials })).status, 403);

    const login = await request('/api/auth/web-login', { method: 'POST', body: credentials, browserHeader: true });
    assert.equal(login.status, 200);
    const setCookie = login.headers.get('set-cookie');
    assert.match(setCookie, /HttpOnly/i);
    assert.match(setCookie, /SameSite=Strict/i);
    assert.equal((await login.json()).token, undefined);
    const sessionCookie = setCookie.split(';')[0];
    const page = await request('/admin', { sessionCookie });
    assert.equal(page.status, 200);
    assert.match(await page.text(), /Nadzorna ploča/);
    assert.equal(page.headers.get('cache-control'), 'no-store');
    assert.equal((await request('/admin/assets/admin.js', { sessionCookie })).status, 200);
    assert.equal((await request('/api/admin/dashboard', { sessionCookie })).status, 200);
    assert.equal((await request('/api/admin/activity')).status, 401);
    assert.equal((await request('/api/admin/activity?page=0', { sessionCookie })).status, 400);

    const newUser = { name: 'Ivo', surname: 'Ivić', email: 'ivo@example.com', password: 'drugalozinka123' };
    assert.equal((await request('/api/users', { method: 'POST', body: newUser, sessionCookie })).status, 403);
    const created = await request('/api/users', { method: 'POST', body: newUser, sessionCookie, browserHeader: true });
    assert.equal(created.status, 201);
    const userId = (await created.json()).user.id;
    for (let attempt = 0; attempt < 20 && !await SystemActivity.exists({ type: 'user_created' }); attempt++) {
      await new Promise((resolve) => setTimeout(resolve, 25));
    }
    assert.equal(await SystemActivity.countDocuments({ type: 'user_created' }), 1);
    const totals = await (await request('/api/admin/dashboard', { sessionCookie })).json();
    assert.equal(totals.users, 2);

    const userLogin = await request('/api/auth/login', { method: 'POST', body: { email: newUser.email, password: newUser.password } });
    const userToken = (await userLogin.json()).token;
    assert.equal((await request('/admin', { sessionCookie: `smartstick_session=${userToken}` })).status, 403);
    assert.equal((await request('/api/admin/dashboard', { token: userToken })).status, 403);
    assert.equal((await request('/api/admin/activity', { token: userToken })).status, 403);
    assert.equal((await request('/api/auth/web-login', {
      method: 'POST', body: { email: newUser.email, password: newUser.password }, browserHeader: true
    })).status, 401);
    const previousEnvironment = process.env.NODE_ENV;
    try {
      process.env.NODE_ENV = 'production';
      const secureLogin = await request('/api/auth/web-login', { method: 'POST', body: credentials, browserHeader: true });
      assert.equal(secureLogin.status, 200);
      assert.match(secureLogin.headers.get('set-cookie'), /;\s*Secure/i);
    } finally {
      if (previousEnvironment === undefined) delete process.env.NODE_ENV;
      else process.env.NODE_ENV = previousEnvironment;
    }
    assert.equal((await request(`/api/users/${userId}`, {
      method: 'PATCH', sessionCookie, browserHeader: true, body: { role: 'admin' }
    })).status, 400);
    assert.equal((await request(`/api/users/${userId}`, {
      method: 'PATCH', sessionCookie, browserHeader: true, body: { name: 'Novo ime', isActive: false }
    })).status, 200);
    for (let attempt = 0; attempt < 20 && !await SystemActivity.exists({ type: 'user_updated' }); attempt++) {
      await new Promise((resolve) => setTimeout(resolve, 25));
    }
    assert.equal(await SystemActivity.countDocuments({ type: 'user_updated' }), 1);
    assert.equal((await request('/api/auth/me', { token: userToken })).status, 401);

    const device = await request('/api/devices', {
      method: 'POST', sessionCookie, browserHeader: true, body: { deviceId: 'stap', serialNumber: 'broj' }
    });
    const deviceId = (await device.json()).device._id;
    assert.equal((await request(`/api/devices/${deviceId}`, {
      method: 'PATCH', sessionCookie, browserHeader: true,
      body: { deviceId: 'novi-stap', serialNumber: 'novi-broj', firmwareVersion: '1.0' }
    })).status, 200);
    const cleared = await request(`/api/devices/${deviceId}`, {
      method: 'PATCH', sessionCookie, browserHeader: true, body: { firmwareVersion: null }
    });
    assert.equal(cleared.status, 200);
    assert.equal((await cleared.json()).device.firmwareVersion, undefined);
    await SystemActivity.create({ type: 'fall', createdAt: new Date(Date.now() - (RETENTION_SECONDS + 60) * 1000) });
    const activityResponse = await request('/api/admin/activity', { sessionCookie });
    assert.equal(activityResponse.status, 200);
    assert.equal(activityResponse.headers.get('cache-control'), 'no-store');
    const activityData = await activityResponse.json();
    assert.ok(activityData.activities.some((activity) => activity.type === 'user_created'));
    assert.ok(!activityData.activities.some((activity) => activity.type === 'fall'));
    assert.ok(activityData.activities.every((activity) => Object.keys(activity).every((key) =>
      ['_id', 'type', 'deviceId', 'createdAt'].includes(key)
    )));
    assert.doesNotMatch(JSON.stringify(activityData), /Ivo|Ivić|ivo@example\.com|novi-stap|drugalozinka123/);
    await SystemActivity.insertMany(Array.from({ length: 11 }, () => ({ type: 'device_offline' })));
    const firstPage = await (await request('/api/admin/activity?page=1', { sessionCookie })).json();
    const secondPage = await (await request('/api/admin/activity?page=2', { sessionCookie })).json();
    assert.equal(firstPage.activities.length, 10);
    assert.equal(firstPage.hasMore, true);
    assert.ok(secondPage.activities.length > 0);
    assert.ok(!secondPage.activities.some((activity) =>
      firstPage.activities.some((first) => first._id === activity._id)));
    const indexes = await SystemActivity.collection.indexes();
    assert.ok(indexes.some((index) => index.key.createdAt === 1 && index.expireAfterSeconds === RETENTION_SECONDS));
    assert.equal((await request('/api/auth/logout', { method: 'POST', sessionCookie })).status, 403);
    assert.equal((await request('/api/auth/logout', { method: 'POST', sessionCookie, browserHeader: true })).status, 200);
    assert.equal((await request('/api/admin/dashboard', { sessionCookie })).status, 401);
  } finally {
    if (server) await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
    await mongoose.connection.dropDatabase();
    await mongoose.disconnect();
  }
});
