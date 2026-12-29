const test = require('node:test');
const assert = require('node:assert/strict');
const { EventEmitter } = require('node:events');
const { createHash, randomBytes } = require('node:crypto');
const { createServer } = require('node:http');
const mongoose = require('mongoose');
const { io: createSocket } = require('socket.io-client');
const { createApp } = require('../src/app');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');
const { createRealtime, DEVICE_OFFLINE_AFTER_MS } = require('../src/services/realtime');
const { watchSimulatedLocations } = require('../src/services/simulated-location-events');
const User = require('../src/models/user');
const Session = require('../src/models/session');
const Person = require('../src/models/person');
const Device = require('../src/models/device');
const UserPersonAccess = require('../src/models/user-person-access');
const Consent = require('../src/models/consent');
const Location = require('../src/models/location');
const Notification = require('../src/models/notification');
const SensorReading = require('../src/models/sensor-reading');
const { NavigationSession } = require('../src/models/navigation-session');
const { SystemActivity } = require('../src/models/system-activity');

async function connectedSocket(url, token, headers = {}) {
  const socket = createSocket(url, {
    autoConnect: false,
    forceNew: true,
    reconnection: false,
    timeout: 5000,
    transports: ['websocket'],
    extraHeaders: { Cookie: `smartstick_user_session=${token}`, ...headers }
  });
  await new Promise((resolve, reject) => {
    socket.once('connect', resolve);
    socket.once('connect_error', reject);
    socket.connect();
  });
  return socket;
}

async function rejectedSocket(url, token, headers = {}) {
  const socket = createSocket(url, {
    autoConnect: false,
    forceNew: true,
    reconnection: false,
    timeout: 3000,
    transports: ['websocket'],
    extraHeaders: { Cookie: `smartstick_user_session=${token}`, ...headers }
  });
  try {
    const error = await new Promise((resolve) => {
      socket.once('connect', () => resolve(null));
      socket.once('connect_error', resolve);
      socket.connect();
    });
    assert.ok(error instanceof Error, 'Realtime veza trebala je biti odbijena.');
  } finally {
    socket.disconnect();
  }
}

function nextEvent(socket, event, timeout = 5000) {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => {
      socket.off(event, onEvent);
      reject(new Error(`Isteklo je čekanje događaja ${event}.`));
    }, timeout);
    function onEvent(data) {
      clearTimeout(timer);
      resolve(data);
    }
    socket.once(event, onEvent);
  });
}

