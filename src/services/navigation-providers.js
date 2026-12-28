const { distanceToSegmentMeters } = require('./navigation-geometry');

class NavigationProviderError extends Error {
  constructor(message, status = 503) {
    super(message);
    this.status = status;
  }
}

function localServiceUrl(name) {
  const value = process.env[`${name}_URL`]?.trim();
  if (!value) return null;
  let url;
  try {
    url = new URL(value);
  } catch {
    throw new NavigationProviderError(`Adresa servisa ${name} nije valjana.`);
  }
  if (!['http:', 'https:'].includes(url.protocol) || !['127.0.0.1', '[::1]'].includes(url.hostname) ||
      url.username || url.password || url.pathname !== '/' || url.search || url.hash) {
    throw new NavigationProviderError(`Servis ${name} mora biti na lokalnoj adresi 127.0.0.1 ili ::1.`);
  }
  return url.origin;
}

async function requestJson(url, options = {}) {
  let response;
  try {
    response = await fetch(url, { ...options, redirect: 'error', signal: AbortSignal.timeout(6000) });
  } catch {
    throw new NavigationProviderError('Lokalni navigacijski servis nije dostupan.');
  }
  if (!response.ok) throw new NavigationProviderError('Lokalni navigacijski servis nije uspješno obradio zahtjev.', 502);
  const chunks = [];
  let size = 0;
  try {
    for await (const chunk of response.body) {
      size += chunk.length;
      if (size > 2_000_000) throw new NavigationProviderError('Odgovor navigacijskog servisa je prevelik.', 502);
      chunks.push(chunk);
    }
  } catch (error) {
    if (error instanceof NavigationProviderError) throw error;
    throw new NavigationProviderError('Čitanje odgovora navigacijskog servisa nije uspjelo.', 502);
  }
  try {
    return JSON.parse(Buffer.concat(chunks).toString('utf8'));
  } catch {
    throw new NavigationProviderError('Navigacijski servis vratio je neispravan odgovor.', 502);
  }
}

function validPoint(point) {
  return point && typeof point.latitude === 'number' && Number.isFinite(point.latitude) &&
    point.latitude >= -90 && point.latitude <= 90 && typeof point.longitude === 'number' &&
    Number.isFinite(point.longitude) && point.longitude >= -180 && point.longitude <= 180;
}

function validRoute(route) {
  return route && typeof route === 'object' && !Array.isArray(route) &&
    Object.keys(route).every((key) => ['points', 'distanceMeters', 'durationSeconds', 'calculatedAt'].includes(key)) &&
    Array.isArray(route.points) && route.points.length >= 2 && route.points.length <= 25000 &&
    route.points.every((point) =>
      point && typeof point === 'object' && !Array.isArray(point) &&
      Object.keys(point).every((key) => ['latitude', 'longitude'].includes(key)) &&
      validPoint(point)
    ) &&
    Number.isFinite(route.distanceMeters) && route.distanceMeters >= 0 && route.distanceMeters <= 100000000 &&
    Number.isFinite(route.durationSeconds) && route.durationSeconds >= 0 && route.durationSeconds <= 31536000 &&
    route.calculatedAt instanceof Date && Number.isFinite(route.calculatedAt.getTime());
}

function simplifyRouteForDevice(route) {
  const maxPoints = 512;
  if (route.points.length <= maxPoints) return route;

  function simplify(toleranceMeters) {
    const retained = new Uint8Array(route.points.length);
    const segments = [[0, route.points.length - 1]];
    let comparisons = 0;
    retained[0] = 1;
    retained[route.points.length - 1] = 1;

    while (segments.length) {
      const [start, end] = segments.pop();
      let furthestIndex = -1;
      let furthestDistance = toleranceMeters;
      for (let index = start + 1; index < end; index += 1) {
        comparisons += 1;
        if (comparisons > 2000000) return null;
        const distance = distanceToSegmentMeters(route.points[index], route.points[start], route.points[end]);
        if (distance > furthestDistance) {
          furthestDistance = distance;
          furthestIndex = index;
        }
      }
      if (furthestIndex !== -1) {
        retained[furthestIndex] = 1;
        segments.push([start, furthestIndex], [furthestIndex, end]);
      }
    }

    return route.points.filter((point, index) => retained[index]);
  }

  for (const toleranceMeters of [5, 10, 20]) {
    const points = simplify(toleranceMeters);
    if (points && points.length <= maxPoints) return { ...route, points };
  }
  return null;
}

