const express = require('express');
const Location = require('../models/location');
const Notification = require('../models/notification');
const SensorReading = require('../models/sensor-reading');
const { NavigationSession } = require('../models/navigation-session');
const { validPoint, validRoute } = require('../services/navigation-providers');
const { checkNavigationArrivals, checkNavigationDepartures } = require('../services/navigation-arrivals');
const { permittedAlertRecipients } = require('../services/notification-recipients');
const { recordDeviceHeartbeat } = require('../services/device-heartbeat');
const { alertActivityKey, recordSystemActivity } = require('../services/system-activity');
const { requireDeviceAuth } = require('../middleware/device-auth');
const { validId, validText } = require('../utils/inputs');

const allowedFields = new Set(['location', 'batteryLevel', 'batterySource', 'firmwareVersion', 'sensors', 'alerts']);
const DEVICE_ROUTE_PAGE_POINTS = 512;

function validLocation(location) {
  if (!location || typeof location !== 'object' || Array.isArray(location) ||
      Object.keys(location).some((key) => !['latitude', 'longitude', 'accuracy', 'speed', 'heading', 'timestamp', 'source', 'simulationRouteId', 'simulationRouteComplete'].includes(key)) ||
      (location.source !== undefined && !['device', 'simulation'].includes(location.source)) ||
      !validPoint(location)) return false;
  const hasRouteId = location.simulationRouteId !== undefined;
  const hasRouteComplete = location.simulationRouteComplete !== undefined;
  if (hasRouteId !== hasRouteComplete || (hasRouteId &&
      (location.source !== 'simulation' || typeof location.simulationRouteId !== 'string' ||
       !/^[0-9a-f]{24}$/i.test(location.simulationRouteId) ||
       typeof location.simulationRouteComplete !== 'boolean'))) return false;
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
        Object.keys(alert).some((key) => !['type', 'eventId', 'personId', 'assignmentId'].includes(key)) ||
        !['sos', 'fall'].includes(alert.type) ||
        (alert.personId !== undefined && (alert.type !== 'sos' || !validId(alert.personId))) ||
        (alert.assignmentId !== undefined && (alert.type !== 'sos' || !validId(alert.assignmentId))) ||
        typeof alert.eventId !== 'string' || !/^[A-Za-z0-9._:-]{1,100}$/.test(alert.eventId) ||
        ids.has(alert.eventId)) return false;
    ids.add(alert.eventId);
    return true;
  });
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
      assignedPersonId: String(device.assignedPersonId),
      assignmentId: device.assignmentId ? String(device.assignmentId) : null,
      batteryLevel: device.batteryLevel ?? null,
      batterySource: device.batterySource ?? null,
      lastSeen: device.lastSeen,
      firmwareVersion: device.firmwareVersion ?? null
    });
  });

  router.get('/navigation/active', async (req, res) => {
    const { offset, sessionId } = req.query;
    const paged = offset !== undefined;
    if (Object.keys(req.query).some((key) => !['offset', 'sessionId'].includes(key)) ||
        (!paged && sessionId !== undefined) ||
        (paged && (typeof offset !== 'string' || !/^(?:0|[1-9]\d{0,4})$/.test(offset))) ||
        (sessionId !== undefined && (typeof sessionId !== 'string' || !/^[0-9a-f]{24}$/i.test(sessionId))) ||
        (paged && Number(offset) > 0 && sessionId === undefined)) {
      return res.status(400).json({ code: 'INVALID_ROUTE_PAGE', poruka: 'Zahtjev za dio rute nije valjan.' });
    }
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
    if (sessionId !== undefined && sessionId.toLowerCase() !== String(session._id)) {
      return res.status(409).json({ code: 'ROUTE_CHANGED', poruka: 'Aktivna ruta je promijenjena; zatražite je od početka.' });
    }
    if (!validPoint(session.origin?.point) || !validPoint(session.destination?.point) ||
        typeof session.destination?.label !== 'string' || !session.destination.label.trim() ||
        !validRoute(session.route)) {
      return res.status(502).json({ poruka: 'Pohranjena aktivna navigacijska ruta nije valjana.' });
    }
    const totalPoints = session.route.points.length;
    if (!paged && totalPoints > DEVICE_ROUTE_PAGE_POINTS) {
      return res.status(422).json({
        code: 'ROUTE_PAGING_REQUIRED',
        poruka: 'Ruta je preduga za ovaj firmware; potreban je prijenos u dijelovima.'
      });
    }
    const start = paged ? Number(offset) : 0;
    if (start >= totalPoints - 1) {
      return res.status(400).json({ code: 'INVALID_ROUTE_PAGE', poruka: 'Početak dijela rute nije valjan.' });
    }
    const points = session.route.points.slice(start, start + DEVICE_ROUTE_PAGE_POINTS);
    const route = { ...session.route, points };
    const nextOffset = start + points.length < totalPoints ? start + points.length - 1 : null;

    return res.json({
      session: {
        id: String(session._id),
        status: session.status,
        origin: session.origin,
        destination: session.destination,
        route,
        ...(paged ? { page: { offset: start, totalPoints, nextOffset } } : {}),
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

    for (const alert of body.alerts || []) {
      if (alert.type !== 'sos') continue;
      if (alert.personId === undefined || alert.assignmentId === undefined) {
        return res.status(409).json({ code: 'SOS_PERSON_REQUIRED', poruka: 'Za SOS je potrebna potvrđena dodjela; događaj zadržite u uređaju.' });
      }
      if (alert.personId.toLowerCase() !== String(device.assignedPersonId) ||
          !device.assignmentId || alert.assignmentId.toLowerCase() !== String(device.assignmentId)) {
        return res.status(409).json({ code: 'SOS_ASSIGNMENT_CHANGED', poruka: 'Dodjela uređaja se promijenila; SOS zadržite u uređaju.' });
      }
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
          const progressLocation = {
            ...location.toObject(),
            simulationRouteId: body.location.simulationRouteId,
            simulationRouteComplete: body.location.simulationRouteComplete
          };
          await checkNavigationDepartures(progressLocation, realtime, activeSession._id);
          await checkNavigationArrivals(progressLocation, realtime, activeSession._id);
        }
      } else {
        await checkNavigationDepartures(location, realtime);
        const arrivalLocation = body.location.timestamp === undefined
          ? { ...location.toObject(), timestamp: undefined }
          : location;
        await checkNavigationArrivals(arrivalLocation, realtime);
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

    let alertsWithRecipients = 0;
    for (const alert of body.alerts || []) {
      const recipients = await permittedAlertRecipients(device.assignedPersonId);
      let hasStoredNotification = false;
      for (const recipient of recipients) {
        const sourceEventId = `${device._id}:${alert.eventId}`;
        const notificationKey = { userId: recipient._id, deviceId: device._id, sourceEventId };
        const existing = await Notification.findOne(notificationKey).select('personId type');
        if (existing) {
          if (String(existing.personId) !== String(device.assignedPersonId) || existing.type !== alert.type) {
            return res.status(409).json({ code: 'ALERT_EVENT_CONFLICT', poruka: 'Identifikator upozorenja već pripada drugom događaju.' });
          }
          hasStoredNotification = true;
          continue;
        }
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
          if (error.code === 11000) {
            const duplicate = await Notification.findOne(notificationKey).select('personId type');
            if (!duplicate) throw error;
            if (String(duplicate.personId) !== String(device.assignedPersonId) || duplicate.type !== alert.type) {
              return res.status(409).json({ code: 'ALERT_EVENT_CONFLICT', poruka: 'Identifikator upozorenja već pripada drugom događaju.' });
            }
            hasStoredNotification = true;
            continue;
          }
          throw error;
        }
        hasStoredNotification = true;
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
      await recordSystemActivity(alert.type, {
        deviceId: device._id,
        dedupeKey: alertActivityKey(device._id, alert.eventId)
      });
      if (hasStoredNotification) alertsWithRecipients++;
    }

    await realtime?.publishDevice(device.assignedPersonId, updatedDevice);
    res.set('Cache-Control', 'no-store').json({
      received: true,
      locationReceived: Boolean(body.location),
      sensorReadingsReceived: body.sensors?.length || 0,
      alertsReceived: body.alerts?.length || 0,
      alertsWithRecipients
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
