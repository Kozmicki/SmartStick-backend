const test = require('node:test');
const assert = require('node:assert/strict');
const { randomBytes, createHash } = require('node:crypto');
const mongoose = require('mongoose');
const { createApp } = require('../src/app');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');
const User = require('../src/models/user');
const Session = require('../src/models/session');
const Device = require('../src/models/device');
const UserPersonAccess = require('../src/models/user-person-access');
const Consent = require('../src/models/consent');

test('povezivanja, zasebne ovlasti i opoziv privole uz MongoDB', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_test_${randomBytes(12).toString('hex')}`;
  await mongoose.connect(process.env.TEST_MONGODB_URI, { dbName: databaseName, serverSelectionTimeoutMS: 5000 });
  let server;
  try {
    await Promise.all([User, Session, Device, UserPersonAccess, Consent].map((model) => model.createIndexes()));
    await createInitialAdmin({ name: 'Ana', surname: 'Ivić', email: 'admin@example.com', password: 'sigurnalozinka123' });
    server = createApp().listen(0, '127.0.0.1');
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
    });
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (path, method = 'GET', token, body) => fetch(`${base}${path}`, {
      method,
      headers: {
        ...(body !== undefined ? { 'content-type': 'application/json' } : {}),
        ...(token ? { authorization: `Bearer ${token}` } : {})
      },
      ...(body !== undefined ? { body: JSON.stringify(body) } : {})
    });
    const login = async (email, password) => {
      const response = await request('/api/auth/login', 'POST', null, { email, password });
      assert.equal(response.status, 200);
      return (await response.json()).token;
    };
    const adminToken = await login('admin@example.com', 'sigurnalozinka123');
    const createUser = async (email) => {
      const response = await request('/api/users', 'POST', adminToken, {
        name: 'Ivo', surname: 'Ivić', email, password: 'drugalozinka123', role: 'admin'
      });
      assert.equal(response.status, 201);
      const { user } = await response.json();
      assert.equal(user.role, 'user');
      assert.equal(user.passwordHash, undefined);
      return user;
    };
    const caregiver = await createUser('skrbnik@example.com');
    await createUser('drugi@example.com');
    const token = await login('skrbnik@example.com', 'drugalozinka123');
    const otherToken = await login('drugi@example.com', 'drugalozinka123');

    assert.equal((await request('/api/persons', 'POST', token, { name: 'Ivan', surname: 'Ivić' })).status, 403);
    const personResponse = await request('/api/persons', 'POST', adminToken, { name: 'Ivan', surname: 'Ivić' });
    assert.equal(personResponse.status, 201);
    const personId = (await personResponse.json()).person._id;
    const newDevice = await request('/api/devices', 'POST', adminToken, { deviceId: 'stap-1', serialNumber: 'serijski-1' });
    assert.equal(newDevice.status, 201);
    const created = await newDevice.json();
    assert.equal(created.device.tokenHash, undefined);
    assert.equal(newDevice.headers.get('cache-control'), 'no-store');
    const deviceId = created.device._id;
    const storedDevice = await Device.findById(deviceId).select('+tokenHash');
    assert.equal(storedDevice.tokenHash, createHash('sha256').update(created.token).digest('hex'));
    assert.notEqual(storedDevice.tokenHash, created.token);

    const firstAssignment = await request(`/api/devices/${deviceId}/person`, 'PUT', adminToken, { personId });
    assert.equal(firstAssignment.status, 200);
    const firstAssignmentId = (await firstAssignment.json()).device.assignmentId;
    assert.match(firstAssignmentId, /^[0-9a-f]{24}$/);
    const sameAssignment = await request(`/api/devices/${deviceId}/person`, 'PUT', adminToken, { personId });
    assert.equal(sameAssignment.status, 200);
    assert.equal((await sameAssignment.json()).device.assignmentId, firstAssignmentId);
    const second = await request('/api/devices', 'POST', adminToken, { deviceId: 'stap-2', serialNumber: 'serijski-2' });
    const secondId = (await second.json()).device._id;
    assert.equal((await request(`/api/devices/${secondId}/person`, 'PUT', adminToken, { personId })).status, 409);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);
    assert.equal((await request(`/api/persons/${personId}`, 'GET', token)).status, 404);

    const grantBody = { userId: caregiver.id, personId, permissions: ['person:read'] };
    const grantResponse = await request('/api/access', 'POST', adminToken, grantBody);
    assert.equal(grantResponse.status, 201);
    const grantId = (await grantResponse.json()).record._id;
    assert.equal((await request('/api/access', 'POST', adminToken, grantBody)).status, 409);
    assert.equal((await request('/api/access', 'POST', token, grantBody)).status, 403);
    assert.equal((await request(`/api/persons/${personId}`, 'GET', token)).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);
    assert.equal((await request(`/api/persons/${personId}`, 'GET', otherToken)).status, 404);

    const consentBody = {
      userId: caregiver.id, personId, permissions: ['device:read'],
      notice: 'Dopuštam skrbniku pregled stanja uređaja.',
      evidenceReference: 'potpisani-obrazac-1', consentedAt: new Date().toISOString()
    };
    assert.equal((await request('/api/consents', 'POST', adminToken, consentBody)).status, 400);
    assert.equal((await request('/api/consents', 'POST', adminToken, {
      ...consentBody, attested: true, consentedAt: 'neispravno'
    })).status, 400);
    assert.equal((await request('/api/consents', 'POST', adminToken, {
      ...consentBody, attested: true, consentedAt: new Date(Date.now() + 60000).toISOString()
    })).status, 400);
    const consentResponse = await request('/api/consents', 'POST', adminToken, { ...consentBody, attested: true });
    assert.equal(consentResponse.status, 201);
    const consentId = (await consentResponse.json()).record._id;
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 200);
    assert.equal((await request('/api/access/' + grantId, 'DELETE', adminToken)).status, 200);
    assert.equal((await request(`/api/persons/${personId}`, 'GET', token)).status, 404);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 200);
    assert.equal((await request('/api/consents/' + consentId, 'DELETE', adminToken)).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);

    const secondGrant = await request('/api/access', 'POST', adminToken, {
      ...grantBody, permissions: ['person:read', 'device:read']
    });
    assert.equal(secondGrant.status, 201);
    const secondConsent = await request('/api/consents', 'POST', adminToken, {
      ...consentBody, permissions: ['person:read', 'device:read'], attested: true
    });
    const secondConsentId = (await secondConsent.json()).record._id;
    assert.equal(secondConsent.status, 201);
    assert.equal((await request('/api/consents/' + secondConsentId, 'DELETE', adminToken)).status, 200);
    assert.equal((await request(`/api/persons/${personId}`, 'GET', token)).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 200);
    assert.equal((await (await request('/api/persons', 'GET', token)).json()).persons.length, 1);
    assert.equal((await (await request('/api/devices', 'GET', token)).json()).devices.length, 1);
    assert.equal((await (await request('/api/devices', 'GET', otherToken)).json()).devices.length, 0);
    await Device.updateOne({ _id: deviceId }, { lastLocation: { latitude: 45, longitude: 16, timestamp: new Date() } });
    const visibleDevice = await (await request(`/api/devices/${deviceId}`, 'GET', token)).json();
    assert.equal(visibleDevice.device.lastLocation, undefined);
    assert.equal(visibleDevice.device.tokenHash, undefined);

    assert.equal((await request(`/api/persons/${personId}`, 'PATCH', adminToken, { isActive: false })).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);
    assert.equal((await (await request('/api/persons', 'GET', token)).json()).persons.length, 0);
    assert.equal((await request(`/api/persons/${personId}`, 'PATCH', adminToken, { isActive: true })).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'PATCH', adminToken, { isActive: false })).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);
    assert.equal((await request(`/api/devices/${deviceId}`, 'PATCH', adminToken, { isActive: true })).status, 200);

    const rotation = await request(`/api/devices/${deviceId}/rotate-token`, 'POST', adminToken);
    const rotated = await rotation.json();
    assert.equal(rotation.status, 200);
    assert.notEqual(rotated.token, created.token);
    assert.equal(rotated.device.tokenHash, undefined);
    const updated = await Device.findById(deviceId).select('+tokenHash');
    assert.equal(updated.tokenHash, createHash('sha256').update(rotated.token).digest('hex'));
    assert.equal((await request(`/api/devices/${deviceId}/person`, 'PUT', adminToken, { personId: null })).status, 200);
    assert.equal((await request(`/api/devices/${deviceId}`, 'GET', token)).status, 404);
    const simultaneousLinks = await Promise.all([
      request(`/api/devices/${deviceId}/person`, 'PUT', adminToken, { personId }),
      request(`/api/devices/${secondId}/person`, 'PUT', adminToken, { personId })
    ]);
    assert.deepEqual(simultaneousLinks.map((response) => response.status).sort(), [200, 409]);
    const successfulAssignment = simultaneousLinks.find((response) => response.status === 200);
    assert.notEqual((await successfulAssignment.json()).device.assignmentId, firstAssignmentId);
  } finally {
    if (server) await new Promise((resolve, reject) => server.close((error) => error ? reject(error) : resolve()));
    await mongoose.connection.dropDatabase();
    await mongoose.disconnect();
  }
});
