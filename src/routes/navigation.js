const express = require('express');
const Location = require('../models/location');
const Person = require('../models/person');
const { NavigationSession, RETENTION_MS } = require('../models/navigation-session');
const { requireAuth } = require('../middleware/auth');
const { canReadPerson } = require('../services/person-access');
const { NavigationProviderError, localServiceUrl, validPoint, validRoute, searchPlaces, calculateRoute } = require('../services/navigation-providers');
const { pageNumber, validId, validText } = require('../utils/inputs');

const router = express.Router();
router.use(requireAuth);

async function allowed(user, personId, write = false) {
  const permissions = ['person:read', 'location:read', 'navigation:read'];
  if (write) permissions.push('navigation:write');
  const [person, ...checks] = await Promise.all([
    Person.exists({ _id: personId, isActive: true }),
    ...permissions.map((permission) => canReadPerson(user, personId, permission))
  ]);
  return Boolean(person && checks.every(Boolean));
}

function unavailable(res) {
  return res.status(404).json({ poruka: 'Navigacijski podaci nisu dostupni ili nemate potrebne ovlasti.' });
}

function expiry() {
  return new Date(Date.now() + RETENTION_MS);
}

async function ownSession(req) {
  return NavigationSession.findOne({
    _id: req.params.id,
    expiresAt: { $gt: new Date() },
    $or: [{ userId: req.user._id }, { deviceId: { $exists: true } }]
  });
}

function sessionOwnerFilter(user, session) {
  return session.deviceId
    ? { deviceId: session.deviceId }
    : { userId: user._id };
}

function providerError(error, res) {
  if (!(error instanceof NavigationProviderError)) throw error;
  return res.status(error.status).json({ poruka: error.message });
}

router.get('/services', (req, res) => {
  try {
    res.json({ nominatimConfigured: Boolean(localServiceUrl('NOMINATIM')), valhallaConfigured: Boolean(localServiceUrl('VALHALLA')) });
  } catch (error) {
    providerError(error, res);
  }
});

router.post('/geocode', async (req, res) => {
  const { personId, query } = req.body || {};
  if (!validId(personId) || !validText(query, 200)) {
    return res.status(400).json({ poruka: 'Odaberite osobu i unesite odredište do 200 znakova.' });
  }
  if (!await allowed(req.user, personId, true)) return unavailable(res);
  try {
    const results = await searchPlaces(query.trim());
    if (!await allowed(req.user, personId, true)) return unavailable(res);
    res.json({ results });
  } catch (error) {
    providerError(error, res);
  }
});

router.get('/sessions', async (req, res) => {
  const { personId } = req.query;
  const page = pageNumber(req.query.page);
  if (!validId(personId) || !page) return res.status(400).json({ poruka: 'Unesite valjan identifikator osobe i broj stranice.' });
  if (!await allowed(req.user, personId)) return unavailable(res);
  const sessions = await NavigationSession.find({
    personId,
    expiresAt: { $gt: new Date() },
    $or: [{ userId: req.user._id }, { deviceId: { $exists: true } }]
  })
    .select('-route.points').sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ sessions: sessions.slice(0, 50), page, hasMore: sessions.length > 50 });
});

router.get('/sessions/active', async (req, res) => {
  const { personId } = req.query;
  if (!validId(personId)) return res.status(400).json({ poruka: 'Unesite valjan identifikator osobe.' });
  const [personReadable, locationReadable, navigationReadable] = await Promise.all([
    canReadPerson(req.user, personId, 'person:read'),
    canReadPerson(req.user, personId, 'location:read'),
    canReadPerson(req.user, personId, 'navigation:read')
  ]);
  if (!personReadable || !locationReadable) return unavailable(res);
  if (!navigationReadable) return res.json({ session: null });
  const session = await NavigationSession.findOne({
    personId,
    status: 'planned',
    expiresAt: { $gt: new Date() },
    'route.points.0': { $exists: true },
    $or: [{ userId: req.user._id }, { deviceId: { $exists: true } }]
  }).sort({ createdAt: -1, _id: -1 });
  res.json({ session });
});

