const Notification = require('../models/notification');
const { NavigationSession, RETENTION_MS } = require('../models/navigation-session');
const Device = require('../models/device');
const Person = require('../models/person');
const { distanceToSegmentMeters } = require('./navigation-geometry');
const { validPoint } = require('./navigation-providers');
const { permittedAlertRecipients } = require('./notification-recipients');

const ARRIVAL_RADIUS_METERS = 50;
const MAX_ARRIVAL_LOCATION_AGE_MS = 30_000;
const DEPARTURE_DISTANCE_METERS = 20;
const ROUTE_CORRIDOR_METERS = 40;
const EARTH_RADIUS_METERS = 6371000;
const FIRMWARE_COORDINATE_ROUNDING_TOLERANCE = 0.000000051;

function freshArrivalTimestamp(timestamp, now) {
  if (!(timestamp instanceof Date)) return false;
  const age = now.getTime() - timestamp.getTime();
  return Number.isFinite(age) && age >= 0 && age <= MAX_ARRIVAL_LOCATION_AGE_MS;
}

function distanceMeters(from, to) {
  const fromLatitude = from.latitude * Math.PI / 180;
  const toLatitude = to.latitude * Math.PI / 180;
  const latitudeDifference = toLatitude - fromLatitude;
  const longitudeDifference = (to.longitude - from.longitude) * Math.PI / 180;
  const haversine = Math.sin(latitudeDifference / 2) ** 2 +
    Math.cos(fromLatitude) * Math.cos(toLatitude) * Math.sin(longitudeDifference / 2) ** 2;
  return 2 * EARTH_RADIUS_METERS * Math.atan2(Math.sqrt(haversine), Math.sqrt(1 - haversine));
}

async function getNotificationContext(location) {
  const [device, person] = await Promise.all([
    Device.findOne({ _id: location.deviceId, assignedPersonId: location.personId }).select('deviceId serialNumber'),
    Person.findById(location.personId).select('name surname')
  ]);
  if (!device || !person) throw new Error('Nije moguće pronaći uređaj i osobu za navigacijsku obavijest.');
  return { device, person };
}

async function sessionRecipients(session) {
  if (session.userId) return [{ _id: session.userId }];
  return permittedAlertRecipients(session.personId, [
    'person:read',
    'notification:read',
    'navigation:read'
  ]);
}

function routeDescription(device, person, session) {
  const origin = session.origin.label ||
    `${session.origin.point.latitude.toFixed(5)}, ${session.origin.point.longitude.toFixed(5)}`;
  return `Uređaj ${device.deviceId} (serijski broj ${device.serialNumber}); osoba ${person.name} ${person.surname}; ruta ${origin} → ${session.destination.label}.`;
}

async function checkNavigationDepartures(location, realtime, sessionId) {
  if (!location?.personId || !location.deviceId ||
      !Number.isFinite(location.latitude) || !Number.isFinite(location.longitude)) {
    throw new Error('Zapis lokacije nije valjan za provjeru polaska.');
  }

  const now = new Date();
  const sessions = await NavigationSession.find({
    ...(sessionId ? { _id: sessionId } : {}),
    personId: location.personId,
    status: 'planned',
    expiresAt: { $gt: now },
    'origin.timestamp': { $lte: location.timestamp },
    'route.points.1': { $exists: true },
    $or: [{ deviceId: { $exists: false } }, { deviceId: location.deviceId }]
  }).select('_id userId deviceId personId origin destination route.points');

  let context;
  let departureCount = 0;
  for (const session of sessions) {
    if (location.simulationKind === 'firmware_gps' && location.simulationRouteId !== undefined &&
        String(session._id) !== location.simulationRouteId.toLowerCase()) continue;
    if (location.simulationKind !== 'firmware_gps' &&
        distanceMeters(session.origin.point, location) < DEPARTURE_DISTANCE_METERS) continue;

    const routePoints = session.route.points;
    let onRoute = false;
    for (let index = 1; index < routePoints.length; index++) {
      if (distanceToSegmentMeters(location, routePoints[index - 1], routePoints[index]) <= ROUTE_CORRIDOR_METERS) {
        onRoute = true;
        break;
      }
    }
    if (!onRoute) continue;

    context ||= await getNotificationContext(location);
    const sourceEventId = `navigation-departure:${session._id}`;
    const recipients = await sessionRecipients(session);
    let notified = false;
    for (const recipient of recipients) {
      if (await Notification.exists({
        userId: recipient._id,
        deviceId: location.deviceId,
        sourceEventId
      })) continue;
      let notification;
      try {
        notification = await Notification.create({
          userId: recipient._id,
          personId: session.personId,
          deviceId: location.deviceId,
          sourceEventId,
          type: 'navigation_departure',
          title: location.simulationKind === 'firmware_gps'
            ? 'SIMULACIJA: Uređaj je krenuo prema odredištu'
            : 'Uređaj je krenuo prema odredištu',
          message: routeDescription(context.device, context.person, session)
        });
      } catch (error) {
        if (error.code === 11000) continue;
        throw error;
      }

      notified = true;
      await realtime?.publishAlert(recipient._id, session.personId, {
        _id: notification._id,
        type: notification.type,
        title: notification.title,
        message: notification.message,
        isRead: notification.isRead,
        createdAt: notification.createdAt
      });
    }
    if (notified) departureCount++;
  }

  return departureCount;
}

