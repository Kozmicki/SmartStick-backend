const test = require('node:test');
const assert = require('node:assert/strict');
const http = require('node:http');
const { createHash, randomBytes } = require('node:crypto');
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
const { NavigationSession, RETENTION_MS } = require('../src/models/navigation-session');
const { validRoute } = require('../src/services/navigation-providers');
const { freshArrivalTimestamp } = require('../src/services/navigation-arrivals');

test('za dolazak prihvaća samo vrijeme GPS očitanja do 30 sekundi starosti', () => {
  const now = new Date('2026-01-01T12:00:30.000Z');
  assert.equal(freshArrivalTimestamp(new Date('2026-01-01T12:00:00.000Z'), now), true);
  assert.equal(freshArrivalTimestamp(new Date('2026-01-01T11:59:59.999Z'), now), false);
  assert.equal(freshArrivalTimestamp(new Date('2026-01-01T12:00:30.001Z'), now), false);
  assert.equal(freshArrivalTimestamp(new Date('invalid'), now), false);
  assert.equal(freshArrivalTimestamp(undefined, now), false);
});

function makeVoiceWav() {
  const dataLength = 3200;
  const audio = Buffer.alloc(44 + dataLength);
  audio.write('RIFF', 0);
  audio.writeUInt32LE(audio.length - 8, 4);
  audio.write('WAVEfmt ', 8);
  audio.writeUInt32LE(16, 16);
  audio.writeUInt16LE(1, 20);
  audio.writeUInt16LE(1, 22);
  audio.writeUInt32LE(16000, 24);
  audio.writeUInt32LE(32000, 28);
  audio.writeUInt16LE(2, 32);
  audio.writeUInt16LE(16, 34);
  audio.write('data', 36);
  audio.writeUInt32LE(dataLength, 40);
  return audio;
}

function encodeShape(points) {
  let previous = [0, 0];
  return points.map((point) => point.map((value, index) => {
    const current = Math.round(value * 1e6);
    let delta = current - previous[index];
    previous[index] = current;
    delta = delta < 0 ? -delta * 2 - 1 : delta * 2;
    let encoded = '';
    while (delta >= 32) {
      encoded += String.fromCharCode((delta % 32 | 32) + 63);
      delta = Math.floor(delta / 32);
    }
    return encoded + String.fromCharCode(delta + 63);
  }).join('')).join('');
}

test('validira geometriju i metapodatke navigacijske rute', () => {
  const route = {
    points: [{ latitude: 43.055, longitude: 17.43 }, { latitude: 43.056, longitude: 17.431 }],
    distanceMeters: 1200,
    durationSeconds: 600,
    calculatedAt: new Date()
  };
  assert.equal(validRoute(route), true);
  assert.equal(validRoute({ ...route, points: [{ latitude: 91, longitude: 17 }, route.points[1]] }), false);
  assert.equal(validRoute({ ...route, durationSeconds: Infinity }), false);
  assert.equal(validRoute({ ...route, calculatedAt: '2026-01-01T00:00:00.000Z' }), false);
});