async function searchPlaces(query) {
  const base = localServiceUrl('NOMINATIM');
  if (!base) throw new NavigationProviderError('Lokalni Nominatim još nije postavljen.');
  const url = new URL('/search', base);
  url.search = new URLSearchParams({ q: query, format: 'jsonv2', limit: '5', 'accept-language': 'hr' });
  const data = await requestJson(url);
  if (!Array.isArray(data) || data.length > 5) throw new NavigationProviderError('Nominatim je vratio neispravan odgovor.', 502);
  return data.map((item) => {
    if (typeof item?.lat !== 'string' || !item.lat.trim() || typeof item.lon !== 'string' || !item.lon.trim()) {
      throw new NavigationProviderError('Nominatim je vratio neispravan rezultat.', 502);
    }
    const point = { latitude: Number(item?.lat), longitude: Number(item?.lon) };
    if (!validPoint(point) || typeof item.display_name !== 'string' || !item.display_name.trim() || item.display_name.length > 500) {
      throw new NavigationProviderError('Nominatim je vratio neispravan rezultat.', 502);
    }
    return { ...point, label: item.display_name.trim() };
  });
}

function decodeShape(shape) {
  if (typeof shape !== 'string' || !shape.length || shape.length > 300000) {
    throw new NavigationProviderError('Valhalla je vratila neispravan oblik rute.', 502);
  }
  let index = 0;
  let latitude = 0;
  let longitude = 0;
  const points = [];
  function readDelta() {
    let result = 0;
    let shift = 0;
    let value;
    do {
      if (index >= shape.length || shift > 30) throw new NavigationProviderError('Valhalla je vratila neispravan oblik rute.', 502);
      value = shape.charCodeAt(index++) - 63;
      if (value < 0 || value > 63) throw new NavigationProviderError('Valhalla je vratila neispravan oblik rute.', 502);
      result += (value & 31) * 2 ** shift;
      shift += 5;
    } while (value >= 32);
    if (result > 720000000) throw new NavigationProviderError('Valhalla je vratila neispravan oblik rute.', 502);
    return result % 2 ? -(Math.floor(result / 2) + 1) : result / 2;
  }
  while (index < shape.length) {
    latitude += readDelta();
    longitude += readDelta();
    const point = { latitude: latitude / 1e6, longitude: longitude / 1e6 };
    if (!validPoint(point) || points.length >= 25000) throw new NavigationProviderError('Valhalla je vratila neispravan oblik rute.', 502);
    points.push(point);
  }
  return points;
}

async function calculateRoute(origin, destination) {
  const base = localServiceUrl('VALHALLA');
  if (!base) throw new NavigationProviderError('Lokalna Valhalla još nije postavljena.');
  const data = await requestJson(new URL('/route', base), {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify({
      locations: [origin, destination].map((point) => ({ lat: point.latitude, lon: point.longitude })),
      costing: 'pedestrian',
      units: 'kilometers',
      directions_type: 'none'
    })
  });
  const trip = data?.trip;
  if (!Array.isArray(trip?.legs) || trip.legs.length < 1 || trip.legs.length > 16 ||
      !Number.isFinite(trip.summary?.length) || trip.summary.length < 0 || trip.summary.length > 100000 ||
      !Number.isFinite(trip.summary?.time) || trip.summary.time < 0 || trip.summary.time > 31536000) {
    throw new NavigationProviderError('Valhalla je vratila neispravan odgovor.', 502);
  }
  const points = [];
  for (const leg of trip.legs) {
    const decoded = decodeShape(leg?.shape);
    if (points.length && decoded.length && points.at(-1).latitude === decoded[0].latitude &&
        points.at(-1).longitude === decoded[0].longitude) decoded.shift();
    points.push(...decoded);
    if (points.length > 25000) throw new NavigationProviderError('Ruta sadrži previše točaka.', 502);
  }
  if (points.length < 2) throw new NavigationProviderError('Valhalla nije vratila potpunu rutu.', 502);
  return {
    points,
    distanceMeters: trip.summary.length * 1000,
    durationSeconds: trip.summary.time,
    calculatedAt: new Date()
  };
}

module.exports = {
  NavigationProviderError,
  localServiceUrl,
  validPoint,
  validRoute,
  simplifyRouteForDevice,
  searchPlaces,
  calculateRoute
};