async function checkNavigationArrivals(location, realtime, sessionId) {
  if (!location?.personId || !location.deviceId ||
      !Number.isFinite(location.latitude) || !Number.isFinite(location.longitude)) {
    throw new Error('Zapis lokacije nije valjan za provjeru dolaska.');
  }

  const now = new Date();
  if (location.source !== 'simulation' && !freshArrivalTimestamp(location.timestamp, now)) return 0;
  const sessions = await NavigationSession.find({
    ...(sessionId ? { _id: sessionId } : {}),
    personId: location.personId,
    status: 'planned',
    expiresAt: { $gt: now },
    'route.points.1': { $exists: true },
    $or: [{ deviceId: { $exists: false } }, { deviceId: location.deviceId }]
  }).select('_id userId deviceId personId origin destination route.points');

  let context;
  let completedCount = 0;
  for (const session of sessions) {
    if (location.simulationKind === 'firmware_gps') {
      if (location.simulationRouteId !== undefined) {
        if (String(session._id) !== location.simulationRouteId.toLowerCase() ||
            location.simulationRouteComplete !== true) continue;
      } else if (session.route.points.length > 512) {
        continue;
      }
      const routeEnd = session.route.points.at(-1);
      if (!validPoint(routeEnd)) throw new Error('Završna točka simulirane rute nije valjana.');
      if (Math.abs(location.latitude - routeEnd.latitude) > FIRMWARE_COORDINATE_ROUNDING_TOLERANCE ||
          Math.abs(location.longitude - routeEnd.longitude) > FIRMWARE_COORDINATE_ROUNDING_TOLERANCE) continue;
    } else {
      const distance = distanceMeters(location, session.destination.point);
      if (location.source !== 'simulation') {
        if (!Number.isFinite(location.accuracy) || location.accuracy < 0 ||
            distance + location.accuracy > ARRIVAL_RADIUS_METERS) continue;
      } else if (distance > ARRIVAL_RADIUS_METERS) continue;
    }

    const sourceEventId = `navigation-arrival:${session._id}`;
    context ||= await getNotificationContext(location);
    const recipients = await sessionRecipients(session);
    const notifications = [];
    for (const recipient of recipients) {
      let notification = await Notification.findOne({
        userId: recipient._id,
        deviceId: location.deviceId,
        sourceEventId
      });
      let created = false;
      if (!notification) {
        try {
          notification = await Notification.create({
            userId: recipient._id,
            personId: session.personId,
            deviceId: location.deviceId,
            sourceEventId,
            type: 'navigation_arrival',
            title: location.simulationKind === 'firmware_gps'
              ? 'SIMULACIJA: Uređaj je stigao do kraja izračunate rute'
              : 'Uređaj je stigao na odredište',
            message: location.simulationKind === 'firmware_gps'
              ? `${routeDescription(context.device, context.person, session)} Kraj rute ne potvrđuje dolazak do adrese.`
              : routeDescription(context.device, context.person, session)
          });
          created = true;
        } catch (error) {
          if (error.code !== 11000) throw error;
          notification = await Notification.findOne({
            userId: recipient._id,
            deviceId: location.deviceId,
            sourceEventId
          });
          if (!notification) throw error;
        }
      }
      notifications.push({ recipientId: recipient._id, notification, created });
    }

    const finishedAt = new Date();
    const finished = await NavigationSession.findOneAndUpdate(
      { _id: session._id, status: 'planned', expiresAt: { $gt: finishedAt } },
      {
        $set: {
          status: 'finished',
          finishedAt,
          expiresAt: new Date(finishedAt.getTime() + RETENTION_MS)
        }
      },
      { returnDocument: 'after', runValidators: true }
    );
    if (!finished) {
      const createdIds = notifications.filter(({ created }) => created)
        .map(({ notification }) => notification._id);
      if (createdIds.length) await Notification.deleteMany({ _id: { $in: createdIds } });
      continue;
    }

    completedCount++;
    for (const { recipientId, notification } of notifications) {
      await realtime?.publishAlert(recipientId, finished.personId, {
        _id: notification._id,
        type: notification.type,
        title: notification.title,
        message: notification.message,
        isRead: notification.isRead,
        createdAt: notification.createdAt
      });
    }
  }

  return completedCount;
}

module.exports = {
  ARRIVAL_RADIUS_METERS,
  DEPARTURE_DISTANCE_METERS,
  ROUTE_CORRIDOR_METERS,
  freshArrivalTimestamp,
  checkNavigationArrivals,
  checkNavigationDepartures
};
