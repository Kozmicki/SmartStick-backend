const express = require('express');
const Device = require('../models/device');
const Location = require('../models/location');
const Notification = require('../models/notification');
const SensorReading = require('../models/sensor-reading');
const { NavigationSession } = require('../models/navigation-session');
const { validPoint, validRoute, simplifyRouteForDevice } = require('../services/navigation-providers');
const { checkNavigationArrivals, checkNavigationDepartures } = require('../services/navigation-arrivals');
const { permittedAlertRecipients } = require('../services/notification-recipients');
const { requireDeviceAuth } = require('../middleware/device-auth');
const { validText } = require('../utils/inputs');

const allowedFields = new Set(['location', 'batteryLevel', 'batterySource', 'firmwareVersion', 'sensors', 'alerts']);

function validLocation(location) {
  if (!location || typeof location !== 'object' || Array.isArray(location) ||
      Object.keys(location).some((key) => !['latitude', 'longitude', 'accuracy', 'speed', 'heading', 'timestamp', 'source'].includes(key)) ||
      (location.source !== undefined && !['device', 'simulation'].includes(location.source)) ||
      !validPoint(location)) return false;
  for (const key of ['accuracy', 'speed']) {
    if (location[key] !== undefined && (typeof location[key] !== 'number' || !Number.isFinite(location[key]) || location[key] < 0 || location[key] > 100000)) return false;
  }
  if (location.heading !== undefined && (typeof location.heading !== 'number' || !Number.isFinite(location.heading) || location.heading < 0 || location.heading > 360)) return false;
  if (location.timestamp !== undefined) {
    const timestamp = new Date(location.timestamp);
    if (typeof location.timestamp !== 'string' || Number.isNaN(timestamp.getTime()) || timestamp.getTime() > Date.now() + 60_000) return false;
  }
  return true;
}

function locationSourceFields(location) {
  const source = location.source ?? 'device';
  return {
    source,
    ...(source === 'simulation' ? { simulationKind: 'firmware_gps' } : {})
  };
}

function validSensors(sensors) {
  return Array.isArray(sensors) && sensors.length <= 16 && sensors.every((sensor) =>
    sensor && typeof sensor === 'object' && !Array.isArray(sensor) &&
    Object.keys(sensor).every((key) => ['type', 'value', 'unit', 'source'].includes(key)) &&
    typeof sensor.type === 'string' && /^[a-z][a-z0-9_]{0,39}$/.test(sensor.type) &&
    typeof sensor.value === 'number' && Number.isFinite(sensor.value) &&
    sensor.value >= -1_000_000 && sensor.value <= 1_000_000 &&
    (sensor.unit === undefined || (typeof sensor.unit === 'string' && sensor.unit.length <= 16)) &&
    (sensor.source === undefined || ['device', 'simulation'].includes(sensor.source))
  );
}

function validAlerts(alerts) {
  if (!Array.isArray(alerts) || alerts.length > 4) return false;
  const ids = new Set();
  return alerts.every((alert) => {
    if (!alert || typeof alert !== 'object' || Array.isArray(alert) ||
        Object.keys(alert).some((key) => !['type', 'eventId'].includes(key)) ||
        !['sos', 'fall'].includes(alert.type) ||
        typeof alert.eventId !== 'string' || !/^[A-Za-z0-9._:-]{1,100}$/.test(alert.eventId) ||
        ids.has(alert.eventId)) return false;
    ids.add(alert.eventId);
    return true;
  });
}

async function recordDeviceHeartbeat(device, updates = {}) {
  return Device.findOneAndUpdate(
    {
      _id: device._id,
      tokenHash: device.tokenHash,
      isActive: true,
      assignedPersonId: device.assignedPersonId
    },
    { $set: { status: 'online', lastSeen: new Date(), ...updates } },
    { returnDocument: 'after', runValidators: true }
  );
}

async function refreshDeviceHeartbeat(device, realtime) {
  const updatedDevice = await recordDeviceHeartbeat(device);
  if (updatedDevice && device.status !== updatedDevice.status) {
    await realtime?.publishDevice(device.assignedPersonId, updatedDevice);
  }
  return updatedDevice;
}

