const sections = {
  dashboard: 'Početna',
  persons: 'Moje osobe',
  person: 'Detalji osobe',
  map: 'Karta',
  history: 'Povijest lokacija',
  navigation: 'Navigacija i rute',
  notifications: 'Obavijesti'
};
const pages = { persons: 1, history: 1, notifications: 1, navigation: 1 };
const message = document.querySelector('#message');
let mapInstance;
let mapMarker;
let mapRouteLine;
let mapRouteProgressSessionId = '';
let mapRouteProgressMeters = 0;
let mapRemainingDistanceMeters;
let mapSummary = '';
let mapNote = '';
let mapRouteNote = '';
let mapRouteSessionId = '';
let mapRequest = 0;
let historyRequest = 0;
let historyLoads = 0;
let navigationRequest = 0;
let automaticRefreshInProgress = false;
let realtimeSocket;
let realtimeSubscriptions = new Map();
let viewSubscriptions = new Map();

function syncRealtimeSubscriptions(force = false) {
  if (!realtimeSocket?.connected) return;
  const desired = new Map();
  for (const [personId, channels] of viewSubscriptions) {
    const current = desired.get(personId) || new Set();
    channels.forEach((channel) => current.add(channel));
    desired.set(personId, current);
  }
  if (!force) {
    for (const [personId, previous] of realtimeSubscriptions) {
      const current = desired.get(personId) || new Set();
      const removed = [...previous].filter((channel) => !current.has(channel));
      if (removed.length) realtimeSocket.emit('person:unsubscribe', { personId, channels: removed });
    }
  }
  for (const [personId, channels] of desired) {
    const previous = force ? new Set() : realtimeSubscriptions.get(personId) || new Set();
    const added = [...channels].filter((channel) => !previous.has(channel));
    if (added.length) realtimeSocket.emit('person:subscribe', { personId, channels: added });
  }
  realtimeSubscriptions = desired;
}

function setViewRealtimeSubscriptions(entries) {
  viewSubscriptions = new Map(entries.filter(([personId]) => personId).map(([personId, channels]) => [personId.toLowerCase(), new Set(channels)]));
  syncRealtimeSubscriptions();
}

function currentSection() {
  return window.location.hash.slice(1).split('/')[0] || 'dashboard';
}

function refreshRealtimeView(personId, kind) {
  const section = currentSection();
  if (section === 'map' && document.querySelector('#map-person').value === personId && kind === 'location') {
    loadMap(personId, { refresh: true });
  } else if (section === 'history' && document.querySelector('#history-person').value === personId &&
      ['location', 'sensor'].includes(kind)) {
    loadHistory(personId, { refresh: true });
  } else if (section === 'dashboard') {
    loadDashboard().catch((error) => notify(`Osvježavanje pregleda nije uspjelo: ${error.message}`, true));
  } else if (section === 'person' && window.location.hash.slice(1).split('/')[1] === personId) {
    loadPerson(personId, navigationRequest).catch((error) => notify(`Osvježavanje podataka nije uspjelo: ${error.message}`, true));
  } else if (section === 'notifications' && kind === 'alert') {
    loadNotifications().catch((error) => notify(`Osvježavanje obavijesti nije uspjelo: ${error.message}`, true));
  }
}

function refreshCurrentRealtimeView() {
  const section = currentSection();
  if (section === 'map') {
    const personId = document.querySelector('#map-person').value;
    if (personId) loadMap(personId, { refresh: true });
  } else if (section === 'history') {
    const personId = document.querySelector('#history-person').value;
    if (personId) loadHistory(personId, { refresh: true });
  } else if (section === 'dashboard') {
    loadDashboard().catch((error) => notify(`Osvježavanje pregleda nije uspjelo: ${error.message}`, true));
  } else if (section === 'person') {
    const personId = window.location.hash.slice(1).split('/')[1];
    if (personId) loadPerson(personId, navigationRequest).catch((error) => notify(`Osvježavanje podataka nije uspjelo: ${error.message}`, true));
  } else if (section === 'navigation') {
    const personId = document.querySelector('#navigation-person').value;
    if (personId) loadNavigation(personId).catch((error) => notify(`Osvježavanje ruta nije uspjelo: ${error.message}`, true));
  } else if (section === 'notifications') {
    loadNotifications().catch((error) => notify(`Osvježavanje obavijesti nije uspjelo: ${error.message}`, true));
  }
}

function connectRealtime() {
  realtimeSocket = window.io({ autoConnect: false, withCredentials: true });
  realtimeSocket.on('connect', () => {
    document.querySelector('#realtime-status').textContent = 'Povezano uživo';
    syncRealtimeSubscriptions(true);
    refreshCurrentRealtimeView();
  });
  realtimeSocket.on('disconnect', () => {
    document.querySelector('#realtime-status').textContent = 'Veza uživo nije dostupna';
  });
  realtimeSocket.on('connect_error', () => {
    document.querySelector('#realtime-status').textContent = 'Veza uživo nije dostupna';
  });
  for (const event of ['location:update', 'device:update', 'sensor:update']) {
    const kind = { 'location:update': 'location', 'device:update': 'device', 'sensor:update': 'sensor' }[event];
    realtimeSocket.on(event, ({ personId }) => refreshRealtimeView(personId, kind));
  }
  realtimeSocket.on('alert:new', ({ personId, notification }) => {
    notify(`${notification.title}: ${notification.message}`);
    refreshRealtimeView(personId, 'alert');
  });
  realtimeSocket.connect();
}

