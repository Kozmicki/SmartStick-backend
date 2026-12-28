const express = require('express');
const Device = require('../models/device');
const Location = require('../models/location');
const Person = require('../models/person');
const { NavigationSession, RETENTION_MS } = require('../models/navigation-session');
const { requireDeviceAuth } = require('../middleware/device-auth');
const {
  NavigationProviderError,
  validPoint,
  validRoute,
  searchPlaces,
  calculateRoute
} = require('../services/navigation-providers');
const { WhisperServiceError } = require('../services/whisper');
const { extractDestination } = require('../services/voice-commands');

const MAX_AUDIO_DURATION_MS = 5 * 1000;
const VOICE_SAMPLE_RATE_HZ = 16000;
const WAV_HEADER_BYTES = 44;
const MAX_PCM_BYTES = VOICE_SAMPLE_RATE_HZ * 2 * MAX_AUDIO_DURATION_MS / 1000;
const MAX_VOICE_WAV_BYTES = WAV_HEADER_BYTES + MAX_PCM_BYTES;
const MAX_LOCATION_AGE_MS = 5 * 60 * 1000;

function validVoiceWav(audio) {
  if (!Buffer.isBuffer(audio) || audio.length < WAV_HEADER_BYTES ||
      audio.length > MAX_VOICE_WAV_BYTES ||
      audio.toString('ascii', 0, 4) !== 'RIFF' ||
      audio.toString('ascii', 8, 12) !== 'WAVE' ||
      audio.toString('ascii', 12, 16) !== 'fmt ' ||
      audio.toString('ascii', 36, 40) !== 'data') return false;

  const dataLength = audio.readUInt32LE(40);
  return audio.readUInt32LE(4) === audio.length - 8 &&
    audio.readUInt32LE(16) === 16 &&
    audio.readUInt16LE(20) === 1 &&
    audio.readUInt16LE(22) === 1 &&
    audio.readUInt32LE(24) === VOICE_SAMPLE_RATE_HZ &&
    audio.readUInt32LE(28) === VOICE_SAMPLE_RATE_HZ * 2 &&
    audio.readUInt16LE(32) === 2 &&
    audio.readUInt16LE(34) === 16 &&
    dataLength === audio.length - WAV_HEADER_BYTES &&
    dataLength >= 3200 &&
    dataLength <= MAX_PCM_BYTES &&
    dataLength % 2 === 0;
}