function createDeviceTelemetryRouter(realtime) {
  const router = express.Router();
  router.use(requireDeviceAuth);
  router.get('/config', async (req, res) => {
    const device = await refreshDeviceHeartbeat(req.device, realtime);
    if (!device) return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });
    res.set('Cache-Control', 'no-store').json({ configuration: device.configuration });
  });

  router.get('/status', async (req, res) => {
    const device = await refreshDeviceHeartbeat(req.device, realtime);
    if (!device) return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });
    res.set('Cache-Control', 'no-store').json({
      status: device.status,
      batteryLevel: device.batteryLevel ?? null,
      batterySource: device.batterySource ?? null,
      lastSeen: device.lastSeen,
      firmwareVersion: device.firmwareVersion ?? null
    });
  });

  router.get('/navigation/active', async (req, res) => {
    const device = await refreshDeviceHeartbeat(req.device, realtime);
    if (!device) return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });

    const session = await NavigationSession.findOne({
      personId: device.assignedPersonId,
      status: 'planned',
      expiresAt: { $gt: new Date() },
      'route.points.0': { $exists: true }
    }).sort({ createdAt: -1, _id: -1 }).select('_id status origin destination route createdAt').lean();

    res.set('Cache-Control', 'no-store');
    if (!session) return res.json({ session: null });
    if (!validPoint(session.origin?.point) || !validPoint(session.destination?.point) ||
        typeof session.destination?.label !== 'string' || !session.destination.label.trim() ||
        !validRoute(session.route)) {
      return res.status(502).json({ poruka: 'Pohranjena aktivna navigacijska ruta nije valjana.' });
    }
    const destination = session.destination.point;
    const lastPoint = session.route.points.at(-1);
    const needsDestination = lastPoint.latitude !== destination.latitude ||
      lastPoint.longitude !== destination.longitude;
    const route = simplifyRouteForDevice(session.route, needsDestination ? 511 : 512);
    if (!route) return res.status(422).json({ poruka: 'Ruta je previše složena za siguran prijenos na uređaj.' });
    if (needsDestination) {
      route.points = [...route.points, { latitude: destination.latitude, longitude: destination.longitude }];
    }

    return res.json({
      session: {
        id: String(session._id),
        status: session.status,
        origin: session.origin,
        destination: session.destination,
        route,
        createdAt: session.createdAt
      }
    });
  });

  router.post('/telemetry', async (req, res) => {
    const { device } = req;

    const body = req.body;
    if (!body || typeof body !== 'object' || Array.isArray(body) ||
        Object.keys(body).some((key) => !allowedFields.has(key)) ||
        !Object.keys(body).length ||
        (body.location !== undefined && !validLocation(body.location)) ||
        (body.batteryLevel !== undefined && (typeof body.batteryLevel !== 'number' || !Number.isInteger(body.batteryLevel) || body.batteryLevel < 0 || body.batteryLevel > 100)) ||
        (body.batterySource !== undefined && (body.batteryLevel === undefined || !['device', 'simulation'].includes(body.batterySource))) ||
        (body.firmwareVersion !== undefined && !validText(body.firmwareVersion)) ||
        (body.sensors !== undefined && (!validSensors(body.sensors) || body.sensors.length < 1)) ||
        (body.alerts !== undefined && (!validAlerts(body.alerts) || body.alerts.length < 1))) {
      return res.status(400).json({ poruka: 'Telemetrija uređaja nije valjana.' });
    }

    const receivedAt = new Date();
    const updatedDevice = await recordDeviceHeartbeat(device, {
      ...(body.batteryLevel === undefined ? {} : {
        batteryLevel: body.batteryLevel, batterySource: body.batterySource ?? 'device'
      }),
      ...(body.firmwareVersion === undefined ? {} : { firmwareVersion: body.firmwareVersion.trim() })
    });
    if (!updatedDevice) return res.status(401).json({ poruka: 'Autentifikacija uređaja nije valjana.' });

    if (body.location) {
      const sourceFields = locationSourceFields(body.location);
      const location = await Location.create({
        ...body.location,
        deviceId: device._id,
        personId: device.assignedPersonId,
        timestamp: body.location.timestamp ? new Date(body.location.timestamp) : receivedAt,
        ...sourceFields
      });
      await realtime?.publishLocation(device.assignedPersonId, {
        latitude: location.latitude,
        longitude: location.longitude,
        accuracy: location.accuracy,
        speed: location.speed,
        heading: location.heading,
        timestamp: location.timestamp,
        source: location.source
      });
      if (sourceFields.simulationKind === 'firmware_gps') {
        const activeSession = await NavigationSession.findOne({
          personId: device.assignedPersonId,
          status: 'planned',
          expiresAt: { $gt: new Date() },
          'route.points.0': { $exists: true }
        }).sort({ createdAt: -1, _id: -1 }).select('_id').lean();
        if (activeSession) {
          await checkNavigationDepartures(location, realtime, activeSession._id);
          await checkNavigationArrivals(location, realtime, activeSession._id);
        }
      } else {
        await checkNavigationDepartures(location, realtime);
        await checkNavigationArrivals(location, realtime);
      }
    }

    if (body.sensors) {
      const readings = await SensorReading.insertMany(body.sensors.map((sensor) => ({
        deviceId: device._id,
        personId: device.assignedPersonId,
        type: sensor.type,
        value: sensor.value,
        unit: sensor.unit,
        source: sensor.source ?? 'device',
        timestamp: receivedAt
      })));
      await realtime?.publishSensors(device.assignedPersonId, readings.map((reading) => ({
        type: reading.type, value: reading.value, unit: reading.unit, source: reading.source, timestamp: reading.timestamp
      })));
    }

    for (const alert of body.alerts || []) {
      const recipients = await permittedAlertRecipients(device.assignedPersonId);
      for (const recipient of recipients) {
        const sourceEventId = `${device._id}:${alert.eventId}`;
        if (await Notification.exists({ userId: recipient._id, deviceId: device._id, sourceEventId })) continue;
        let notification;
        try {
          notification = await Notification.create({
            userId: recipient._id,
            personId: device.assignedPersonId,
            deviceId: device._id,
            sourceEventId,
            type: alert.type,
            title: alert.type === 'sos' ? 'SOS signal uređaja' : 'Prijava mogućeg pada',
            message: alert.type === 'sos'
              ? 'Uređaj je poslao SOS signal. Provjerite stanje osobe.'
              : 'Uređaj je prijavio mogući pad. Provjerite stanje osobe.'
          });
        } catch (error) {
          if (error.code === 11000) continue;
          throw error;
        }
        const safeNotification = {
          _id: notification._id,
          type: notification.type,
          title: notification.title,
          message: notification.message,
          isRead: notification.isRead,
          createdAt: notification.createdAt
        };
        await realtime?.publishAlert(recipient._id, device.assignedPersonId, safeNotification);
      }
    }

    await realtime?.publishDevice(device.assignedPersonId, updatedDevice);
    res.set('Cache-Control', 'no-store').json({
      received: true,
      locationReceived: Boolean(body.location),
      sensorReadingsReceived: body.sensors?.length || 0,
      alertsReceived: body.alerts?.length || 0
    });
  });

  return router;
}

module.exports = {
  createDeviceTelemetryRouter,
  locationSourceFields,
  validLocation,
  validSensors,
  validAlerts
};