class ApiError extends Error {
  constructor(text, status) {
    super(text);
    this.status = status;
  }
}

function node(tag, text, className) {
  const element = document.createElement(tag);
  if (text !== undefined) element.textContent = text;
  if (className) element.className = className;
  return element;
}

function notify(text, isError = false) {
  message.textContent = text;
  message.className = `notice${isError ? ' error' : ''}`;
  message.hidden = false;
}

async function api(path, { method = 'GET', body } = {}) {
  let response;
  try {
    response = await fetch(path, {
      method,
      headers: {
        'X-SmartStick-Context': 'user',
        'X-SmartStick-Request': '1',
        ...(body === undefined ? {} : { 'Content-Type': 'application/json' })
      },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
  } catch {
    throw new Error('Nije moguće povezati se s poslužiteljem.');
  }
  if (response.status === 401) {
    window.location.assign('/user/prijava');
    throw new ApiError('Prijava je istekla.', 401);
  }
  const data = await response.json();
  if (!response.ok) throw new ApiError(data.poruka || 'Zahtjev nije uspio.', response.status);
  return data;
}

async function allPersons() {
  const persons = [];
  for (let page = 1; page <= 9999; page++) {
    const data = await api(`/api/persons?page=${page}`);
    persons.push(...data.persons);
    if (!data.hasMore) return persons;
  }
  throw new Error('Nije moguće učitati sve osobe. Obratite se administratoru.');
}

function formatTime(value) {
  return value ? new Date(value).toLocaleString('hr-HR') : 'Nepoznato vrijeme';
}

function coordinates(location) {
  return `${location.latitude.toFixed(5)}, ${location.longitude.toFixed(5)}`;
}

function distanceMeters(from, to) {
  const fromLatitude = from.latitude * Math.PI / 180;
  const toLatitude = to.latitude * Math.PI / 180;
  const latitudeDifference = toLatitude - fromLatitude;
  const longitudeDifference = (to.longitude - from.longitude) * Math.PI / 180;
  const haversine = Math.sin(latitudeDifference / 2) ** 2 +
    Math.cos(fromLatitude) * Math.cos(toLatitude) * Math.sin(longitudeDifference / 2) ** 2;
  return 6371000 * 2 * Math.atan2(Math.sqrt(haversine), Math.sqrt(1 - haversine));
}

function formatDistance(meters) {
  if (!Number.isFinite(meters)) return 'Nije dostupno';
  return meters >= 1000
    ? `${(meters / 1000).toLocaleString('hr-HR', { maximumFractionDigits: 1 })} km`
    : `${Math.round(meters)} m`;
}

function formatDuration(seconds) {
  const minutes = Math.floor(seconds / 60);
  const remainingSeconds = seconds % 60;
  if (!minutes) return `${remainingSeconds} s`;
  return remainingSeconds ? `${minutes} min ${remainingSeconds} s` : `${minutes} min`;
}

function updateMapTelemetry(location) {
  const telemetry = document.querySelector('#map-telemetry');
  if (!location) {
    telemetry.hidden = true;
    return;
  }
  const speed = Number.isFinite(location.speed) && location.speed >= 0 ? location.speed : null;
  document.querySelector('#map-speed').textContent = speed === null
    ? 'Nije dostupna'
    : `${speed.toLocaleString('hr-HR', { minimumFractionDigits: 1, maximumFractionDigits: 1 })} m/s · ${(speed * 3.6).toLocaleString('hr-HR', { minimumFractionDigits: 1, maximumFractionDigits: 1 })} km/h`;
  document.querySelector('#map-distance').textContent = formatDistance(mapRemainingDistanceMeters);
  document.querySelector('#map-eta').textContent = Number.isFinite(mapRemainingDistanceMeters) && speed > 0
    ? formatDuration(Math.ceil(mapRemainingDistanceMeters / speed))
    : 'Nije dostupna';
  telemetry.hidden = false;
}

function locationSource(location) {
  if (location.source === 'simulation') return 'SIMULACIJA — nije stvarna lokacija';
  if (location.source === 'device') return 'Uređaj';
  return 'Nepoznat izvor';
}

function sensorDescription(reading) {
  const simulated = reading.source === 'simulation';
  const label = simulated ? ' (SIMULACIJA)' : '';
  if (reading.type === 'gps_status') {
    const state = reading.value === 1 ? 'aktivan' : reading.value === 0 ? 'neaktivan' : 'nepoznato';
    return `GPS: ${state}${label}${simulated ? ' — fizički GPS nije spojen' : ''}`;
  }
  if (reading.type === 'battery_temperature') {
    return `Temperatura baterije: ${reading.value}${reading.unit ? ` ${reading.unit}` : ''}${label}`;
  }
  if (reading.type === 'obstacle_status') {
    const state = reading.value === 1 ? 'prepreka prijavljena' :
      reading.value === 0 ? 'nema prijavljene prepreke' : 'nepoznato';
    return `Prepreke: ${state}${label}${simulated ? ' — stvarne prepreke nisu provjerene' : ''}`;
  }
  return `${reading.type}: ${reading.value}${reading.unit ? ` ${reading.unit}` : ''}${label}`;
}

function containsPlaceName(expression) {
  return Array.isArray(expression) && (
    (expression[0] === 'get' && ['name', 'name_en', 'name:latin', 'name:nonlatin'].includes(expression[1])) ||
    expression.some(containsPlaceName)
  );
}

function link(text, href, className = 'button secondary small') {
  const element = node('a', text, className);
  element.href = href;
  return element;
}

function showEmpty(container, text) {
  container.replaceChildren(node('p', text, 'empty'));
}

function renderPagination(id, data) {
  const container = document.querySelector(`#${id}-pagination`);
  const previous = node('button', 'Prethodna', 'button secondary small');
  previous.type = 'button';
  previous.dataset.page = id;
  previous.dataset.direction = '-1';
  previous.disabled = pages[id] <= 1;
  const next = node('button', 'Sljedeća', 'button secondary small');
  next.type = 'button';
  next.dataset.page = id;
  next.dataset.direction = '1';
  next.disabled = !data.hasMore;
  container.replaceChildren(node('span', `Stranica ${data.page}`), previous, next);
}

function personItem(person, extra) {
  const item = node('article', undefined, 'list-item');
  const content = document.createElement('div');
  content.append(node('strong', `${person.name} ${person.surname}`));
  if (extra) content.append(node('p', extra, 'muted'));
  item.append(content, link('Detalji', `#person/${person._id}`));
  return item;
}

function notificationItem(notification, withAction = true) {
  const item = node('article', undefined, 'list-item');
  const content = document.createElement('div');
  content.append(node('strong', notification.title), node('p', notification.message, 'muted'), node('p', formatTime(notification.createdAt), 'muted'));
  const actions = node('div', undefined, 'item-actions');
  actions.append(node('span', notification.isRead ? 'Pročitano' : 'Novo', `badge${notification.isRead ? '' : ' unread'}`));
  if (withAction && !notification.isRead) {
    const button = node('button', 'Označi pročitanim', 'button secondary small');
    button.type = 'button';
    button.dataset.read = notification._id;
    actions.append(button);
  }
  item.append(content, actions);
  return item;
}

async function personSummary(person) {
  const [deviceResult, locationResult] = await Promise.allSettled([
    api(`/api/devices?personId=${person._id}`),
    api(`/api/locations?personId=${person._id}`)
  ]);
  let deviceText;
  if (deviceResult.status === 'rejected') deviceText = `Učitavanje uređaja nije uspjelo: ${deviceResult.reason.message}`;
  else {
    const device = deviceResult.value.devices[0];
    deviceText = device
      ? `Uređaj: ${device.status === 'online' ? 'na mreži' : 'izvan mreže'}${device.batteryLevel == null ? '' : `, baterija ${device.batteryLevel}%${device.batterySource === 'simulation' ? ' (SIMULACIJA)' : ''}`}`
      : 'Uređaj nije dostupan ili nemate ovlast.';
  }
  let locationText;
  if (locationResult.status === 'rejected') {
    locationText = locationResult.reason.status === 404
      ? 'Lokacija nije dostupna ili nemate ovlast.'
      : `Učitavanje lokacije nije uspjelo: ${locationResult.reason.message}`;
  } else {
    const location = locationResult.value.locations[0];
    locationText = location ? `Zadnja lokacija: ${coordinates(location)} (${formatTime(location.timestamp)}). Izvor: ${locationSource(location)}.` : 'Nema zabilježenih lokacija.';
  }
  return `${deviceText} ${locationText}`;
}

async function loadDashboard(sequence = navigationRequest) {
  const personContainer = document.querySelector('#dashboard-persons');
  const notificationContainer = document.querySelector('#dashboard-notifications');
  showEmpty(personContainer, 'Učitavanje…');
  showEmpty(notificationContainer, 'Učitavanje…');
  let persons;
  let notifications;
  try {
    [persons, notifications] = await Promise.all([api('/api/persons'), api('/api/notifications')]);
  } catch (error) {
    if (sequence === navigationRequest) {
      showEmpty(personContainer, 'Podaci nisu učitani.');
      showEmpty(notificationContainer, 'Podaci nisu učitani.');
    }
    throw error;
  }
  const visiblePersons = persons.persons.slice(0, 5);
  setViewRealtimeSubscriptions(visiblePersons.map((person) => [person._id, ['location', 'device', 'sensor']]));
  const summaries = await Promise.all(visiblePersons.map(personSummary));
  if (sequence !== navigationRequest) return;
  if (visiblePersons.length) personContainer.replaceChildren(...visiblePersons.map((person, index) => personItem(person, summaries[index])));
  else showEmpty(personContainer, 'Nema dostupnih osoba. Za pristup se obratite administratoru.');
  if (notifications.notifications.length) notificationContainer.replaceChildren(...notifications.notifications.slice(0, 3).map((item) => notificationItem(item, false)));
  else showEmpty(notificationContainer, 'Nema dostupnih obavijesti ili nemate ovlast za njihov pregled.');
}

async function loadPersons(sequence = navigationRequest) {
  const container = document.querySelector('#persons-list');
  showEmpty(container, 'Učitavanje…');
  const data = await api(`/api/persons?page=${pages.persons}`);
  if (sequence !== navigationRequest) return;
  if (data.persons.length) container.replaceChildren(...data.persons.map((person) => personItem(person)));
  else showEmpty(container, 'Nema dostupnih osoba. Za pristup se obratite administratoru.');
  renderPagination('persons', data);
}

function detailCard(title, lines, href, linkText) {
  const card = node('article', undefined, 'panel detail-card');
  card.append(node('h2', title));
  for (const line of lines) card.append(node('p', line));
  if (href) card.append(link(linkText, href));
  return card;
}

async function loadPerson(id, sequence) {
  const details = document.querySelector('#person-details');
  details.replaceChildren(node('p', 'Učitavanje…', 'muted'));
  document.querySelector('#person-name').textContent = 'Osoba';
  const { person } = await api(`/api/persons/${id}`);
  if (sequence !== navigationRequest) return;
  document.querySelector('#person-name').textContent = `${person.name} ${person.surname}`;
  const [deviceResult, locationResult, sensorResult] = await Promise.allSettled([
    api(`/api/devices?personId=${id}`),
    api(`/api/locations?personId=${id}`),
    api(`/api/sensors?personId=${id}`)
  ]);
  if (sequence !== navigationRequest) return;
  let deviceLines;
  if (deviceResult.status === 'rejected') deviceLines = [`Učitavanje uređaja nije uspjelo: ${deviceResult.reason.message}`];
  else {
    const device = deviceResult.value.devices[0];
    deviceLines = device
      ? [`Status: ${device.status === 'online' ? 'na mreži' : 'izvan mreže'}.`, `Baterija: ${device.batteryLevel == null ? 'podatak nije dostupan' : `${device.batteryLevel}%${device.batterySource === 'simulation' ? ' (SIMULACIJA)' : ''}`}.`, `Posljednje javljanje: ${formatTime(device.lastSeen)}.`]
      : ['Uređaj nije dostupan ili nemate ovlast za njegov pregled.'];
  }
  let locationLines;
  if (locationResult.status === 'rejected') {
    locationLines = [locationResult.reason.status === 404 ? 'Lokacija nije dostupna ili nemate ovlast za pregled.' : `Učitavanje lokacije nije uspjelo: ${locationResult.reason.message}`];
  } else {
    const location = locationResult.value.locations[0];
    locationLines = location ? [`Koordinate: ${coordinates(location)}.`, `Vrijeme: ${formatTime(location.timestamp)}.`, `Izvor: ${locationSource(location)}.`] : ['Nema zabilježenih lokacija.'];
  }
  let sensorLines;
  if (sensorResult.status === 'rejected') {
    sensorLines = [sensorResult.reason.status === 404 ? 'Senzorski podaci nisu dostupni ili nemate ovlast za pregled.' : `Učitavanje senzora nije uspjelo: ${sensorResult.reason.message}`];
  } else {
    const shownTypes = new Set();
    sensorLines = sensorResult.value.readings.filter((reading) => {
      if ((reading.type === 'temperature' && reading.source === 'simulation') || shownTypes.has(reading.type)) return false;
      shownTypes.add(reading.type);
      return true;
    }).slice(0, 5).map((reading) => `${sensorDescription(reading)} · ${formatTime(reading.timestamp)}.`);
  }
  details.replaceChildren(
    detailCard('SmartStick uređaj', deviceLines),
    detailCard('Posljednja lokacija', locationLines, `#map/${id}`, 'Otvori kartu'),
    detailCard('Senzorski podaci', sensorLines.length ? sensorLines : ['Nema zabilježenih očitanja.'])
  );
}

async function prepareSelector(id, requested, sequence) {
  const select = document.querySelector(`#${id}-person`);
  const persons = await allPersons();
  if (sequence !== navigationRequest) return null;
  const options = [new Option('Odaberite…', '')];
  for (const person of persons) options.push(new Option(`${person.name} ${person.surname}`, person._id));
  select.replaceChildren(...options);
  select.value = persons.some((person) => person._id === requested) ? requested : '';
  return select.value;
}

function resetMap() {
  mapRequest++;
  if (mapInstance) {
    mapInstance.remove();
    mapInstance = undefined;
  }
  mapMarker = undefined;
  mapRouteLine = undefined;
  mapRouteProgressSessionId = '';
  mapRouteProgressMeters = 0;
  mapRemainingDistanceMeters = undefined;
  mapSummary = '';
  mapNote = '';
  mapRouteNote = '';
  document.querySelector('#map-view').hidden = true;
  document.querySelector('#map-telemetry').hidden = true;
  document.querySelector('#map-attribution').hidden = true;
  document.querySelector('#vector-attribution').hidden = true;
}

function renderMapRoute(session, location) {
  mapRemainingDistanceMeters = undefined;
  const sessionId = session ? String(session._id) : '';
  if (mapRouteProgressSessionId !== sessionId) {
    mapRouteProgressSessionId = sessionId;
    mapRouteProgressMeters = 0;
  }
  mapRouteNote = session
    ? ` Plava crta počinje projekcijom lokacije na izračunatu rutu i ne prikazuje put do nje; kraj ne mora biti na adresi. Početak: ${locationSource(session.origin)}.`
    : '';
  if (!mapInstance) return;
  if (!session?.route?.points?.length) {
    mapRouteLine?.remove();
    mapRouteLine = undefined;
    return;
  }
  const routePoints = [...session.route.points];
  let points = routePoints.map((point) => [point.latitude, point.longitude]);
  if (location?.timestamp && Date.parse(location.timestamp) >= Date.parse(session.origin.timestamp)) {
    const currentLocation = { lat: location.latitude, lng: location.longitude };
    const latitudeScale = 111320;
    const longitudeScale = latitudeScale * Math.cos(session.origin.point.latitude * Math.PI / 180);
    let distanceAlong = 0;
    let nearest;
    for (let index = 0; index < routePoints.length - 1; index++) {
      const from = routePoints[index];
      const to = routePoints[index + 1];
      const fromX = (from.longitude - currentLocation.lng) * longitudeScale;
      const fromY = (from.latitude - currentLocation.lat) * latitudeScale;
      const dx = (to.longitude - from.longitude) * longitudeScale;
      const dy = (to.latitude - from.latitude) * latitudeScale;
      const segmentLength = Math.hypot(dx, dy);
      if (segmentLength === 0) continue;
      const minimumFraction = Math.max(0, (mapRouteProgressMeters - distanceAlong) / segmentLength);
      if (minimumFraction > 1) {
        distanceAlong += segmentLength;
        continue;
      }
      const fraction = Math.max(minimumFraction, Math.min(1, -(fromX * dx + fromY * dy) / (segmentLength ** 2)));
      const offsetX = fromX + fraction * dx;
      const offsetY = fromY + fraction * dy;
      const distanceFromLocation = offsetX ** 2 + offsetY ** 2;
      if (!nearest || distanceFromLocation < nearest.distanceFromLocation) {
        nearest = { index, fraction, distanceFromLocation, distanceAlong: distanceAlong + fraction * segmentLength };
      }
      distanceAlong += segmentLength;
    }
    if (nearest) {
      mapRouteProgressMeters = Math.max(mapRouteProgressMeters, nearest.distanceAlong);
      const from = routePoints[nearest.index];
      const to = routePoints[nearest.index + 1];
      points = [
        [from.latitude + nearest.fraction * (to.latitude - from.latitude),
          from.longitude + nearest.fraction * (to.longitude - from.longitude)],
        ...routePoints.slice(nearest.index + 1).map((point) => [point.latitude, point.longitude])
      ];
    }
  }
  if (mapRouteLine) {
    mapRouteLine.setLatLngs(points);
  } else {
    mapRouteLine = L.polyline(points, { color: '#176bc0', weight: 5 }).addTo(mapInstance);
  }
  mapRemainingDistanceMeters = points.slice(1).reduce((total, point, index) => total + distanceMeters(
    { latitude: points[index][0], longitude: points[index][1] },
    { latitude: point[0], longitude: point[1] }
  ), 0);
  mapInstance.fitBounds(mapRouteLine.getBounds(), { padding: [8, 8], maxZoom: 17, animate: false });
}

async function loadMap(personId, { refresh = false } = {}) {
  if (!refresh || !mapInstance) resetMap();
  const sequence = ++mapRequest;
  const status = document.querySelector('#map-status');
  if (!personId) {
    status.textContent = 'Odaberite osobu za pregled lokacije.';
    return;
  }
  if (!refresh || !mapInstance) status.textContent = 'Učitavanje lokacije…';
  try {
    const data = await api(`/api/locations?personId=${personId}`);
    if (sequence !== mapRequest) return;
    let routeSession;
    if (mapRouteSessionId) {
      const result = await api(`/api/navigation/sessions/${mapRouteSessionId}`);
      if (sequence !== mapRequest) return;
      routeSession = result.session;
      if (routeSession.personId !== personId || !routeSession.route?.points?.length) throw new Error('Ruta nije dostupna za odabranu osobu.');
    } else {
      const result = await api(`/api/navigation/sessions/active?personId=${personId}`);
      if (sequence !== mapRequest) return;
      routeSession = result.session;
      if (routeSession) mapRouteSessionId = String(routeSession._id);
    }
    let location = data.locations[0];
    let locationLabel = 'Posljednja lokacija';
    if (!location && routeSession) {
      location = { ...routeSession.origin.point, timestamp: routeSession.origin.timestamp, source: routeSession.origin.source };
      locationLabel = 'Početak spremljene rute (nema dostupne trenutačne lokacije)';
    }
    if (!location) {
      resetMap();
      status.textContent = 'Nema zabilježenih lokacija za odabranu osobu.';
      return;
    }
    mapSummary = `${locationLabel}: ${coordinates(location)} · ${formatTime(location.timestamp)}. Izvor: ${locationSource(location)}.`;
    if (mapInstance) {
      const position = L.latLng(location.latitude, location.longitude);
      const moved = !mapMarker.getLatLng().equals(position);
      if (moved) {
        mapMarker.setLatLng(position);
      }
      renderMapRoute(routeSession, location);
      updateMapTelemetry(location);
      if (moved && !routeSession) mapInstance.panTo(position);
      status.textContent = `${mapSummary}${mapRouteNote}${mapNote}`;
      return;
    }
    const { tilesAvailable, vectorAvailable } = await api('/api/map/config');
    if (sequence !== mapRequest) return;
    let vectorStyle;
    if (vectorAvailable) {
      vectorStyle = await api('/user/map-data/style.json');
      if (sequence !== mapRequest) return;
      if (vectorStyle.sprite !== '/user/map-data/sprites/ofm' ||
          vectorStyle.glyphs !== '/user/map-data/fonts/{fontstack}/{range}.pbf' ||
          Object.keys(vectorStyle.sources || {}).length !== 1 ||
          vectorStyle.sources.openmaptiles?.tiles?.length !== 1 ||
          vectorStyle.sources.openmaptiles.tiles[0] !== '/user/map-data/tiles/{z}/{x}/{y}.pbf') {
        throw new Error('Lokalni stil karte nije valjan.');
      }
      vectorStyle.sprite = new URL(vectorStyle.sprite, window.location.origin).href;
      for (const layer of vectorStyle.layers) {
        if (containsPlaceName(layer.layout?.['text-field'])) {
          layer.layout['text-field'] = ['coalesce', ['get', 'name:hr'], ['get', 'name'], ['get', 'name:latin'], ''];
        }
      }
    }
    const mapView = document.querySelector('#map-view');
    mapView.hidden = false;
    mapInstance = L.map(mapView, {
      attributionControl: false,
      zoomControl: false,
      ...(vectorAvailable ? { minZoom: 1, maxBounds: [[-85.05, -180], [85.05, 180]], maxBoundsViscosity: 1 } : {})
    }).setView([location.latitude, location.longitude], 15);
    L.control.zoom({ zoomInTitle: 'Povećaj prikaz', zoomOutTitle: 'Smanji prikaz' }).addTo(mapInstance);
    mapMarker = L.circleMarker([location.latitude, location.longitude], { radius: 9, color: '#117c74', fillOpacity: 0.8 }).addTo(mapInstance);
    renderMapRoute(routeSession, location);
    updateMapTelemetry(location);
    mapNote = vectorAvailable ? ' Lokalna podloga pokriva područje Ploča.' :
      tilesAvailable ? '' : ' Lokalni podaci karte nisu postavljeni; prikazana je samo oznaka lokacije.';
    status.textContent = `${mapSummary}${mapRouteNote}${mapNote}`;
    if (vectorAvailable) {
      document.querySelector('#map-attribution').hidden = false;
      document.querySelector('#vector-attribution').hidden = false;
      maplibregl.setWorkerUrl('/user/maplibre/maplibre-gl-csp-worker.js');
      const currentMap = mapInstance;
      const layer = L.maplibreGL({ style: vectorStyle, attributionControl: false }).addTo(mapInstance);
      layer.getMaplibreMap().on('error', () => {
        if (mapInstance === currentMap) {
          mapNote = ' Učitavanje lokalne karte nije uspjelo ili dio podataka nedostaje.';
          status.textContent = `${mapSummary}${mapRouteNote}${mapNote}`;
        }
      });
    } else if (tilesAvailable) {
      document.querySelector('#map-attribution').hidden = false;
      const currentMap = mapInstance;
      const tiles = L.tileLayer('/user/tiles/{z}/{x}/{y}.png', { maxZoom: 19 }).addTo(mapInstance);
      tiles.on('tileerror', () => {
        if (mapInstance === currentMap) {
          mapNote = ' Nedostaju lokalne pločice za ovaj dio karte.';
          status.textContent = `${mapSummary}${mapRouteNote}${mapNote}`;
        }
      });
    }
    mapInstance.invalidateSize();
  } catch (error) {
    if (sequence !== mapRequest) return;
    resetMap();
    status.textContent = error.message;
  }
}

async function loadHistory(personId, { refresh = false } = {}) {
  const sequence = ++historyRequest;
  const body = document.querySelector('#history-body');
  const pagination = document.querySelector('#history-pagination');
  const emptyRow = (text) => {
    const row = document.createElement('tr');
    const cell = node('td', text);
    cell.colSpan = 4;
    row.append(cell);
    body.replaceChildren(row);
  };
  if (!refresh) pagination.replaceChildren();
  if (!personId) {
    emptyRow('Odaberite osobu.');
    return true;
  }
  if (!refresh) emptyRow('Učitavanje…');
  historyLoads++;
  try {
    const data = await api(`/api/locations?personId=${personId}&page=${pages.history}`);
    if (sequence !== historyRequest) return false;
    if (!data.locations.length) emptyRow('Nema zabilježenih lokacija.');
    else {
      body.replaceChildren(...data.locations.map((location) => {
        const row = document.createElement('tr');
        row.append(node('td', formatTime(location.timestamp)), node('td', coordinates(location)), node('td', location.accuracy == null ? 'Nije dostupno' : `${location.accuracy} m`), node('td', locationSource(location)));
        return row;
      }));
    }
    renderPagination('history', data);
    return true;
  } catch (error) {
    if (sequence === historyRequest) emptyRow(error.message);
    return false;
  } finally {
    historyLoads--;
  }
}

async function loadNotifications(sequence = navigationRequest) {
  const container = document.querySelector('#notifications-list');
  showEmpty(container, 'Učitavanje…');
  let data;
  try {
    data = await api(`/api/notifications?page=${pages.notifications}`);
  } catch (error) {
    if (sequence === navigationRequest) showEmpty(container, 'Obavijesti nisu učitane.');
    throw error;
  }
  if (sequence !== navigationRequest) return;
  if (data.notifications.length) container.replaceChildren(...data.notifications.map((item) => notificationItem(item)));
  else showEmpty(container, 'Nema dostupnih obavijesti ili nemate ovlast za njihov pregled.');
  renderPagination('notifications', data);
}

async function loadNavigation(personId, sequence = navigationRequest) {
  const container = document.querySelector('#navigation-list');
  document.querySelector('#navigation-pagination').replaceChildren();
  if (!personId) return showEmpty(container, 'Odaberite osobu.');
  showEmpty(container, 'Učitavanje…');
  try {
    const data = await api(`/api/navigation/sessions?personId=${personId}&page=${pages.navigation}`);
    if (sequence !== navigationRequest || document.querySelector('#navigation-person').value !== personId) return;
    if (!data.sessions.length) showEmpty(container, 'Nema dostupnih sesija ni ruta.');
    else container.replaceChildren(...data.sessions.map((session) => {
      const item = node('article', undefined, 'list-item');
      const content = node('div');
      const state = { draft: 'Nacrt bez rute', planned: 'Planirana ruta', finished: 'Završena priprema' }[session.status];
      content.append(
        node('strong', session.destination.label),
        node('p', `${state} · Stvoreno: ${formatTime(session.createdAt)} · Istječe: ${formatTime(session.expiresAt)}.`, 'muted'),
        node('p', `Početak: ${coordinates(session.origin.point)} · ${formatTime(session.origin.timestamp)} · ${locationSource(session.origin)}.`, 'muted'),
        node('p', `Odredište: ${coordinates(session.destination.point)}.`, 'muted')
      );
      if (session.route) content.append(node('p', `Ruta: ${(session.route.distanceMeters / 1000).toFixed(2)} km · približno ${Math.ceil(session.route.durationSeconds / 60)} min.`, 'muted'));
      const actions = node('div', undefined, 'navigation-actions');
      const action = (label, name) => {
        const button = node('button', label, 'button secondary small');
        button.type = 'button';
        button.dataset.navigationAction = name;
        button.dataset.id = session._id;
        actions.append(button);
      };
      if (session.route) actions.append(link('Prikaži rutu', `#map/${personId}/${session._id}`));
      if (session.status === 'draft') action('Izračunaj rutu', 'route');
      if (session.status !== 'finished') action('Završi pripremu', 'finish');
      action('Obriši', 'delete');
      item.append(content, actions);
      return item;
    }));
    renderPagination('navigation', data);
  } catch (error) {
    if (sequence === navigationRequest && document.querySelector('#navigation-person').value === personId) showEmpty(container, error.message);
    throw error;
  }
}

async function navigate() {
  const sequence = ++navigationRequest;
  const [requested, parameter, routeId] = window.location.hash.slice(1).split('/');
  const section = Object.hasOwn(sections, requested) ? requested : 'dashboard';
  setViewRealtimeSubscriptions([]);
  if (section !== 'map') resetMap();
  if (section !== 'history') historyRequest++;
  document.querySelectorAll('.view').forEach((view) => { view.hidden = view.id !== section; });
  document.querySelectorAll('.navigation a').forEach((item) => {
    const active = item.dataset.section === (section === 'person' ? 'persons' : section);
    item.classList.toggle('active', active);
    if (active) item.setAttribute('aria-current', 'page');
    else item.removeAttribute('aria-current');
  });
  document.querySelector('#breadcrumb').textContent = sections[section];
  message.hidden = true;
  try {
    if (section === 'dashboard') await loadDashboard(sequence);
    else if (section === 'persons') await loadPersons(sequence);
    else if (section === 'person') {
      if (!/^[a-f0-9]{24}$/i.test(parameter || '')) throw new Error('Identifikator osobe nije valjan.');
      setViewRealtimeSubscriptions([[parameter, ['location', 'device', 'sensor']]]);
      await loadPerson(parameter, sequence);
    } else if (section === 'map') {
      if (routeId && !/^[a-f0-9]{24}$/i.test(routeId)) throw new Error('Identifikator rute nije valjan.');
      mapRouteSessionId = routeId || '';
      const selected = await prepareSelector('map', parameter || '', sequence);
      if (sequence !== navigationRequest) return;
      setViewRealtimeSubscriptions(selected ? [[selected, ['location', 'device']]] : []);
      await loadMap(selected);
    } else if (section === 'history') {
      const selected = await prepareSelector('history', parameter || '', sequence);
      if (sequence !== navigationRequest) return;
      setViewRealtimeSubscriptions(selected ? [[selected, ['location', 'sensor']]] : []);
      pages.history = 1;
      await loadHistory(selected);
    } else if (section === 'navigation') {
      const selected = await prepareSelector('navigation', parameter || '', sequence);
      if (sequence !== navigationRequest) return;
      setViewRealtimeSubscriptions([]);
      pages.navigation = 1;
      const services = await api('/api/navigation/services');
      if (sequence !== navigationRequest) return;
      document.querySelector('#navigation-services').textContent =
        `Nominatim: ${services.nominatimConfigured ? 'postavljen (dostupnost nije provjerena)' : 'nije postavljen'}. ` +
        `Valhalla: ${services.valhallaConfigured ? 'postavljena (dostupnost nije provjerena)' : 'nije postavljena'}.`;
      await loadNavigation(selected, sequence);
    } else await loadNotifications();
  } catch (error) {
    if (sequence === navigationRequest) {
      if (section === 'person') document.querySelector('#person-details').replaceChildren(node('p', 'Podaci nisu učitani.', 'muted'));
      notify(error.message, true);
    }
  }
}

document.querySelector('#map-person').addEventListener('change', (event) => {
  mapRouteSessionId = '';
  setViewRealtimeSubscriptions(event.target.value ? [[event.target.value, ['location', 'device']]] : []);
  loadMap(event.target.value);
});
document.querySelector('#history-person').addEventListener('change', (event) => {
  pages.history = 1;
  setViewRealtimeSubscriptions(event.target.value ? [[event.target.value, ['location', 'sensor']]] : []);
  loadHistory(event.target.value);
});
document.querySelector('#navigation-person').addEventListener('change', (event) => {
  pages.navigation = 1;
  document.querySelector('#navigation-results').replaceChildren();
  loadNavigation(event.target.value).catch((error) => notify(error.message, true));
});
document.querySelector('#navigation-search-form').addEventListener('submit', async (event) => {
  event.preventDefault();
  const personId = document.querySelector('#navigation-person').value;
  const query = document.querySelector('#navigation-query').value;
  const button = event.submitter;
  button.disabled = true;
  try {
    const { results } = await api('/api/navigation/geocode', { method: 'POST', body: { personId, query } });
    if (personId !== document.querySelector('#navigation-person').value) return;
    const container = document.querySelector('#navigation-results');
    if (!results.length) return showEmpty(container, 'Nema pronađenih odredišta.');
    container.replaceChildren(...results.map((result) => {
      const item = node('article', undefined, 'list-item');
      const select = node('button', 'Odaberi', 'button secondary small');
      select.type = 'button';
      select.addEventListener('click', () => {
        document.querySelector('#destination-label').value = result.label.slice(0, 200);
        document.querySelector('#destination-latitude').value = result.latitude;
        document.querySelector('#destination-longitude').value = result.longitude;
        container.replaceChildren();
      });
      item.append(node('span', result.label), select);
      return item;
    }));
  } catch (error) {
    notify(error.message, true);
  } finally {
    button.disabled = false;
  }
});
document.querySelector('#navigation-create-form').addEventListener('submit', async (event) => {
  event.preventDefault();
  const personId = document.querySelector('#navigation-person').value;
  const originLabel = document.querySelector('#origin-label').value.trim();
  const destination = {
    label: document.querySelector('#destination-label').value,
    point: {
      latitude: Number(document.querySelector('#destination-latitude').value),
      longitude: Number(document.querySelector('#destination-longitude').value)
    }
  };
  const button = event.submitter;
  button.disabled = true;
  try {
    await api('/api/navigation/sessions', { method: 'POST', body: { personId, originLabel, destination } });
    notify('Nacrt je spremljen. Ruta još nije izračunata.');
    if (personId === document.querySelector('#navigation-person').value) {
      pages.navigation = 1;
      try {
        await loadNavigation(personId);
      } catch (error) {
        notify(`Nacrt je spremljen, ali osvježavanje popisa nije uspjelo: ${error.message}`, true);
      }
    }
  } catch (error) {
    notify(error.message, true);
  } finally {
    button.disabled = false;
  }
});
window.addEventListener('hashchange', navigate);
window.setInterval(async () => {
  if (document.hidden || automaticRefreshInProgress) return;
  const section = window.location.hash.slice(1).split('/')[0];
  if (section !== 'map' && section !== 'history') return;
  if (section === 'history' && historyLoads) return;
  const personId = document.querySelector(`#${section}-person`).value;
  if (!personId) return;
  automaticRefreshInProgress = true;
  try {
    if (section === 'map') await loadMap(personId, { refresh: true });
    else await loadHistory(personId, { refresh: true });
  } finally {
    automaticRefreshInProgress = false;
  }
}, 10_000);
document.addEventListener('click', async (event) => {
  const button = event.target.closest('button');
  if (!button || button.disabled) return;
  button.disabled = true;
  try {
    if (button.id === 'logout') {
      await api('/api/auth/logout', { method: 'POST' });
      window.location.assign('/user/prijava');
    } else if (button.dataset.refresh === 'dashboard') await loadDashboard();
    else if (button.dataset.refresh === 'notifications') await loadNotifications();
    else if (button.dataset.refresh === 'map') await loadMap(document.querySelector('#map-person').value);
    else if (button.dataset.refresh === 'history') await loadHistory(document.querySelector('#history-person').value);
    else if (button.dataset.page) {
      const key = button.dataset.page;
      const direction = Number(button.dataset.direction);
      pages[key] += direction;
      try {
        if (key === 'persons') await loadPersons();
        else if (key === 'history') {
          if (!await loadHistory(document.querySelector('#history-person').value)) pages[key] -= direction;
        } else if (key === 'navigation') await loadNavigation(document.querySelector('#navigation-person').value);
        else await loadNotifications();
      } catch (error) {
        pages[key] -= direction;
        throw error;
      }
    } else if (button.dataset.navigationAction) {
      const action = button.dataset.navigationAction;
      if (action === 'delete' && !window.confirm('Obrisati ovu navigacijsku sesiju i pripadajuću rutu?')) return;
      const personId = document.querySelector('#navigation-person').value;
      await api(`/api/navigation/sessions/${button.dataset.id}${action === 'delete' ? '' : `/${action}`}`, { method: action === 'delete' ? 'DELETE' : 'POST' });
      const success = action === 'route' ? 'Ruta je izračunata. Ne predstavlja potvrdu sigurnosti ili pristupačnosti.' : action === 'finish' ? 'Priprema je završena.' : 'Sesija je obrisana.';
      notify(success);
      if (personId === document.querySelector('#navigation-person').value) {
        try {
          await loadNavigation(personId);
        } catch (error) {
          notify(`${success} Osvježavanje popisa nije uspjelo: ${error.message}`, true);
        }
      }
    } else if (button.dataset.read) {
      await api(`/api/notifications/${button.dataset.read}/read`, { method: 'PATCH' });
      notify('Obavijest je označena kao pročitana.');
      try {
        await loadNotifications();
      } catch (error) {
        notify(`Obavijest je označena kao pročitana, ali osvježavanje nije uspjelo: ${error.message}`, true);
      }
    }
  } catch (error) {
    notify(error.message, true);
  } finally {
    button.disabled = false;
  }
});

async function start() {
  try {
    const { user } = await api('/api/auth/me');
    document.querySelector('#account-name').textContent = `${user.name} ${user.surname}`;
    connectRealtime();
    await navigate();
  } catch (error) {
    notify(error.message, true);
  }
}

start();
