const Notification = require('../models/notification');
const { NavigationSession, RETENTION_MS } = require('../models/navigation-session');

const ARRIVAL_RADIUS_METERS = 50;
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
  }).select('_id userId personId destination');

  let completedCount = 0;
  for (const session of sessions) {
    if (distanceMeters(location, session.destination.point) > ARRIVAL_RADIUS_METERS) continue;

    const sourceEventId = `navigation-arrival:${session._id}`;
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
        message: `Odredište: ${session.destination.label}.`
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

module.exports = { ARRIVAL_RADIUS_METERS, checkNavigationArrivals };