test('telemetrija uređaja, dopuštene realtime sobe i SOS/pad obavijesti', {
  skip: !process.env.TEST_MONGODB_URI && 'Za integracijski test postavite TEST_MONGODB_URI'
}, async () => {
  const databaseName = `smartstick_realtime_${randomBytes(12).toString('hex')}`;
  let server;
  let realtime;
  let connected = false;
  const sockets = [];
  try {
    await mongoose.connect(process.env.TEST_MONGODB_URI, {
      dbName: databaseName,
      serverSelectionTimeoutMS: 5000
    });
    connected = true;
    await Promise.all([
      User, Session, Person, Device, UserPersonAccess, Consent, Location,
      Notification, SensorReading, NavigationSession, SystemActivity
    ].map((model) => model.createIndexes()));
    await createInitialAdmin({
      name: 'Ana', surname: 'Ivić', email: 'admin@example.com', password: 'sigurnalozinka123'
    });
    const admin = await User.findOne({ email: 'admin@example.com' });

    server = createServer();
    realtime = createRealtime();
    server.on('request', createApp({ realtime }));
    realtime.attach(server);
    await new Promise((resolve, reject) => {
      server.once('listening', resolve);
      server.once('error', reject);
      server.listen(0, '127.0.0.1');
    });
    const base = `http://127.0.0.1:${server.address().port}`;
    const request = (path, method, token, body) => fetch(`${base}${path}`, {
      method,
      headers: {
        ...(token ? { authorization: `Bearer ${token}` } : {}),
        ...(body === undefined ? {} : { 'content-type': 'application/json' })
      },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
    const login = async (email, password) => {
      const response = await request('/api/auth/login', 'POST', null, { email, password });
      assert.equal(response.status, 200);
      return (await response.json()).token;
    };
    const adminToken = await login('admin@example.com', 'sigurnalozinka123');
    const createdUser = await request('/api/users', 'POST', adminToken, {
      name: 'Ivo', surname: 'Ivić', email: 'skrbnik@example.com', password: 'drugalozinka123'
    });
    assert.equal(createdUser.status, 201);
    const user = (await createdUser.json()).user;
    const userToken = await login('skrbnik@example.com', 'drugalozinka123');
    const outsiderResponse = await request('/api/users', 'POST', adminToken, {
      name: 'Drugi', surname: 'Korisnik', email: 'drugi@example.com', password: 'trecalozinka123'
    });
    assert.equal(outsiderResponse.status, 201);
    const outsiderToken = await login('drugi@example.com', 'trecalozinka123');

    const person = await Person.create({ name: 'Marko', surname: 'Marić' });
    const deviceToken = randomBytes(32).toString('base64url');
    const device = await Device.create({
      deviceId: 'realtime-test',
      serialNumber: 'realtime-test',
      tokenHash: createHash('sha256').update(deviceToken).digest('hex'),
      assignedPersonId: person._id,
      assignmentId: new mongoose.Types.ObjectId()
    });
    assert.equal((await request('/api/device/config', 'GET', null)).status, 401);
    const defaultConfiguration = await request('/api/device/config', 'GET', deviceToken);
    assert.equal(defaultConfiguration.status, 200);
    assert.deepEqual((await defaultConfiguration.json()).configuration, {
      telemetryIntervalSeconds: 30,
      gpsIntervalSeconds: 30,
      sensorIntervalSeconds: 60
    });
    assert.equal(await SystemActivity.countDocuments({ type: 'device_online', deviceId: device._id }), 1);
    const deviceStatus = await request('/api/device/status', 'GET', deviceToken);
    assert.equal(deviceStatus.status, 200);
    const deviceStatusBody = await deviceStatus.json();
    assert.equal(deviceStatusBody.status, 'online');
    assert.equal(deviceStatusBody.assignedPersonId, String(person._id));
    assert.equal(deviceStatusBody.assignmentId, String(device.assignmentId));
    const changedConfiguration = await request(`/api/devices/${device.id}/config`, 'PATCH', adminToken, {
      telemetryIntervalSeconds: 45,
      gpsIntervalSeconds: 60,
      sensorIntervalSeconds: 90
    });
    assert.equal(changedConfiguration.status, 200);
    assert.deepEqual((await changedConfiguration.json()).configuration, {
      telemetryIntervalSeconds: 45,
      gpsIntervalSeconds: 60,
      sensorIntervalSeconds: 90
    });
    assert.equal((await request(`/api/devices/${device.id}/config`, 'PATCH', userToken, {
      telemetryIntervalSeconds: 30
    })).status, 403);
    assert.equal((await request(`/api/devices/${device.id}/config`, 'PATCH', adminToken, {
      telemetryIntervalSeconds: 70
    })).status, 400);
    await UserPersonAccess.create({
      userId: user.id,
      personId: person._id,
      permissions: ['person:read', 'device:read', 'location:read', 'sensor:read'],
      grantedBy: admin.id
    });
    await Consent.create({
      userId: user.id,
      personId: person._id,
      permissions: ['notification:read'],
      grantedBy: admin.id,
      attested: true,
      notice: 'Privola za obavijesti o SOS događajima.',
      evidenceReference: 'test-privola',
      consentedAt: new Date()
    });

    await rejectedSocket(base, userToken, { Origin: 'https://neovlasteni.example' });
    await rejectedSocket(base, adminToken);
    const caregiver = await connectedSocket(base, userToken);
    sockets.push(caregiver);
    const noAccess = await connectedSocket(base, outsiderToken);
    sockets.push(noAccess);
    const personId = String(person._id);
    const joined = await noAccess.timeout(3000).emitWithAck('person:subscribe', {
      personId, channels: ['location', 'device', 'sensor']
    });
    assert.deepEqual(joined, { ok: true, subscribed: [] });
    const subscribed = await caregiver.timeout(3000).emitWithAck('person:subscribe', {
      personId, channels: ['location', 'device', 'sensor']
    });
    assert.deepEqual(subscribed, { ok: true, subscribed: ['location', 'device', 'sensor'] });

    const payload = {
      location: { latitude: 43.05315, longitude: 17.4332, accuracy: 8, speed: 10 },
      batteryLevel: 82,
      sensors: [{ type: 'heart_rate', value: 76, unit: 'bpm' }],
      alerts: [{ type: 'sos', eventId: 'sos-0000000000000001', personId: String(person._id), assignmentId: String(device.assignmentId) }]
    };
    const locationEvent = nextEvent(caregiver, 'location:update');
    const deviceEvent = nextEvent(caregiver, 'device:update');
    const sensorEvent = nextEvent(caregiver, 'sensor:update');
    const alertEvent = nextEvent(caregiver, 'alert:new');
    const telemetry = await request('/api/device/telemetry', 'POST', deviceToken, payload);
    assert.equal(telemetry.status, 200);
    assert.deepEqual(await telemetry.json(), {
      received: true, locationReceived: true, sensorReadingsReceived: 1, alertsReceived: 1,
      alertsWithRecipients: 1
    });
    const [locationUpdate, deviceUpdate, sensorUpdate, alertUpdate] = await Promise.all([
      locationEvent, deviceEvent, sensorEvent, alertEvent
    ]);
    assert.equal(locationUpdate.location.source, 'device');
    assert.equal(locationUpdate.location.speed, 10);
    assert.equal(deviceUpdate.status, 'online');
    assert.equal(deviceUpdate.batteryLevel, 82);
    assert.deepEqual(sensorUpdate.sensors.map(({ type, value, unit }) => ({ type, value, unit })), [
      { type: 'heart_rate', value: 76, unit: 'bpm' }
    ]);
    assert.equal(alertUpdate.notification.type, 'sos');
    assert.equal(await Notification.countDocuments({ userId: user.id, sourceEventId: `${device._id}:sos-0000000000000001` }), 1);

    const simulatedSensorEvent = nextEvent(caregiver, 'sensor:update');
    const simulatedBatteryEvent = nextEvent(caregiver, 'device:update');
    const simulatedSensors = await request('/api/device/telemetry', 'POST', deviceToken, {
      batteryLevel: 80,
      batterySource: 'simulation',
      firmwareVersion: '0.1.0',
      sensors: [
        { type: 'gps_status', value: 1, source: 'simulation' },
        { type: 'battery_temperature', value: 28, unit: 'C', source: 'simulation' },
        { type: 'obstacle_status', value: 0, source: 'simulation' }
      ]
    });
    assert.equal(simulatedSensors.status, 200);
    const [sensorSimulationUpdate, batterySimulationUpdate] = await Promise.all([
      simulatedSensorEvent, simulatedBatteryEvent
    ]);
    assert.deepEqual(sensorSimulationUpdate.sensors.map(({ type, value, source }) => ({ type, value, source })), [
      { type: 'gps_status', value: 1, source: 'simulation' },
      { type: 'battery_temperature', value: 28, source: 'simulation' },
      { type: 'obstacle_status', value: 0, source: 'simulation' }
    ]);
    assert.equal(batterySimulationUpdate.batterySource, 'simulation');
    const storedSensor = await SensorReading.findOne({ deviceId: device._id, type: 'battery_temperature' });
    assert.equal(storedSensor.source, 'simulation');
    const storedDevice = await Device.findById(device._id);
    assert.equal(storedDevice.batteryLevel, 80);
    assert.equal(storedDevice.batterySource, 'simulation');
    assert.equal(storedDevice.firmwareVersion, '0.1.0');
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      batterySource: 'simulation'
    })).status, 400);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      batteryLevel: 80, batterySource: 'unknown'
    })).status, 400);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      batteryLevel: 82
    })).status, 200);
    assert.equal((await Device.findById(device._id)).batterySource, 'device');

    const deviceDeparturePoint = { latitude: 43.0534, longitude: 17.4332 };
    const deviceArrivalDestination = { latitude: 43.054, longitude: 17.4332 };
    const deviceArrivalSession = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: { label: 'Polazište testa', point: payload.location, timestamp: new Date(), source: 'device' },
      destination: { point: deviceArrivalDestination, label: 'Odredište za provjeru dolaska' },
      status: 'planned',
      route: {
        points: [payload.location, deviceDeparturePoint, deviceArrivalDestination],
        distanceMeters: 100,
        durationSeconds: 60,
        calculatedAt: new Date()
      }
    });
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...deviceArrivalDestination, source: 'not-a-source' }
    })).status, 400);

    const outsideArrivalRadius = await request('/api/device/telemetry', 'POST', deviceToken, { location: payload.location });
    assert.equal(outsideArrivalRadius.status, 200);
    assert.equal((await NavigationSession.findById(deviceArrivalSession._id)).status, 'planned');
    assert.equal(await Notification.countDocuments({ userId: user.id, type: 'navigation_arrival' }), 0);
    assert.equal(await Notification.countDocuments({ userId: user.id, type: 'navigation_departure' }), 0);

    const departureAlertEvent = nextEvent(caregiver, 'alert:new');
    const departed = await request('/api/device/telemetry', 'POST', deviceToken, { location: deviceDeparturePoint });
    assert.equal(departed.status, 200);
    const departureAlert = await departureAlertEvent;
    assert.equal(departureAlert.notification.type, 'navigation_departure');
    assert.equal(departureAlert.notification.title, 'Uređaj je krenuo prema odredištu');
    assert.equal(departureAlert.notification.message,
      'Uređaj realtime-test (serijski broj realtime-test); osoba Marko Marić; ruta Polazište testa → Odredište za provjeru dolaska.');
    assert.equal((await NavigationSession.findById(deviceArrivalSession._id)).status, 'planned');
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: device._id, sourceEventId: `navigation-departure:${deviceArrivalSession._id}`
    }), 1);
    const duplicateDeparture = await request('/api/device/telemetry', 'POST', deviceToken, { location: deviceDeparturePoint });
    assert.equal(duplicateDeparture.status, 200);
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: device._id, sourceEventId: `navigation-departure:${deviceArrivalSession._id}`
    }), 1);

    const beforeMissingTimestamp = new Date();
    const missingTimestamp = await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...deviceArrivalDestination, accuracy: 5 }
    });
    assert.equal(missingTimestamp.status, 200);
    assert.equal((await missingTimestamp.json()).locationReceived, true);
    const storedWithoutTimestamp = await Location.findOne({
      deviceId: device._id, ...deviceArrivalDestination, accuracy: 5
    });
    assert.ok(storedWithoutTimestamp.timestamp >= beforeMissingTimestamp);
    assert.equal((await NavigationSession.findById(deviceArrivalSession._id)).status, 'planned');
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: device._id, sourceEventId: `navigation-arrival:${deviceArrivalSession._id}`
    }), 0);

    for (const location of [
      { ...deviceArrivalDestination, timestamp: new Date().toISOString() },
      { ...deviceArrivalDestination, accuracy: 50.001, timestamp: new Date().toISOString() },
      { latitude: deviceArrivalDestination.latitude - 0.00036,
        longitude: deviceArrivalDestination.longitude, accuracy: 15, timestamp: new Date().toISOString() },
      { ...deviceArrivalDestination, accuracy: 5, timestamp: new Date(Date.now() - 31_000).toISOString() },
      { ...deviceArrivalDestination, accuracy: 5, timestamp: new Date(Date.now() + 30_000).toISOString() }
    ]) {
      assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, { location })).status, 200);
      assert.equal((await NavigationSession.findById(deviceArrivalSession._id)).status, 'planned');
      assert.equal(await Notification.countDocuments({
        userId: user.id, deviceId: device._id, sourceEventId: `navigation-arrival:${deviceArrivalSession._id}`
      }), 0);
    }
    const arrivalAlertEvent = nextEvent(caregiver, 'alert:new');
    const arrivalLocationEvent = nextEvent(caregiver, 'location:update');
    const accurateArrival = {
      latitude: deviceArrivalDestination.latitude - 0.00036,
      longitude: deviceArrivalDestination.longitude,
      accuracy: 5,
      timestamp: new Date().toISOString()
    };
    const arrived = await request('/api/device/telemetry', 'POST', deviceToken, {
      location: accurateArrival
    });
    assert.equal(arrived.status, 200);
    const [arrivalAlert, arrivalLocation] = await Promise.all([arrivalAlertEvent, arrivalLocationEvent]);
    assert.equal(arrivalAlert.notification.type, 'navigation_arrival');
    assert.equal(arrivalAlert.notification.title, 'Uređaj je stigao na odredište');
    assert.equal(arrivalAlert.notification.message,
      'Uređaj realtime-test (serijski broj realtime-test); osoba Marko Marić; ruta Polazište testa → Odredište za provjeru dolaska.');
    assert.equal(arrivalLocation.location.latitude, accurateArrival.latitude);
    assert.equal((await NavigationSession.findById(deviceArrivalSession._id)).status, 'finished');
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: device._id, sourceEventId: `navigation-arrival:${deviceArrivalSession._id}`
    }), 1);

    const boundarySession = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: { point: payload.location, timestamp: new Date(), source: 'device' },
      destination: { point: deviceArrivalDestination, label: 'Granica dolaska' },
      status: 'planned',
      route: {
        points: [payload.location, deviceArrivalDestination],
        distanceMeters: 100,
        durationSeconds: 60,
        calculatedAt: new Date()
      }
    });
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...deviceArrivalDestination, accuracy: 50, timestamp: new Date().toISOString() }
    })).status, 200);
    assert.equal((await NavigationSession.findById(boundarySession._id)).status, 'finished');
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: device._id, sourceEventId: `navigation-arrival:${boundarySession._id}`
    }), 1);

    const disconnectedRoute = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: {
        point: { latitude: 43.05, longitude: 17.4332 },
        timestamp: new Date(), source: 'device'
      },
      destination: {
        point: { latitude: 43.0535, longitude: 17.4332 },
        label: 'Odredište bez potvrđenog spoja'
      },
      status: 'planned',
      route: {
        points: [
          { latitude: 43.0515, longitude: 17.4332 },
          { latitude: 43.052, longitude: 17.4332 }
        ],
        distanceMeters: 56,
        durationSeconds: 60,
        calculatedAt: new Date()
      }
    });
    for (const latitude of [43.05075, 43.05275]) {
      assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
        location: { latitude, longitude: 17.4332, source: 'device' }
      })).status, 200);
      assert.equal(await Notification.countDocuments({
        userId: user.id, sourceEventId: `navigation-departure:${disconnectedRoute._id}`
      }), 0);
    }
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { latitude: 43.05175, longitude: 17.4332, source: 'device' }
    })).status, 200);
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-departure:${disconnectedRoute._id}`
    }), 1);
    await NavigationSession.deleteOne({ _id: disconnectedRoute._id });

    const simulatedRouteEnd = { latitude: 43.054000034, longitude: 17.4332 };
    const roundedRouteEnd = { latitude: 43.054, longitude: 17.4332 };
    const simulatedDeviceDestination = { latitude: 43.054100034, longitude: 17.4332 };
    const roundedDeviceDestination = { latitude: 43.0541, longitude: 17.4332 };
    const simulatedSessionData = {
      userId: user.id,
      personId: person._id,
      origin: { label: 'Polazište simulacije', point: payload.location, timestamp: new Date(), source: 'simulation' },
      destination: { point: simulatedDeviceDestination, label: 'Odredište simulacije' },
      status: 'planned',
      route: {
        points: [payload.location, simulatedRouteEnd],
        distanceMeters: 100,
        durationSeconds: 60,
        calculatedAt: new Date()
      }
    };
    const olderSession = await NavigationSession.create(simulatedSessionData);
    const simulatedDeviceSession = await NavigationSession.create(simulatedSessionData);
    const simulatedDeviceLocationEvent = nextEvent(caregiver, 'location:update');
    const simulatedDeviceDepartureEvent = nextEvent(caregiver, 'alert:new');
    const simulatedDeviceStart = await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...payload.location, source: 'simulation' }
    });
    assert.equal(simulatedDeviceStart.status, 200);
    const [simulationUpdate, simulationDeparture] = await Promise.all([
      simulatedDeviceLocationEvent, simulatedDeviceDepartureEvent
    ]);
    assert.equal(simulationUpdate.location.source, 'simulation');
    assert.equal(simulationDeparture.notification.type, 'navigation_departure');
    assert.match(simulationDeparture.notification.title, /^SIMULACIJA:/);
    const storedDeviceSimulation = await Location.findOne({
      deviceId: device._id,
      source: 'simulation',
      latitude: payload.location.latitude,
      longitude: payload.location.longitude
    });
    assert.equal(storedDeviceSimulation.simulationKind, 'firmware_gps');
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-departure:${olderSession._id}`
    }), 0);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...roundedDeviceDestination, source: 'simulation' }
    })).status, 200);
    assert.equal((await NavigationSession.findById(simulatedDeviceSession._id)).status, 'planned');
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-departure:${simulatedDeviceSession._id}`
    }), 1);
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-arrival:${simulatedDeviceSession._id}`
    }), 0);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { latitude: 43.0540001, longitude: 17.4332, source: 'simulation' }
    })).status, 200);
    assert.equal((await NavigationSession.findById(simulatedDeviceSession._id)).status, 'planned');
    const simulatedDeviceArrivalEvent = nextEvent(caregiver, 'alert:new');
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...roundedRouteEnd, source: 'simulation' }
    })).status, 200);
    const simulationArrival = await simulatedDeviceArrivalEvent;
    assert.equal(simulationArrival.notification.type, 'navigation_arrival');
    assert.equal(simulationArrival.notification.title, 'SIMULACIJA: Uređaj je stigao do kraja izračunate rute');
    assert.match(simulationArrival.notification.message, /Kraj rute ne potvrđuje dolazak do adrese/);
    assert.equal((await NavigationSession.findById(simulatedDeviceSession._id)).status, 'finished');
    assert.equal((await NavigationSession.findById(olderSession._id)).status, 'planned');
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-arrival:${simulatedDeviceSession._id}`
    }), 1);
    await NavigationSession.deleteOne({ _id: olderSession._id });
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { ...roundedRouteEnd, source: 'simulation' }
    })).status, 200);
    assert.equal(await Notification.countDocuments({
      userId: user.id, sourceEventId: `navigation-arrival:${simulatedDeviceSession._id}`
    }), 1);

    const changeStream = new EventEmitter();
    changeStream.close = async () => {};
    let changePipeline;
    const simulatedWatcher = watchSimulatedLocations({
      watch(pipeline) {
        changePipeline = pipeline;
        return changeStream;
      }
    }, realtime);
    assert.deepEqual(changePipeline, [{
      $match: {
        operationType: 'insert',
        'fullDocument.source': 'simulation',
        'fullDocument.simulationKind': { $ne: 'firmware_gps' }
      }
    }]);
    const simulatedDestination = { latitude: 43.054, longitude: 17.432 };
    const simulatedArrivalSession = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: { label: 'Polazište simulacije', point: simulatedDestination, timestamp: new Date(), source: 'simulation' },
      destination: { point: simulatedDestination, label: 'Simulirano odredište' },
      status: 'planned',
      route: {
        points: [{ latitude: 43.053, longitude: 17.431 }, simulatedDestination],
        distanceMeters: 150,
        durationSeconds: 90,
        calculatedAt: new Date()
      }
    });
    const simulatedLocationEvent = nextEvent(caregiver, 'location:update');
    const simulatedArrivalEvent = nextEvent(caregiver, 'alert:new');
    changeStream.emit('change', {
      operationType: 'insert',
      fullDocument: {
        deviceId: device._id,
        personId: person._id,
        latitude: simulatedDestination.latitude,
        longitude: simulatedDestination.longitude,
        timestamp: new Date(),
        source: 'simulation'
      }
    });
    const [simulatedUpdate, simulatedArrival] = await Promise.all([simulatedLocationEvent, simulatedArrivalEvent]);
    assert.equal(simulatedUpdate.location.source, 'simulation');
    assert.equal(simulatedUpdate.location.latitude, simulatedDestination.latitude);
    assert.equal(simulatedArrival.notification.type, 'navigation_arrival');
    assert.equal(simulatedArrival.notification.message,
      'Uređaj realtime-test (serijski broj realtime-test); osoba Marko Marić; ruta Polazište simulacije → Simulirano odredište.');
    assert.equal((await NavigationSession.findById(simulatedArrivalSession._id)).status, 'finished');

    const simulatedDepartureOrigin = { latitude: 43.052, longitude: 17.431 };
    const simulatedDeparturePoint = { latitude: 43.0523, longitude: 17.43115 };
    const simulatedDepartureDestination = { latitude: 43.054, longitude: 17.432 };
    const simulatedDepartureSession = await NavigationSession.create({
      userId: user.id,
      personId: person._id,
      origin: { label: 'Polazište simulacije', point: simulatedDepartureOrigin, timestamp: new Date(), source: 'simulation' },
      destination: { point: simulatedDepartureDestination, label: 'Simulirano odredište polaska' },
      status: 'planned',
      route: {
        points: [simulatedDepartureOrigin, simulatedDepartureDestination],
        distanceMeters: 250,
        durationSeconds: 150,
        calculatedAt: new Date()
      }
    });
    const simulatedDepartureAlertEvent = nextEvent(caregiver, 'alert:new');
    changeStream.emit('change', {
      operationType: 'insert',
      fullDocument: {
        deviceId: device._id,
        personId: person._id,
        latitude: simulatedDeparturePoint.latitude,
        longitude: simulatedDeparturePoint.longitude,
        timestamp: new Date(),
        source: 'simulation'
      }
    });
    const simulatedDepartureAlert = await simulatedDepartureAlertEvent;
    assert.equal(simulatedDepartureAlert.notification.type, 'navigation_departure');
    assert.equal(simulatedDepartureAlert.notification.message,
      'Uređaj realtime-test (serijski broj realtime-test); osoba Marko Marić; ruta Polazište simulacije → Simulirano odredište polaska.');
    assert.equal((await NavigationSession.findById(simulatedDepartureSession._id)).status, 'planned');
    await simulatedWatcher.close();

    const duplicate = await request('/api/device/telemetry', 'POST', deviceToken, {
      alerts: [{ type: 'sos', eventId: 'sos-0000000000000001', personId: String(person._id), assignmentId: String(device.assignmentId) }]
    });
    assert.equal(duplicate.status, 200);
    assert.equal((await duplicate.json()).alertsWithRecipients, 1);
    assert.equal(await Notification.countDocuments({ userId: user.id, sourceEventId: `${device._id}:sos-0000000000000001` }), 1);
    assert.equal(await SystemActivity.countDocuments({ type: 'sos', deviceId: device._id }), 1);
    const conflictingAlert = await request('/api/device/telemetry', 'POST', deviceToken, {
      alerts: [{ type: 'fall', eventId: 'sos-0000000000000001' }]
    });
    assert.equal(conflictingAlert.status, 409);
    assert.equal((await conflictingAlert.json()).code, 'ALERT_EVENT_CONFLICT');
    assert.equal(await SystemActivity.countDocuments({ type: 'fall', deviceId: device._id }), 0);
    const mixedAlerts = await request('/api/device/telemetry', 'POST', deviceToken, {
      alerts: [
        { type: 'sos', eventId: 'sos-0000000000000001', personId: String(person._id), assignmentId: String(device.assignmentId) },
        { type: 'fall', eventId: 'fall-mixed-test' }
      ]
    });
    assert.equal(mixedAlerts.status, 200);
    const mixedAlertsResult = await mixedAlerts.json();
    assert.equal(mixedAlertsResult.alertsReceived, 2);
    assert.equal(mixedAlertsResult.alertsWithRecipients, 2);
    const unassignedPerson = await Person.create({ name: 'Test', surname: 'Bezovlasti' });
    const isolatedToken = randomBytes(32).toString('base64url');
    const isolatedDevice = await Device.create({
      deviceId: 'bez-skrbnika',
      serialNumber: 'bez-skrbnika',
      tokenHash: createHash('sha256').update(isolatedToken).digest('hex'),
      assignedPersonId: unassignedPerson._id,
      assignmentId: new mongoose.Types.ObjectId()
    });
    assert.equal((await request('/api/device/telemetry', 'POST', isolatedToken, {
      alerts: [{ type: 'fall', eventId: 'fall-without-recipients' }]
    })).status, 200);
    assert.equal(await Notification.countDocuments({ deviceId: isolatedDevice._id }), 0);
    assert.equal(await SystemActivity.countDocuments({ type: 'fall', deviceId: isolatedDevice._id }), 1);

    const legacySos = await request('/api/device/telemetry', 'POST', isolatedToken, {
      alerts: [{ type: 'sos', eventId: 'sos-legacy' }]
    });
    assert.equal(legacySos.status, 409);
    assert.equal((await legacySos.json()).code, 'SOS_PERSON_REQUIRED');
    const partiallyBound = await request('/api/device/telemetry', 'POST', isolatedToken, {
      alerts: [{ type: 'sos', eventId: 'sos-legacy', personId: String(unassignedPerson._id) }]
    });
    assert.equal(partiallyBound.status, 409);
    assert.equal((await partiallyBound.json()).code, 'SOS_PERSON_REQUIRED');
    const sosWithoutRecipient = {
      alerts: [{
        type: 'sos', eventId: 'sos-0000000000000001',
        personId: String(unassignedPerson._id), assignmentId: String(isolatedDevice.assignmentId)
      }]
    };
    await Device.updateOne({ _id: isolatedDevice._id }, { $unset: { assignmentId: 1 } });
    const statusWithoutAssignment = await request('/api/device/status', 'GET', isolatedToken);
    assert.equal(statusWithoutAssignment.status, 200);
    assert.equal((await statusWithoutAssignment.json()).assignmentId, null);
    const missingAssignment = await request('/api/device/telemetry', 'POST', isolatedToken, sosWithoutRecipient);
    assert.equal(missingAssignment.status, 409);
    assert.equal((await missingAssignment.json()).code, 'SOS_ASSIGNMENT_CHANGED');
    await Device.updateOne({ _id: isolatedDevice._id }, { $set: { assignmentId: isolatedDevice.assignmentId } });
    const beforeGrant = await request('/api/device/telemetry', 'POST', isolatedToken, {
      alerts: [...sosWithoutRecipient.alerts, { type: 'fall', eventId: 'fall-mixed-no-recipient' }]
    });
    assert.equal(beforeGrant.status, 200);
    const beforeGrantResult = await beforeGrant.json();
    assert.equal(beforeGrantResult.alertsReceived, 2);
    assert.equal(beforeGrantResult.alertsWithRecipients, 0);
    assert.equal(await Notification.countDocuments({ deviceId: isolatedDevice._id }), 0);
    await UserPersonAccess.create({
      userId: user.id,
      personId: unassignedPerson._id,
      permissions: ['person:read', 'notification:read'],
      grantedBy: admin.id
    });
    const afterGrant = await request('/api/device/telemetry', 'POST', isolatedToken, sosWithoutRecipient);
    assert.equal(afterGrant.status, 200);
    assert.equal((await afterGrant.json()).alertsWithRecipients, 1);
    const afterGrantDuplicate = await request('/api/device/telemetry', 'POST', isolatedToken, sosWithoutRecipient);
    assert.equal(afterGrantDuplicate.status, 200);
    assert.equal((await afterGrantDuplicate.json()).alertsWithRecipients, 1);
    assert.equal(await Notification.countDocuments({
      userId: user.id, personId: unassignedPerson._id, deviceId: isolatedDevice._id, type: 'sos'
    }), 1);
    assert.equal(await SystemActivity.countDocuments({ type: 'sos', deviceId: isolatedDevice._id }), 1);
    const newPerson = await Person.create({ name: 'Test', surname: 'Novaosoba' });
    await UserPersonAccess.create({
      userId: user.id,
      personId: newPerson._id,
      permissions: ['person:read', 'notification:read'],
      grantedBy: admin.id
    });
    await Device.updateOne({ _id: isolatedDevice._id }, {
      assignedPersonId: newPerson._id, assignmentId: new mongoose.Types.ObjectId()
    });
    const reassignedConflict = await request('/api/device/telemetry', 'POST', isolatedToken, sosWithoutRecipient);
    assert.equal(reassignedConflict.status, 409);
    assert.equal((await reassignedConflict.json()).code, 'SOS_ASSIGNMENT_CHANGED');
    assert.equal(await Notification.countDocuments({
      userId: user.id, deviceId: isolatedDevice._id, type: 'sos'
    }), 1);
    await Device.updateOne({ _id: isolatedDevice._id }, {
      assignedPersonId: unassignedPerson._id, assignmentId: new mongoose.Types.ObjectId()
    });
    const returnedAssignment = await request('/api/device/telemetry', 'POST', isolatedToken, sosWithoutRecipient);
    assert.equal(returnedAssignment.status, 409);
    assert.equal((await returnedAssignment.json()).code, 'SOS_ASSIGNMENT_CHANGED');

    const sensorHistory = await request(`/api/sensors?personId=${personId}`, 'GET', userToken);
    assert.equal(sensorHistory.status, 200);
    const historyReadings = (await sensorHistory.json()).readings;
    assert.ok(historyReadings.some((reading) => reading.type === 'heart_rate' && reading.value === 76));
    for (const type of ['gps_status', 'battery_temperature', 'obstacle_status']) {
      assert.ok(historyReadings.some((reading) => reading.type === type && reading.source === 'simulation'));
    }
    const hiddenSourceId = await request('/api/notifications', 'GET', userToken);
    assert.equal(hiddenSourceId.status, 200);
    assert.equal((await hiddenSourceId.json()).notifications[0].sourceEventId, undefined);
    assert.equal((await request('/api/device/telemetry', 'POST', userToken, { batteryLevel: 25 })).status, 401);
    assert.equal((await request('/api/device/telemetry', 'POST', deviceToken, { batteryLevel: 101 })).status, 400);

    const stale = new Date(Date.now() - DEVICE_OFFLINE_AFTER_MS - 1000);
    await Device.updateOne({ _id: device._id }, { status: 'online', lastSeen: stale });
    const offlineEvent = nextEvent(caregiver, 'device:update');
    await realtime.sweepOfflineDevices();
    assert.equal((await offlineEvent).status, 'offline');
    assert.equal((await Device.findById(device._id)).status, 'offline');
    assert.equal(await SystemActivity.countDocuments({ type: 'device_offline', deviceId: device._id }), 1);
    await realtime.sweepOfflineDevices();
    assert.equal(await SystemActivity.countDocuments({ type: 'device_offline', deviceId: device._id }), 1);

    await UserPersonAccess.updateOne(
      { userId: user.id, personId: person._id },
      { $set: { permissions: ['person:read', 'device:read', 'sensor:read'] } }
    );
    const revokedLocationEvent = nextEvent(caregiver, 'location:update', 250);
    const afterRevocation = await request('/api/device/telemetry', 'POST', deviceToken, {
      location: { latitude: 43.054, longitude: 17.434 }
    });
    assert.equal(afterRevocation.status, 200);
    assert.equal(await SystemActivity.countDocuments({ type: 'device_online', deviceId: device._id }), 2);
    await assert.rejects(revokedLocationEvent, /Isteklo je čekanje/);
    assert.equal((await realtime.io.in(`person:${personId}:location`).fetchSockets()).length, 0);

    const indexes = await SensorReading.collection.indexes();
    assert.ok(indexes.some((index) => index.key.createdAt === 1 && index.expireAfterSeconds === 604800));
  } finally {
    for (const socket of sockets) socket.disconnect();
    if (realtime) await realtime.close();
    else if (server?.listening) await new Promise((resolve) => server.close(resolve));
    if (connected) {
      await mongoose.connection.dropDatabase();
      await mongoose.disconnect();
    }
  }
});
