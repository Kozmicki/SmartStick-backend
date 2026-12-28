const Notification = require('../models/notification');
const { NavigationSession, RETENTION_MS } = require('../models/navigation-session');
const Device = require('../models/device');
const Person = require('../models/person');

const ARRIVAL_RADIUS_METERS = 50;
const DEPARTURE_DISTANCE_METERS = 20;
const ROUTE_CORRIDOR_METERS = 40;
const EARTH_RADIUS_METERS = 6371000;

function distanceMeters(from, to) {
  const fromLatitude = from.latitude * Math.PI / 180;
  const toLatitude = to.latitude * Math.PI / 180;
  const latitudeDifference = toLatitude - fromLatitude;
  const longitudeDifference = (to.longitude - from.longitude) * Math.PI / 180;
  const haversine = Math.sin(latitudeDifference / 2) ** 2 +
    Math.cos(fromLatitude) * Math.cos(toLatitude) * Math.sin(longitudeDifference / 2) ** 2;
  return 2 * EARTH_RADIUS_METERS * Math.atan2(Math.sqrt(haversine), Math.sqrt(1 - haversine));
}

function distanceToSegmentMeters(point, from, to) {
  const latitudeScale = 111320;
  const longitudeScale = latitudeScale * Math.cos(point.latitude * Math.PI / 180);
  const fromX = (from.longitude - point.longitude) * longitudeScale;
  const fromY = (from.latitude - point.latitude) * latitudeScale;
  const segmentX = (to.longitude - from.longitude) * longitudeScale;
  const segmentY = (to.latitude - from.latitude) * latitudeScale;
  const segmentLengthSquared = segmentX ** 2 + segmentY ** 2;
  const fraction = segmentLengthSquared
    ? Math.max(0, Math.min(1, -(fromX * segmentX + fromY * segmentY) / segmentLengthSquared))
    : 0;
  return Math.hypot(fromX + fraction * segmentX, fromY + fraction * segmentY);
}

async function getNotificationContext(location) {
  const [device, person] = await Promise.all([
    Device.findOne({ _id: location.deviceId, assignedPersonId: location.personId }).select('deviceId serialNumber'),
    Person.findById(location.personId).select('name surname')
  ]);
  if (!device || !person) throw new Error('Nije moguće pronaći uređaj i osobu za navigacijsku obavijest.');
  return { device, person };
}

function routeDescription(device, person, session) {
  const origin = session.origin.label ||
    `${session.origin.point.latitude.toFixed(5)}, ${session.origin.point.longitude.toFixed(5)}`;
  return `Uređaj ${device.deviceId} (serijski broj ${device.serialNumber}); osoba ${person.name} ${person.surname}; ruta ${origin} → ${session.destination.label}.`;
}

async function checkNavigationDepartures(location, realtime) {
  if (!location?.personId || !location.deviceId ||
      !Number.isFinite(location.latitude) || !Number.isFinite(location.longitude)) {
    throw new Error('Zapis lokacije nije valjan za provjeru polaska.');
  }

  const now = new Date();
  const sessions = await NavigationSession.find({
    personId: location.personId,
    status: 'planned',
    expiresAt: { $gt: now },
    'origin.timestamp': { $lte: location.timestamp },
    'route.points.1': { $exists: true }
  }).select('_id userId personId origin destination route.points');

  let context;
  let departureCount = 0;
  for (const session of sessions) {
    if (distanceMeters(session.origin.point, location) < DEPARTURE_DISTANCE_METERS) continue;

    const routePoints = [session.origin.point, ...session.route.points, session.destination.point];
    let onRoute = false;
    for (let index = 1; index < routePoints.length; index++) {
      if (distanceToSegmentMeters(location, routePoints[index - 1], routePoints[index]) <= ROUTE_CORRIDOR_METERS) {
        onRoute = true;
        break;
      }
    }
    if (!onRoute) continue;

    const sourceEventId = `navigation-departure:${session._id}`;
    if (await Notification.exists({ userId: session.userId, deviceId: location.deviceId, sourceEventId })) continue;
    context ||= await getNotificationContext(location);
    let notification;
    try {
      notification = await Notification.create({
        userId: session.userId,
        personId: session.personId,
        deviceId: location.deviceId,
        sourceEventId,
        type: 'navigation_departure',
        title: 'Uređaj je krenuo prema odredištu',
        message: routeDescription(context.device, context.person, session)
      });
    } catch (error) {
      if (error.code === 11000) continue;
      throw error;
    }

    departureCount++;
    await realtime?.publishAlert(session.userId, session.personId, {
      _id: notification._id,
      type: notification.type,
      title: notification.title,
      message: notification.message,
      isRead: notification.isRead,
      createdAt: notification.createdAt
    });
  }

  return departureCount;
}

async function checkNavigationArrivals(location, realtime) {
  if (!location?.personId || !location.deviceId ||
      !Number.isFinite(location.latitude) || !Number.isFinite(location.longitude)) {
    throw new Error('Zapis lokacije nije valjan za provjeru dolaska.');
  }

  const now = new Date();
  const sessions = await NavigationSession.find({
    personId: location.personId,
    status: 'planned',
    expiresAt: { $gt: now },
    'route.points.1': { $exists: true }
  }).select('_id userId personId origin destination');

  let context;
  let completedCount = 0;
  for (const session of sessions) {
    if (distanceMeters(location, session.destination.point) > ARRIVAL_RADIUS_METERS) continue;

    const sourceEventId = `navigation-arrival:${session._id}`;
    context ||= await getNotificationContext(location);
    let notification;
    let notificationCreated = false;
    try {
      notification = await Notification.create({
        userId: session.userId,
        personId: session.personId,
        deviceId: location.deviceId,
        sourceEventId,
        type: 'navigation_arrival',
        title: 'Uređaj je stigao na odredište',
        message: routeDescription(context.device, context.person, session)
      });
      notificationCreated = true;
    } catch (error) {
      if (error.code !== 11000) throw error;
      notification = await Notification.findOne({
        userId: session.userId,
        deviceId: location.deviceId,
        sourceEventId
      });
      if (!notification) throw error;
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
      if (notificationCreated) await Notification.deleteOne({ _id: notification._id });
      continue;
    }

    completedCount++;
    await realtime?.publishAlert(finished.userId, finished.personId, {
      _id: notification._id,
      type: notification.type,
      title: notification.title,
      message: notification.message,
      isRead: notification.isRead,
      createdAt: notification.createdAt
    });
  }

  return completedCount;
}

module.exports = {
  ARRIVAL_RADIUS_METERS,
  DEPARTURE_DISTANCE_METERS,
  ROUTE_CORRIDOR_METERS,
  checkNavigationArrivals,
  checkNavigationDepartures
};
