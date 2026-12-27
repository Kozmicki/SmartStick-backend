const test = require('node:test');
const assert = require('node:assert/strict');
const { randomBytes } = require('node:crypto');
const bcrypt = require('bcrypt');
const mongoose = require('mongoose');
const { createApp } = require('../src/app');
const User = require('../src/models/user');
const Session = require('../src/models/session');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');

test('prijava, ovlasti, istek i odjava uz MongoDB', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_test_${randomBytes(12).toString('hex')}`;
  await mongoose.connect(process.env.TEST_MONGODB_URI, { dbName: databaseName, serverSelectionTimeoutMS: 5000 });
  let server;
  try {
    const adminDetails = { name: 'Ana', surname: 'Ivić', email: 'ANA@example.com', password: 'sigurnalozinka123' };
    const attempts = await Promise.allSettled([createInitialAdmin(adminDetails), createInitialAdmin(adminDetails)]);
    assert.equal(attempts.filter((result) => result.status === 'fulfilled').length, 1);
    assert.equal(await User.countDocuments({ role: 'admin' }), 1);
    await assert.rejects(createInitialAdmin(adminDetails), /već je kreiran/);

    const admin = await User.findOne({ email: 'ana@example.com' }).select('+passwordHash');
    assert.equal(await bcrypt.compare(adminDetails.password, admin.passwordHash), true);
    const user = await User.create({
      name: 'Ivo', surname: 'Ivić', email: 'ivo@example.com',
      passwordHash: await bcrypt.hash('drugalozinka123', 12), role: 'user'
    });

    server = createApp().listen(0, '127.0.0.1');
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
    });
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (path, { token, ...options } = {}) => fetch(`${base}${path}`, {
      ...options,
      headers: {
        ...(options.body ? { 'content-type': 'application/json' } : {}),
        ...(token ? { authorization: `Bearer ${token}` } : {})
      }
    });
    const login = (email, password) => request('/api/auth/login', {
      method: 'POST', body: JSON.stringify({ email, password })
    });

    assert.equal((await request('/api/auth/me')).status, 401);
    assert.equal((await login('ana@example.com', 'netocna')).status, 401);
    const adminLogin = await login(' ANA@example.com ', adminDetails.password);
    assert.equal(adminLogin.status, 200);
    assert.equal(adminLogin.headers.get('cache-control'), 'no-store');
    const adminSession = await adminLogin.json();
    assert.equal(adminSession.user.role, 'admin');
    assert.equal(adminSession.user.passwordHash, undefined);
    const savedSession = await Session.findOne({ userId: admin._id }).select('+tokenHash');
    assert.notEqual(savedSession.tokenHash, adminSession.token);
    assert.equal(savedSession.tokenHash.length, 64);

    const list = await request('/api/users', { token: adminSession.token });
    assert.equal(list.status, 200);
    assert.equal((await list.json()).users.length, 2);
    assert.equal((await request('/api/users?page=0', { token: adminSession.token })).status, 400);

    const userLogin = await login('ivo@example.com', 'drugalozinka123');
    const userSession = await userLogin.json();
    assert.equal(userLogin.status, 200);
    assert.equal((await request('/api/users', { token: userSession.token })).status, 403);
    const profile = await request('/api/auth/me', { token: userSession.token });
    assert.equal((await profile.json()).user.email, 'ivo@example.com');

    await User.updateOne({ _id: user._id }, { isActive: false });
    assert.equal((await request('/api/auth/me', { token: userSession.token })).status, 401);
    assert.equal((await login('ivo@example.com', 'drugalozinka123')).status, 401);

    await Session.updateOne({ _id: savedSession._id }, { expiresAt: new Date(Date.now() - 1000) });
    assert.equal((await request('/api/auth/me', { token: adminSession.token })).status, 401);
    const newLogin = await (await login('ana@example.com', adminDetails.password)).json();
    assert.equal((await request('/api/auth/logout', { method: 'POST', token: newLogin.token })).status, 200);
    assert.equal((await request('/api/auth/me', { token: newLogin.token })).status, 401);

    await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
    server = createApp().listen(0, '127.0.0.1');
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
    });
    const rateLimitUrl = `http://127.0.0.1:${server.address().port}/api/auth/login`;
    const invalidLogin = () => fetch(rateLimitUrl, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ email: 'nepoznat@example.com', password: 'pogresna' })
    });
    for (let i = 0; i < 10; i++) assert.equal((await invalidLogin()).status, 401);
    assert.equal((await invalidLogin()).status, 429);
  } finally {
    if (server) await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
    await mongoose.connection.dropDatabase();
    await mongoose.disconnect();
  }
});
