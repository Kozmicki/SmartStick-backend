const { Server } = require('socket.io');
const cookie = require('cookie');
const authService = require('./auth');
const { canReadPerson } = require('./person-access');
const Device = require('../models/device');
const { recordSystemActivity } = require('./system-activity');

const DEVICE_OFFLINE_AFTER_MS = 2 * 60 * 1000;
const DEVICE_STATUS_INTERVAL_MS = 30 * 1000;
const CHANNELS = {
  location: { event: 'location:update', permissions: ['person:read', 'location:read'] },
  device: { event: 'device:update', permissions: ['person:read', 'device:read'] },
  sensor: { event: 'sensor:update', permissions: ['person:read', 'sensor:read'] }
};

function roomName(personId, channel) {
  return `person:${personId}:${channel}`;
}

function createRealtime() {
  const io = new Server({
    cors: false,
    maxHttpBufferSize: 16_384,
    allowRequest(request, callback) {
      const origin = request.headers.origin;
      if (!origin) return callback(null, true);
      try {
        const parsed = new URL(origin);
        callback(null, ['http:', 'https:'].includes(parsed.protocol) && parsed.host === request.headers.host);
      } catch {
        callback(null, false);
      }
    }
  });
  let statusTimer;

  io.use(async (socket, next) => {
    try {
      const suppliedToken = socket.handshake.auth?.token;
      const cookies = cookie.parse(socket.handshake.headers.cookie || '');
      const token = suppliedToken === undefined ? cookies.smartstick_user_session : suppliedToken;
      if (typeof token !== 'string' || !/^[A-Za-z0-9_-]{43}$/.test(token)) {
        return next(new Error('Potrebna je valjana korisnička prijava.'));
      }
      const authentication = await authService.authenticate(token);
      if (!authentication || authentication.user.role !== 'user') {
        return next(new Error('Potrebna je valjana korisnička prijava.'));
      }
      socket.data.token = token;
      socket.data.subscriptions = new Set();
      socket.data.userId = String(authentication.user._id);
      next();
    } catch (error) {
      console.error(JSON.stringify({ razina: 'pogreška', događaj: 'realtime_autentifikacija_nije_uspjela' }));
      next(new Error('Realtime prijava trenutačno nije dostupna.'));
    }
  });

  io.on('connection', (socket) => {
    socket.join(`user:${socket.data.userId}:notifications`);
    socket.on('person:subscribe', async (payload, acknowledge) => {
      if (typeof acknowledge !== 'function') return;
      try {
        const authentication = await authService.authenticate(socket.data.token);
        if (!authentication || authentication.user.role !== 'user' ||
            !payload || typeof payload.personId !== 'string' || !/^[a-f0-9]{24}$/i.test(payload.personId) ||
            !Array.isArray(payload.channels) || payload.channels.length < 1 || payload.channels.length > 3 ||
            payload.channels.some((channel) => !Object.hasOwn(CHANNELS, channel)) ||
            new Set(payload.channels).size !== payload.channels.length) {
          return acknowledge({ ok: false, poruka: 'Pretplata nije valjana ili prijava više nije aktivna.' });
        }

        const subscribed = [];
        const personId = payload.personId.toLowerCase();
        for (const channel of payload.channels) {
          const allowed = await Promise.all(CHANNELS[channel].permissions.map((permission) =>
            canReadPerson(authentication.user, personId, permission)
          ));
          if (!allowed.every(Boolean)) continue;
          const room = roomName(personId, channel);
          const subscribedPeople = new Set([...socket.data.subscriptions].map((subscription) => subscription.split(':')[1]));
          if (!socket.data.subscriptions.has(room) && !subscribedPeople.has(personId) && subscribedPeople.size >= 50) {
            return acknowledge({ ok: false, poruka: 'Dosegnut je najveći broj realtime pretplata.' });
          }
          socket.data.subscriptions.add(room);
          await socket.join(room);
          subscribed.push(channel);
        }
        acknowledge({ ok: true, subscribed });
      } catch (error) {
        console.error(JSON.stringify({ razina: 'pogreška', događaj: 'realtime_pretplata_nije_uspjela' }));
        acknowledge({ ok: false, poruka: 'Pretplatu trenutačno nije moguće uspostaviti.' });
      }
    });

    socket.on('person:unsubscribe', async (payload, acknowledge) => {
      if (typeof acknowledge !== 'function') return;
      if (!payload || typeof payload.personId !== 'string' || !/^[a-f0-9]{24}$/i.test(payload.personId) ||
          !Array.isArray(payload.channels) || payload.channels.some((channel) => !Object.hasOwn(CHANNELS, channel))) {
        return acknowledge({ ok: false, poruka: 'Odjava pretplate nije valjana.' });
      }
      for (const channel of payload.channels) {
        const room = roomName(payload.personId.toLowerCase(), channel);
        socket.data.subscriptions.delete(room);
        await socket.leave(room);
      }
      acknowledge({ ok: true });
    });
  });

  async function publish(personId, channel, data) {
    const room = roomName(String(personId), channel);
    const subscribers = await io.in(room).fetchSockets();
    await Promise.all(subscribers.map(async (socket) => {
      try {
        const authentication = await authService.authenticate(socket.data.token);
        if (!authentication || authentication.user.role !== 'user') {
          socket.disconnect(true);
          return;
        }
        const allowed = await Promise.all(CHANNELS[channel].permissions.map((permission) =>
          canReadPerson(authentication.user, personId, permission)
        ));
        if (!allowed.every(Boolean)) {
          socket.data.subscriptions.delete(room);
          await socket.leave(room);
          return;
        }
        socket.emit(CHANNELS[channel].event, data);
      } catch (error) {
        console.error(JSON.stringify({ razina: 'pogreška', događaj: 'realtime_dogadaj_nije_poslan' }));
      }
    }));
  }

  async function publishLocation(personId, location) {
    return publish(personId, 'location', { personId: String(personId), location });
  }

  async function publishDevice(personId, device) {
    return publish(personId, 'device', {
      personId: String(personId),
      status: device.status,
      batteryLevel: device.batteryLevel ?? null,
      batterySource: device.batterySource ?? null,
      lastSeen: device.lastSeen
    });
  }

  async function publishSensors(personId, sensors) {
    return publish(personId, 'sensor', { personId: String(personId), sensors });
  }

  async function publishAlert(userId, personId, notification) {
    const room = `user:${userId}:notifications`;
    const subscribers = await io.in(room).fetchSockets();
    await Promise.all(subscribers.map(async (socket) => {
      try {
        const authentication = await authService.authenticate(socket.data.token);
        if (!authentication || authentication.user.role !== 'user' ||
            String(authentication.user._id) !== String(userId)) {
          socket.disconnect(true);
          return;
        }
        const [personReadable, notificationsReadable] = await Promise.all([
          canReadPerson(authentication.user, personId, 'person:read'),
          canReadPerson(authentication.user, personId, 'notification:read')
        ]);
        if (personReadable && notificationsReadable) {
          socket.emit('alert:new', { personId: String(personId), notification });
        }
      } catch (error) {
        console.error(JSON.stringify({ razina: 'pogreška', događaj: 'realtime_obavijest_nije_poslana' }));
      }
    }));
  }

  async function sweepOfflineDevices() {
    const cutoff = new Date(Date.now() - DEVICE_OFFLINE_AFTER_MS);
    const staleDevices = await Device.find({ isActive: true, status: 'online', lastSeen: { $lt: cutoff } })
      .select('_id assignedPersonId lastSeen batteryLevel');
    await Promise.all(staleDevices.map(async (device) => {
      const changed = await Device.findOneAndUpdate(
        { _id: device._id, isActive: true, status: 'online', lastSeen: { $lt: cutoff } },
        { $set: { status: 'offline' } },
        { returnDocument: 'after' }
      );
      if (changed) {
        await recordSystemActivity('device_offline', { deviceId: changed._id });
        if (changed.assignedPersonId) await publishDevice(changed.assignedPersonId, changed);
      }
    }));
  }

  function start() {
    if (statusTimer) return;
    statusTimer = setInterval(() => {
      sweepOfflineDevices().catch(() => {
        console.error(JSON.stringify({ razina: 'pogreška', događaj: 'provjera_statusa_uredaja_nije_uspjela' }));
      });
    }, DEVICE_STATUS_INTERVAL_MS);
    statusTimer.unref();
    sweepOfflineDevices().catch(() => {
      console.error(JSON.stringify({ razina: 'pogreška', događaj: 'provjera_statusa_uredaja_nije_uspjela' }));
    });
  }

  function attach(server) {
    io.attach(server);
  }

  function close() {
    if (statusTimer) clearInterval(statusTimer);
    statusTimer = undefined;
    return new Promise((resolve) => io.close(resolve));
  }

  return { attach, close, io, publishAlert, publishDevice, publishLocation, publishSensors, start, sweepOfflineDevices };
}

module.exports = { createRealtime, DEVICE_OFFLINE_AFTER_MS };