test('navigacijske ovlasti, izolacija sesija, istek i lokalni servisi', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_test_${randomBytes(12).toString('hex')}`;
  const previousNominatim = process.env.NOMINATIM_URL;
  const previousValhalla = process.env.VALHALLA_URL;
  delete process.env.NOMINATIM_URL;
  delete process.env.VALHALLA_URL;
  let server;
  let provider;
  let connected = false;
  let providerMode = 'valid';
  let routeBody;
  let voiceTranscript = 'Odvedi me do Dvorane';
  let receivedVoiceAudio;
  try {
    await mongoose.connect(process.env.TEST_MONGODB_URI, { dbName: databaseName, serverSelectionTimeoutMS: 5000 });
    connected = true;
    await Promise.all([User, Session, Device, UserPersonAccess, Consent, Location, NavigationSession].map((model) => model.createIndexes()));
    await createInitialAdmin({ name: 'Ana', surname: 'Ivić', email: 'admin@example.com', password: 'sigurnalozinka123' });
    server = createApp({
      whisper: {
        enabled: true,
        async transcribe(audio) {
          receivedVoiceAudio = Buffer.from(audio);
          return voiceTranscript;
        }
      }
    }).listen(0, '127.0.0.1');
    await new Promise((resolve) => server.once('listening', resolve));
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (path, method = 'GET', token, body) => fetch(`${base}${path}`, {
      method,
      headers: { ...(token ? { authorization: `Bearer ${token}` } : {}), ...(body === undefined ? {} : { 'content-type': 'application/json' }) },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
    const requestVoice = (token, audio = makeVoiceWav()) => fetch(`${base}/api/device/voice-command`, {
      method: 'POST',
      headers: { ...(token ? { authorization: `Bearer ${token}` } : {}), 'content-type': 'audio/wav' },
      body: audio
    });
    const login = async (email, password) => {
      const response = await request('/api/auth/login', 'POST', null, { email, password });
      assert.equal(response.status, 200);
      return (await response.json()).token;
    };
    const adminToken = await login('admin@example.com', 'sigurnalozinka123');
    const createUser = async (email) => {
      const response = await request('/api/users', 'POST', adminToken, { name: 'Ivo', surname: 'Ivić', email, password: 'drugalozinka123' });
      assert.equal(response.status, 201);
      return (await response.json()).user;
    };
    const user = await createUser('nav@example.com');
    const other = await createUser('other@example.com');
    const limitedReader = await createUser('limited-nav@example.com');
    const userToken = await login('nav@example.com', 'drugalozinka123');
    const otherToken = await login('other@example.com', 'drugalozinka123');
    const limitedReaderToken = await login('limited-nav@example.com', 'drugalozinka123');
    const person = await Person.create({ name: 'Marko', surname: 'Marić' });
    const deviceToken = randomBytes(32).toString('base64url');
    const device = await Device.create({
      deviceId: 'navigacijski-test',
      serialNumber: 'nav-1',
      tokenHash: createHash('sha256').update(deviceToken).digest('hex'),
      assignedPersonId: person._id
    });
    await Location.create({ personId: person._id, deviceId: device._id, latitude: 43.055, longitude: 17.43, source: 'simulation', timestamp: new Date() });
    const personId = String(person._id);
    const destination = { label: 'Dvorana', point: { latitude: 43.056, longitude: 17.431 } };
    assert.equal((await request('/api/device/navigation/active')).status, 401);
    assert.deepEqual(await (await request('/api/device/navigation/active', 'GET', deviceToken)).json(), { session: null });
    const createGrant = async (userId, permissions) => {
      const response = await request('/api/access', 'POST', adminToken, { userId, personId, permissions });
      assert.equal(response.status, 201);
      return (await response.json()).record._id;
    };
    await createGrant(limitedReader.id, ['person:read', 'location:read']);
    let grantId = await createGrant(user.id, ['person:read', 'location:read']);
    assert.equal((await request(`/api/navigation/sessions?personId=${personId}`, 'GET', userToken)).status, 404);
    assert.deepEqual(await (await request(`/api/navigation/sessions/active?personId=${personId}`, 'GET', userToken)).json(), { session: null });
    assert.equal((await request('/api/navigation/sessions', 'POST', userToken, { personId, destination })).status, 404);
    assert.equal((await request(`/api/access/${grantId}`, 'DELETE', adminToken)).status, 200);
    grantId = await createGrant(user.id, ['person:read', 'location:read', 'navigation:read']);
    assert.equal((await request(`/api/navigation/sessions?personId=${personId}`, 'GET', userToken)).status, 200);
    assert.equal((await request('/api/navigation/sessions', 'POST', userToken, { personId, destination })).status, 404);
    assert.equal((await request(`/api/access/${grantId}`, 'DELETE', adminToken)).status, 200);
    grantId = await createGrant(user.id, [
      'person:read', 'location:read', 'navigation:read', 'navigation:write', 'notification:read'
    ]);
    await createGrant(other.id, [
      'person:read', 'location:read', 'navigation:read', 'navigation:write', 'notification:read'
    ]);

    const services = await (await request('/api/navigation/services', 'GET', userToken)).json();
    assert.deepEqual(services, { nominatimConfigured: false, valhallaConfigured: false });
    assert.equal((await request('/api/navigation/geocode', 'POST', userToken, { personId, query: 'Dvorana' })).status, 503);
    const before = Date.now();
    const created = await request('/api/navigation/sessions', 'POST', userToken, {
      personId, originLabel: 'Polazište testa', destination
    });
    assert.equal(created.status, 201);
    const session = (await created.json()).session;
    assert.equal(session.status, 'draft');
    assert.equal(session.origin.label, 'Polazište testa');
    assert.equal(session.origin.source, 'simulation');
    assert.equal(session.route, undefined);
    assert.ok(new Date(session.expiresAt).getTime() >= before + RETENTION_MS);
    assert.ok(new Date(session.expiresAt).getTime() <= Date.now() + RETENTION_MS);
    assert.equal((await request(`/api/navigation/sessions/${session._id}`, 'GET', otherToken)).status, 404);
    assert.equal((await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken)).status, 503);
    assert.equal((await NavigationSession.findById(session._id)).status, 'draft');
    assert.equal((await request('/api/navigation/sessions', 'POST', userToken, {
      personId, destination: { ...destination, point: { latitude: 91, longitude: 1 } }
    })).status, 400);

    process.env.NOMINATIM_URL = 'https://example.com';
    process.env.VALHALLA_URL = 'http://example.com';
    assert.equal((await request('/api/navigation/geocode', 'POST', userToken, { personId, query: 'Dvorana' })).status, 503);
    assert.equal((await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken)).status, 503);

    provider = http.createServer(async (req, res) => {
      if (providerMode === 'redirect') {
        res.writeHead(302, { location: 'http://example.com/' });
        return res.end();
      }
      res.setHeader('content-type', 'application/json');
      if (req.url.startsWith('/search?')) {
        return res.end(JSON.stringify(providerMode === 'ambiguous'
          ? [
            { lat: '43.056', lon: '17.431', display_name: 'Dvorana, Ploče' },
            { lat: '43.057', lon: '17.432', display_name: 'Druga dvorana, Ploče' }
          ]
          : [{ lat: '43.056', lon: '17.431', display_name: 'Dvorana, Ploče' }]));
      }
      let raw = '';
      for await (const chunk of req) raw += chunk;
      routeBody = JSON.parse(raw);
      return res.end(JSON.stringify({ trip: { summary: { length: 1.2, time: 600 }, legs: [{ shape: providerMode === 'invalid' ? '!' : encodeShape([[43.055, 17.43], [43.056, 17.431]]) }] } }));
    }).listen(0, '127.0.0.1');
    await new Promise((resolve) => provider.once('listening', resolve));
    process.env.NOMINATIM_URL = `http://127.0.0.1:${provider.address().port}`;
    process.env.VALHALLA_URL = process.env.NOMINATIM_URL;
    const results = await (await request('/api/navigation/geocode', 'POST', userToken, { personId, query: 'Dvorana' })).json();
    assert.deepEqual(results.results[0], { latitude: 43.056, longitude: 17.431, label: 'Dvorana, Ploče' });
    providerMode = 'redirect';
    assert.equal((await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken)).status, 503);
    providerMode = 'invalid';
    assert.equal((await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken)).status, 502);
    providerMode = 'valid';
    const planned = await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken);
    assert.equal(planned.status, 200);
    const plannedSession = (await planned.json()).session;
    assert.equal(plannedSession.status, 'planned');
    assert.deepEqual(plannedSession.route.points, [{ latitude: 43.055, longitude: 17.43 }, { latitude: 43.056, longitude: 17.431 }]);
    assert.equal(plannedSession.route.distanceMeters, 1200);
    assert.equal(routeBody.costing, 'pedestrian');
    const activeRoute = await (await request(`/api/navigation/sessions/active?personId=${personId}`, 'GET', userToken)).json();
    assert.equal(String(activeRoute.session._id), String(session._id));
    assert.deepEqual(activeRoute.session.route.points, plannedSession.route.points);
    assert.deepEqual(await (await request(`/api/navigation/sessions/active?personId=${personId}`, 'GET', otherToken)).json(), { session: null });
    const deviceActiveResponse = await request('/api/device/navigation/active', 'GET', deviceToken);
    assert.equal(deviceActiveResponse.status, 200);
    assert.equal(deviceActiveResponse.headers.get('cache-control'), 'no-store');
    const deviceActiveRoute = (await deviceActiveResponse.json()).session;
    assert.equal(deviceActiveRoute.id, String(session._id));
    assert.equal(deviceActiveRoute.status, 'planned');
    assert.deepEqual(deviceActiveRoute.route.points, plannedSession.route.points);
    assert.equal(deviceActiveRoute.userId, undefined);

    const denseRouteSession = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: plannedSession.origin,
      destination: plannedSession.destination,
      status: 'planned',
      route: {
        points: Array.from({ length: 1024 }, (_, index) => ({
          latitude: 43.055 + index * 0.000001,
          longitude: 17.43 + (index % 2) * 0.000001
        })),
        distanceMeters: 1200,
        durationSeconds: 600,
        calculatedAt: new Date()
      }
    });
    const legacyRoute = await request('/api/device/navigation/active', 'GET', deviceToken);
    assert.equal(legacyRoute.status, 422);
    assert.equal((await legacyRoute.json()).code, 'ROUTE_PAGING_REQUIRED');
    const routeId = String(denseRouteSession._id);
    const expectedPoints = denseRouteSession.route.points.map(({ latitude, longitude }) => ({ latitude, longitude }));
    const pages = [];
    for (const offset of [0, 511, 1022]) {
      const response = await request(
        `/api/device/navigation/active?offset=${offset}&sessionId=${routeId}`, 'GET', deviceToken
      );
      assert.equal(response.status, 200);
      const { session: page } = await response.json();
      assert.equal(page.id, routeId);
      assert.deepEqual(page.page, {
        offset, totalPoints: 1024, nextOffset: offset === 1022 ? null : offset + 511
      });
      assert.deepEqual(page.route.points, expectedPoints.slice(offset, offset + 512));
      pages.push(page.route.points);
    }
    assert.deepEqual([...pages[0], ...pages[1].slice(1), ...pages[2].slice(1)], expectedPoints);
    for (const query of ['offset=-1', 'offset=1', `offset=1023&sessionId=${routeId}`, 'offset=0&sessionId=no']) {
      assert.equal((await request(`/api/device/navigation/active?${query}`, 'GET', deviceToken)).status, 400);
    }
    const changedRoute = await request(
      `/api/device/navigation/active?offset=0&sessionId=${session._id}`, 'GET', deviceToken
    );
    assert.equal(changedRoute.status, 409);
    assert.equal((await changedRoute.json()).code, 'ROUTE_CHANGED');
    const departureEventId = `navigation-departure:${routeId}`;
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...expectedPoints[0], source: 'simulation',
        simulationRouteId: String(session._id), simulationRouteComplete: false }
    })).status, 200);
    assert.equal(await Notification.countDocuments({ sourceEventId: departureEventId }), 0);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...expectedPoints[0], source: 'simulation',
        simulationRouteId: routeId, simulationRouteComplete: false }
    })).status, 200);
    assert.equal(await Notification.countDocuments({ sourceEventId: departureEventId }), 1);
    const simulatedEnd = { ...expectedPoints.at(-1), source: 'simulation' };
    for (const progress of [
      {},
      { simulationRouteId: routeId, simulationRouteComplete: false },
      { simulationRouteId: String(session._id), simulationRouteComplete: true }
    ]) {
      assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
        location: { ...simulatedEnd, ...progress }
      })).status, 200);
      assert.equal((await NavigationSession.findById(denseRouteSession._id)).status, 'planned');
    }
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...simulatedEnd, simulationRouteId: routeId, simulationRouteComplete: true }
    })).status, 200);
    assert.equal((await NavigationSession.findById(denseRouteSession._id)).status, 'finished');
    await NavigationSession.deleteOne({ _id: denseRouteSession._id });

    const otherSessionResponse = await request('/api/navigation/sessions', 'POST', otherToken, { personId, destination });
    assert.equal(otherSessionResponse.status, 201);
    const otherSession = (await otherSessionResponse.json()).session;
    const otherPlannedResponse = await request(`/api/navigation/sessions/${otherSession._id}/route`, 'POST', otherToken);
    assert.equal(otherPlannedResponse.status, 200);
    const latestDeviceRoute = await (await request('/api/device/navigation/active', 'GET', deviceToken)).json();
    assert.equal(latestDeviceRoute.session.id, String(otherSession._id));
    assert.equal((await request(`/api/navigation/sessions/${otherSession._id}/finish`, 'POST', otherToken)).status, 200);
    const previousDeviceRoute = await (await request('/api/device/navigation/active', 'GET', deviceToken)).json();
    assert.equal(previousDeviceRoute.session.id, String(session._id));

    const listed = await (await request(`/api/navigation/sessions?personId=${personId}`, 'GET', userToken)).json();
    assert.equal(listed.sessions[0].route.points, undefined);
    assert.equal((await request(`/api/navigation/sessions/${session._id}/route`, 'POST', userToken)).status, 409);

    const finished = await (await request(`/api/navigation/sessions/${session._id}/finish`, 'POST', userToken)).json();
    assert.equal(finished.session.status, 'finished');
    assert.deepEqual(await (await request(`/api/navigation/sessions/active?personId=${personId}`, 'GET', userToken)).json(), { session: null });
    assert.deepEqual(await (await request('/api/device/navigation/active', 'GET', deviceToken)).json(), { session: null });
    assert.equal(new Date(finished.session.expiresAt).getTime() - new Date(finished.session.finishedAt).getTime(), RETENTION_MS);
    assert.equal((await request(`/api/access/${grantId}`, 'DELETE', adminToken)).status, 200);
    assert.equal((await request(`/api/navigation/sessions/${session._id}`, 'GET', userToken)).status, 404);
    assert.equal((await request(`/api/navigation/sessions/${session._id}`, 'DELETE', userToken)).status, 404);
    await createGrant(user.id, [
      'person:read', 'location:read', 'navigation:read', 'navigation:write', 'notification:read'
    ]);
    await NavigationSession.updateOne({ _id: session._id }, { expiresAt: new Date(Date.now() - 1000) });
    assert.equal((await request(`/api/navigation/sessions/${session._id}`, 'GET', userToken)).status, 404);
    const expiredList = await (await request(`/api/navigation/sessions?personId=${personId}`, 'GET', userToken)).json();
    assert.equal(expiredList.sessions.length, 0);

    assert.equal((await requestVoice(null)).status, 401);
    voiceTranscript = 'Odvedime do Dvorane';
    providerMode = 'ambiguous';
    const ambiguousVoice = await requestVoice(deviceToken);
    assert.equal(ambiguousVoice.status, 409);
    assert.equal((await ambiguousVoice.json()).code, 'DESTINATION_AMBIGUOUS');
    assert.equal(await NavigationSession.countDocuments({ deviceId: device._id }), 0);

    voiceTranscript = 'Sutra će padati kiša.';
    const unrecognizedVoice = await requestVoice(deviceToken);
    assert.equal(unrecognizedVoice.status, 422);
    assert.equal((await unrecognizedVoice.json()).code, 'DESTINATION_COMMAND_NOT_RECOGNIZED');
    assert.equal(await NavigationSession.countDocuments({ deviceId: device._id }), 0);

    voiceTranscript = 'Molim te, nemoj me odvesti do Dvorane';
    const negatedVoice = await requestVoice(deviceToken);
    assert.equal(negatedVoice.status, 422);
    assert.equal((await negatedVoice.json()).code, 'DESTINATION_COMMAND_NOT_RECOGNIZED');
    assert.equal(await NavigationSession.countDocuments({ deviceId: device._id }), 0);

    voiceTranscript = 'Molim te, možeš li me odvesti do Dvorane?';
    providerMode = 'valid';
    const createdByVoice = await requestVoice(deviceToken);
    assert.equal(createdByVoice.status, 201);
    const voiceResult = await createdByVoice.json();
    assert.equal(voiceResult.transcript, voiceTranscript);
    assert.equal(voiceResult.destinationQuery, 'Dvorane');
    assert.equal(receivedVoiceAudio.length, 3244);
    const voiceSession = await NavigationSession.findById(voiceResult.session.id);
    assert.equal(String(voiceSession.deviceId), String(device._id));
    assert.equal(voiceSession.userId, undefined);
    assert.equal(voiceSession.status, 'planned');

    for (const token of [userToken, otherToken]) {
      const visibleSessions = await (await request(
        `/api/navigation/sessions?personId=${personId}`, 'GET', token
      )).json();
      assert.ok(visibleSessions.sessions.some((item) => String(item._id) === String(voiceSession._id)));
      assert.equal((await request(
        `/api/navigation/sessions/${voiceSession._id}`, 'GET', token
      )).status, 200);
    }
    assert.equal((await request(
      `/api/navigation/sessions?personId=${personId}`, 'GET', limitedReaderToken
    )).status, 404);
    assert.deepEqual(await (await request(
      `/api/navigation/sessions/active?personId=${personId}`, 'GET', limitedReaderToken
    )).json(), { session: null });
    assert.equal((await request(
      `/api/navigation/sessions/${voiceSession._id}`, 'GET', limitedReaderToken
    )).status, 404);

    const activeVoiceRoute = await (await request(
      '/api/device/navigation/active', 'GET', deviceToken
    )).json();
    assert.equal(activeVoiceRoute.session.id, String(voiceSession._id));

    const arrivalResponse = await request('/api/device/telemetry', 'POST', deviceToken, {
      location: {
        latitude: 43.056,
        longitude: 17.431,
        accuracy: 5,
        speed: 0,
        heading: 0,
        timestamp: new Date().toISOString(),
        source: 'device'
      }
    });
    assert.equal(arrivalResponse.status, 200);
    assert.equal((await NavigationSession.findById(voiceSession._id)).status, 'finished');
    const voiceArrivalNotifications = await Notification.find({
      personId,
      sourceEventId: `navigation-arrival:${voiceSession._id}`
    });
    assert.equal(voiceArrivalNotifications.length, 2);
    assert.deepEqual(
      new Set(voiceArrivalNotifications.map((item) => String(item.userId))),
      new Set([String(user.id), String(other.id)])
    );

    const indexes = await NavigationSession.collection.indexes();
    assert.ok(indexes.some((index) => index.key.expiresAt === 1 && index.expireAfterSeconds === 0));
  } finally {
    if (server) await new Promise((resolve) => server.close(resolve));
    if (provider) await new Promise((resolve) => provider.close(resolve));
    if (connected) {
      await mongoose.connection.dropDatabase();
      await mongoose.disconnect();
    }
    if (previousNominatim === undefined) delete process.env.NOMINATIM_URL;
    else process.env.NOMINATIM_URL = previousNominatim;
    if (previousValhalla === undefined) delete process.env.VALHALLA_URL;
    else process.env.VALHALLA_URL = previousValhalla;
  }
});