function createDeviceVoiceRouter({
  searchPlaces: searchPlacesProvider = searchPlaces,
  calculateRoute: calculateRouteProvider = calculateRoute
} = {}) {
  const router = express.Router();
  router.use(requireDeviceAuth);

  router.post('/voice-command', express.raw({
    type: 'audio/wav',
    limit: `${MAX_VOICE_WAV_BYTES}b`
  }), async (req, res) => {
    res.set('Cache-Control', 'no-store');
    if (!validVoiceWav(req.body)) {
      return res.status(400).json({
        code: 'INVALID_AUDIO',
        poruka: 'Pošaljite mono WAV zvuk u PCM formatu, 16 kHz, najviše pet sekundi.'
      });
    }

    const whisper = req.app.locals.whisper;
    if (!whisper || whisper.enabled !== true || typeof whisper.transcribe !== 'function') {
      return res.status(503).json({
        code: 'WHISPER_DISABLED',
        poruka: 'Prepoznavanje govora nije uključeno na poslužitelju.'
      });
    }

    let transcript;
    try {
      transcript = await whisper.transcribe(req.body);
    } catch (error) {
      if (!(error instanceof WhisperServiceError)) throw error;
      const status = error.code === 'WHISPER_DISABLED' ? 503
        : error.code === 'INVALID_AUDIO' ? 400
          : 502;
      return res.status(status).json({
        code: error.code,
        poruka: status === 503
          ? 'Prepoznavanje govora trenutno nije dostupno.'
          : status === 400
            ? 'Zvučni zapis nije valjan.'
            : 'Poslužitelj nije uspio prepoznati govor.'
      });
    }

    if (typeof transcript !== 'string' || transcript.length > 500) {
      return res.status(502).json({
        code: 'INVALID_TRANSCRIPT',
        poruka: 'Prepoznavanje govora vratilo je nevaljan tekst.'
      });
    }
    transcript = transcript.normalize('NFC').trim();
    const destinationQuery = extractDestination(transcript);
    if (!destinationQuery) {
      return res.status(422).json({
        code: 'DESTINATION_COMMAND_NOT_RECOGNIZED',
        transcript,
        poruka: 'Nisam prepoznao naredbu za odredište. Recite, primjerice: „Odvedi me do adrese”.'
      });
    }

    let matches;
    try {
      matches = await searchPlacesProvider(destinationQuery);
    } catch (error) {
      if (!(error instanceof NavigationProviderError)) throw error;
      return res.status(error.status).json({
        code: 'GEOCODING_UNAVAILABLE',
        poruka: error.message
      });
    }
    if (!matches.length) {
      return res.status(404).json({
        code: 'DESTINATION_NOT_FOUND',
        transcript,
        destinationQuery,
        poruka: 'Nisam pronašao to odredište. Pokušajte izgovoriti precizniju adresu.'
      });
    }
    if (matches.length !== 1) {
      return res.status(409).json({
        code: 'DESTINATION_AMBIGUOUS',
        transcript,
        destinationQuery,
        candidates: matches,
        poruka: 'Pronađeno je više mogućih odredišta; ruta nije pokrenuta.'
      });
    }

    const now = new Date();
    const location = await Location.findOne({
      deviceId: req.device._id,
      personId: req.device.assignedPersonId,
      timestamp: { $gte: new Date(now.getTime() - MAX_LOCATION_AGE_MS), $lte: new Date(now.getTime() + 60000) }
    }).sort({ timestamp: -1, _id: -1 });
    if (!location || !validPoint(location)) {
      return res.status(409).json({
        code: 'CURRENT_LOCATION_UNAVAILABLE',
        transcript,
        destinationQuery,
        poruka: 'Nema dostupne svježe lokacije uređaja; ruta nije pokrenuta.'
      });
    }

    let route;
    try {
      route = await calculateRouteProvider(
        { latitude: location.latitude, longitude: location.longitude },
        { latitude: matches[0].latitude, longitude: matches[0].longitude }
      );
    } catch (error) {
      if (!(error instanceof NavigationProviderError)) throw error;
      return res.status(error.status).json({
        code: 'ROUTE_UNAVAILABLE',
        poruka: error.message
      });
    }
    if (!validRoute(route)) {
      return res.status(502).json({
        code: 'INVALID_ROUTE',
        poruka: 'Navigacijski servis nije vratio valjanu rutu.'
      });
    }

    const activeDevice = await Device.findOneAndUpdate({
      _id: req.device._id,
      tokenHash: req.device.tokenHash,
      assignedPersonId: req.device.assignedPersonId,
      isActive: true
    }, {
      $set: { status: 'online', lastSeen: now }
    }, { returnDocument: 'after' });
    if (!activeDevice ||
        !await Person.exists({ _id: req.device.assignedPersonId, isActive: true })) {
      return res.status(401).json({
        code: 'DEVICE_NOT_ACTIVE',
        poruka: 'Uređaj više nije aktivno dodijeljen osobi.'
      });
    }

    const session = await NavigationSession.create({
      deviceId: req.device._id,
      personId: req.device.assignedPersonId,
      origin: {
        label: `${location.latitude.toFixed(5)}, ${location.longitude.toFixed(5)}`,
        point: { latitude: location.latitude, longitude: location.longitude },
        timestamp: location.timestamp,
        source: location.source || 'unknown'
      },
      destination: {
        point: { latitude: matches[0].latitude, longitude: matches[0].longitude },
        label: matches[0].label
      },
      status: 'planned',
      route,
      expiresAt: new Date(now.getTime() + RETENTION_MS)
    });

    return res.status(201).json({
      transcript,
      destinationQuery,
      destination: session.destination,
      session: {
        id: String(session._id),
        status: session.status,
        createdAt: session.createdAt,
        expiresAt: session.expiresAt
      }
    });
  });

  return router;
}

module.exports = { createDeviceVoiceRouter, validVoiceWav };