router.post('/sessions', async (req, res) => {
  const { personId, destination, originLabel } = req.body || {};
  if (!validId(personId) || !validPoint(destination?.point) || !validText(destination?.label, 200)) {
    return res.status(400).json({ poruka: 'Odaberite osobu i unesite naziv odredišta i valjane koordinate.' });
  }
  if (originLabel !== undefined && originLabel !== '' && !validText(originLabel, 200)) {
    return res.status(400).json({ poruka: 'Naziv polazišta mora sadržavati najviše 200 znakova.' });
  }
  if (!await allowed(req.user, personId, true)) return unavailable(res);
  const location = await Location.findOne({ personId }).sort({ timestamp: -1, _id: -1 });
  if (!location) return res.status(409).json({ poruka: 'Za odabranu osobu nema zabilježene početne lokacije.' });
  const session = await NavigationSession.create({
    userId: req.user._id, personId,
    origin: {
      label: originLabel?.trim() || `${location.latitude.toFixed(5)}, ${location.longitude.toFixed(5)}`,
      point: { latitude: location.latitude, longitude: location.longitude },
      timestamp: location.timestamp, source: location.source || 'unknown'
    },
    destination: { point: destination.point, label: destination.label.trim() },
    expiresAt: expiry()
  });
  res.status(201).json({ session });
});

router.get('/sessions/:id', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator sesije nije valjan.' });
  const session = await ownSession(req);
  if (!session || !await allowed(req.user, session.personId)) return unavailable(res);
  res.json({ session });
});

router.post('/sessions/:id/route', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator sesije nije valjan.' });
  const session = await ownSession(req);
  if (!session || !await allowed(req.user, session.personId, true)) return unavailable(res);
  if (session.status !== 'draft') return res.status(409).json({ poruka: 'Ruta se može izračunati samo za otvoreni nacrt.' });
  try {
    const route = await calculateRoute(session.origin.point, session.destination.point);
    if (!validRoute(route)) return res.status(502).json({ poruka: 'Navigacijski servis vratio je nevaljanu rutu.' });
    if (!await allowed(req.user, session.personId, true)) return unavailable(res);
    const updated = await NavigationSession.findOneAndUpdate(
      {
        _id: session._id,
        ...sessionOwnerFilter(req.user, session),
        status: 'draft',
        expiresAt: { $gt: new Date() }
      },
      { route, status: 'planned', expiresAt: expiry() },
      { returnDocument: 'after', runValidators: true }
    );
    if (!updated) return res.status(409).json({ poruka: 'Sesija je u međuvremenu promijenjena ili je istekla.' });
    res.json({ session: updated });
  } catch (error) {
    providerError(error, res);
  }
});

router.post('/sessions/:id/finish', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator sesije nije valjan.' });
  const session = await ownSession(req);
  if (!session || !await allowed(req.user, session.personId, true)) return unavailable(res);
  const finishedAt = new Date();
  const updated = await NavigationSession.findOneAndUpdate(
    {
      _id: session._id,
      ...sessionOwnerFilter(req.user, session),
      status: { $in: ['draft', 'planned'] },
      expiresAt: { $gt: finishedAt }
    },
    { status: 'finished', finishedAt, expiresAt: new Date(finishedAt.getTime() + RETENTION_MS) },
    { returnDocument: 'after', runValidators: true }
  );
  if (!updated) return res.status(409).json({ poruka: 'Sesija je već završena, promijenjena ili je istekla.' });
  res.json({ session: updated });
});

router.delete('/sessions/:id', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator sesije nije valjan.' });
  const session = await ownSession(req);
  if (!session || !await allowed(req.user, session.personId, true)) return unavailable(res);
  const deleted = await NavigationSession.findOneAndDelete({
    _id: session._id,
    ...sessionOwnerFilter(req.user, session),
    expiresAt: { $gt: new Date() }
  });
  if (!deleted) return unavailable(res);
  res.json({ poruka: 'Navigacijska sesija je obrisana.' });
});

module.exports = router;
