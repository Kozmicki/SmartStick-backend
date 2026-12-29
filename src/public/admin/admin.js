const sections = {
  dashboard: 'Nadzorna ploča',
  users: 'Korisnici',
  persons: 'Osobe',
  devices: 'Uređaji',
  connections: 'Povezivanja i ovlasti'
};
const permissionLabels = {
  'person:read': 'Osoba',
  'device:read': 'Uređaj',
  'location:read': 'Lokacija',
  'sensor:read': 'Senzori',
  'notification:read': 'Obavijesti',
  'navigation:read': 'Pregled navigacije',
  'navigation:write': 'Upravljanje navigacijom'
};
const pages = { users: 1, persons: 1, devices: 1, links: 1, access: 1, consents: 1 };
const rows = { users: [], persons: [], devices: [], links: [], access: [], consents: [] };
let directory = { users: [], persons: [], devices: [] };
const dialog = document.querySelector('#dialog');
const dialogForm = document.querySelector('#dialog-form');
const dialogFields = document.querySelector('#dialog-fields');
const dialogError = document.querySelector('#dialog-error');
const dialogSubmit = document.querySelector('#dialog-submit');
const message = document.querySelector('#message');
let submitting = false;
let activityPage = 1;
let dashboardRefreshInProgress = false;

const activityLabels = {
  sos: 'Primljen SOS signal',
  fall: 'Prijavljen mogući pad',
  device_online: 'Uređaj se povezao',
  device_offline: 'Uređaj je izvan mreže',
  user_created: 'Korisnički račun dodan',
  user_updated: 'Korisnički račun promijenjen',
  person_created: 'Osoba dodana',
  person_updated: 'Podaci osobe promijenjeni',
  device_created: 'Uređaj dodan',
  device_updated: 'Podaci uređaja promijenjeni',
  device_config_updated: 'Postavke uređaja promijenjene',
  device_assignment_updated: 'Povezivanje uređaja promijenjeno',
  device_token_rotated: 'Token uređaja zamijenjen',
  access_created: 'Ovlast dodijeljena',
  access_revoked: 'Ovlast opozvana',
  consent_created: 'Privola evidentirana',
  consent_revoked: 'Privola opozvana'
};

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
        'X-SmartStick-Request': '1',
        ...(body === undefined ? {} : { 'Content-Type': 'application/json' })
      },
      ...(body === undefined ? {} : { body: JSON.stringify(body) })
    });
  } catch {
    throw new Error('Nije moguće povezati se s poslužiteljem.');
  }
  if (response.status === 401) {
    window.location.assign('/admin/prijava');
    throw new Error('Prijava je istekla.');
  }
  const data = await response.json();
  if (!response.ok) throw new Error(data.poruka || 'Zahtjev nije uspio.');
  return data;
}

async function allRecords(path, key) {
  const result = [];
  for (let page = 1; page <= 9999; page++) {
    const data = await api(`${path}?page=${page}`);
    result.push(...data[key]);
    if (!data.hasMore) return result;
  }
  throw new Error('Nije moguće učitati sve zapise. Obratite se administratoru sustava.');
}

async function loadDirectory() {
  const [users, persons, devices] = await Promise.all([
    allRecords('/api/users', 'users'),
    allRecords('/api/persons', 'persons'),
    allRecords('/api/devices', 'devices')
  ]);
  directory = { users, persons, devices };
}

function badge(active, activeText = 'Aktivan', inactiveText = 'Neaktivan') {
  return node('span', active ? activeText : inactiveText, `badge ${active ? 'active' : 'inactive'}`);
}

function actionButton(label, action, id, danger = false) {
  const button = node('button', label, `button small ${danger ? 'danger' : 'secondary'}`);
  button.type = 'button';
  button.dataset.action = action;
  button.dataset.id = id;
  return button;
}

function cell(value) {
  const td = document.createElement('td');
  if (value instanceof Node) td.append(value);
  else td.textContent = value ?? '–';
  return td;
}

function renderRows(key, data, columns) {
  rows[key] = data;
  const body = document.querySelector(`#${key}-body`);
  body.replaceChildren();
  if (!data.length) {
    const row = document.createElement('tr');
    const empty = node('td', 'Nema zapisa za prikaz.', 'muted');
    empty.colSpan = columns;
    row.append(empty);
    body.append(row);
    return;
  }
  for (const item of data) {
    const row = document.createElement('tr');
    let values;
    if (key === 'users') {
      const actions = node('div', undefined, 'row-actions');
      if (item.role === 'user') actions.append(actionButton('Uredi', 'edit-user', item.id));
      values = [`${item.name} ${item.surname}`, item.email, item.role === 'admin' ? 'Administrator' : 'Skrbnik', badge(item.isActive), actions];
    } else if (key === 'persons') {
      values = [`${item.name} ${item.surname}`, badge(item.isActive), formatDate(item.createdAt), actionButton('Uredi', 'edit-person', item._id)];
    } else if (key === 'devices') {
      const actions = node('div', undefined, 'row-actions');
      actions.append(actionButton('Uredi', 'edit-device', item._id), actionButton('Novi token', 'rotate-device', item._id));
      values = [item.deviceId, item.serialNumber, item.status === 'online' ? 'Na mreži' : 'Izvan mreže', badge(item.isActive), actions];
    } else if (key === 'links') {
      const person = directory.persons.find((entry) => entry._id === item.assignedPersonId);
      const actions = node('div', undefined, 'row-actions');
      if (item.assignedPersonId && item.isActive) actions.append(actionButton('Odspoji', 'unlink-device', item._id, true));
      const personCell = node('div');
      personCell.append(node('div', person ? `${person.name} ${person.surname}` : item.assignedPersonId ? 'Osoba nije dostupna' : 'Nije povezan'));
      if (item.assignedPersonId && !item.assignmentId) {
        personCell.append(node('small', 'Dodjela nije potvrđena za SOS. Provjerite osobu i ponovno spremite povezivanje.', 'assignment-warning'));
      }
      values = [item.deviceId, personCell, actions];
    } else {
      const user = directory.users.find((entry) => entry.id === item.userId);
      const person = directory.persons.find((entry) => entry._id === item.personId);
      const actions = node('div', undefined, 'row-actions');
      if (key === 'consents') actions.append(actionButton('Detalji', 'consent-details', item._id));
      if (item.isActive) actions.append(actionButton('Opozovi', `revoke-${key}`, item._id, true));
      values = [
        user ? `${user.name} ${user.surname}` : 'Korisnik nije dostupan',
        person ? `${person.name} ${person.surname}` : 'Osoba nije dostupna',
        item.permissions.map((permission) => permissionLabels[permission] || 'Nepoznata ovlast').join(', '),
        badge(item.isActive, 'Aktivna', 'Opozvana'), actions
      ];
    }
    row.append(...values.map(cell));
    body.append(row);
  }
}

function formatDate(value) {
  return value ? new Date(value).toLocaleDateString('hr-HR') : '–';
}

function renderPagination(key, data) {
  const container = document.querySelector(`#${key}-pagination`);
  const previous = actionButton('Prethodna', 'page', key);
  previous.dataset.direction = '-1';
  previous.disabled = pages[key] <= 1;
  const next = actionButton('Sljedeća', 'page', key);
  next.dataset.direction = '1';
  next.disabled = !data.hasMore;
  container.replaceChildren(node('span', `Stranica ${data.page}`), previous, next);
}

async function loadList(key) {
  const configs = {
    users: ['/api/users', 'users', 5],
    persons: ['/api/persons', 'persons', 4],
    devices: ['/api/devices', 'devices', 5],
    links: ['/api/devices', 'devices', 3],
    access: ['/api/access', 'records', 5],
    consents: ['/api/consents', 'records', 5]
  };
  const [path, property, columns] = configs[key];
  const data = await api(`${path}?page=${pages[key]}`);
  renderRows(key, data[property], columns);
  renderPagination(key, data);
}

async function loadDashboard() {
  const [stats] = await Promise.all([api('/api/admin/dashboard'), loadActivities()]);
  for (const key of ['users', 'persons', 'devices', 'online', 'offline']) {
    document.querySelector(`#stat-${key}`).textContent = stats[key];
  }
}

async function loadActivities() {
  const list = document.querySelector('#activity-list');
  let data;
  try {
    data = await api(`/api/admin/activity?page=${activityPage}`);
  } catch (error) {
    list.replaceChildren(node('p', 'Događaje nije moguće učitati.', 'empty'));
    throw error;
  }
  if (!data.activities.length) {
    list.replaceChildren(node('p', 'Nema zabilježenih događaja.', 'empty'));
  } else {
    list.replaceChildren(...data.activities.map((activity) => {
      const item = node('div', undefined, 'activity-item');
      const content = node('div');
      const label = activityLabels[activity.type] || 'Nepoznat događaj';
      content.append(node('strong', label));
      if (activity.deviceId) content.append(node('p', `Uređaj: ${activity.deviceId}`, 'muted'));
      const timestamp = node('time', new Date(activity.createdAt).toLocaleString('hr-HR'), 'muted');
      timestamp.dateTime = activity.createdAt;
      item.append(content, timestamp);
      return item;
    }));
  }
  const previous = actionButton('Prethodna', 'activity-page', '');
  previous.dataset.direction = '-1';
  previous.disabled = activityPage <= 1;
  const next = actionButton('Sljedeća', 'activity-page', '');
  next.dataset.direction = '1';
  next.disabled = !data.hasMore;
  document.querySelector('#activity-pagination').replaceChildren(
    node('span', `Stranica ${data.page}`), previous, next
  );
}

async function loadSection(section) {
  if (section === 'dashboard') return loadDashboard();
  if (section === 'connections') {
    await loadDirectory();
    return Promise.all(['links', 'access', 'consents'].map(loadList));
  }
  return loadList(section);
}

async function navigate() {
  const requested = window.location.hash.slice(1);
  const section = Object.hasOwn(sections, requested) ? requested : 'dashboard';
  document.querySelectorAll('.view').forEach((view) => { view.hidden = view.id !== section; });
  document.querySelectorAll('.navigation a').forEach((link) => {
    const active = link.dataset.section === section;
    link.classList.toggle('active', active);
    if (active) link.setAttribute('aria-current', 'page');
    else link.removeAttribute('aria-current');
  });
  document.querySelector('#breadcrumb').textContent = sections[section];
  message.hidden = true;
  try {
    await loadSection(section);
  } catch (error) {
    notify(error.message, true);
  }
}

function addField(field) {
  const label = node('label', undefined, field.type === 'checkbox' ? 'check-label' : undefined);
  const input = document.createElement(field.type === 'textarea' ? 'textarea' : field.type === 'select' ? 'select' : 'input');
  if (input.tagName === 'INPUT') input.type = field.type || 'text';
  input.name = field.name;
  input.required = Boolean(field.required);
  if (field.type === 'checkbox') {
    input.checked = Boolean(field.value);
    label.append(input, node('span', field.label));
  } else {
    label.append(node('span', field.label));
    if (field.type === 'select') {
      for (const option of field.options) {
        const element = node('option', option.label);
        element.value = option.value;
        input.append(element);
      }
    }
    if (field.value !== undefined) input.value = field.value;
    if (field.maxLength) input.maxLength = field.maxLength;
    if (field.minLength) input.minLength = field.minLength;
    if (field.autocomplete) input.autocomplete = field.autocomplete;
    label.append(input);
  }
  dialogFields.append(label);
  if (field.help) dialogFields.append(node('p', field.help, 'form-help'));
}

function showToken(token) {
  document.querySelector('#dialog-title').textContent = 'Tajni token uređaja';
  dialogFields.replaceChildren(
    node('p', 'Kopirajte i sigurno sačuvajte token. Nakon zatvaranja više ga nije moguće prikazati.', 'form-help'),
    node('pre', token, 'token-value')
  );
  dialogError.hidden = true;
  dialogSubmit.textContent = 'Razumijem';
  dialogForm.onsubmit = (event) => { event.preventDefault(); dialog.close(); };
}

function showForm(title, fields, submit, successMessage = 'Promjene su spremljene.') {
  document.querySelector('#dialog-title').textContent = title;
  dialogFields.replaceChildren();
  fields.forEach(addField);
  dialogError.hidden = true;
  dialogSubmit.textContent = 'Spremi';
  dialogForm.onsubmit = async (event) => {
    event.preventDefault();
    if (submitting) return;
    submitting = true;
    dialog.querySelectorAll('button').forEach((button) => { button.disabled = true; });
    dialogError.hidden = true;
    try {
      const formData = new FormData(dialogForm);
      const result = await submit(formData);
      notify(successMessage);
      if (result?.token) showToken(result.token);
      else dialog.close();
      try {
        const current = window.location.hash.slice(1) || 'dashboard';
        await loadSection(Object.hasOwn(sections, current) ? current : 'dashboard');
      } catch (error) {
        notify(`Promjena je spremljena, ali osvježavanje nije uspjelo: ${error.message}`, true);
      }
    } catch (error) {
      dialogError.textContent = error.message;
      dialogError.hidden = false;
    } finally {
      submitting = false;
      dialog.querySelectorAll('button').forEach((button) => { button.disabled = false; });
    }
  };
  dialog.showModal();
}

function userForm(user) {
  const editing = Boolean(user);
  const fields = [
    { name: 'name', label: 'Ime', required: true, maxLength: 100, value: user?.name },
    { name: 'surname', label: 'Prezime', required: true, maxLength: 100, value: user?.surname },
    { name: 'email', label: 'E-adresa', type: 'email', required: true, maxLength: 254, value: user?.email }
  ];
  if (editing) fields.push(
    { name: 'phone', label: 'Telefon', maxLength: 30, value: user.phone || '' },
    { name: 'isActive', label: 'Račun je aktivan', type: 'checkbox', value: user.isActive }
  );
  else fields.push({ name: 'password', label: 'Početna lozinka', type: 'password', required: true, minLength: 12, maxLength: 72, autocomplete: 'new-password', help: 'Najmanje 12 znakova i najviše 72 UTF-8 bajta.' });
  showForm(editing ? 'Uredi korisnika' : 'Dodaj korisnika', fields, (data) => api(editing ? `/api/users/${user.id}` : '/api/users', {
    method: editing ? 'PATCH' : 'POST',
    body: editing
      ? { name: data.get('name'), surname: data.get('surname'), email: data.get('email'), phone: data.get('phone'), isActive: data.has('isActive') }
      : { name: data.get('name'), surname: data.get('surname'), email: data.get('email'), password: data.get('password') }
  }));
}

function personForm(person) {
  const fields = [
    { name: 'name', label: 'Ime', required: true, maxLength: 100, value: person?.name },
    { name: 'surname', label: 'Prezime', required: true, maxLength: 100, value: person?.surname }
  ];
  if (person) fields.push({ name: 'isActive', label: 'Osoba je aktivna', type: 'checkbox', value: person.isActive, help: 'Ponovna aktivacija može vratiti ranije dodijeljeni pristup.' });
  showForm(person ? 'Uredi osobu' : 'Dodaj osobu', fields, (data) => api(person ? `/api/persons/${person._id}` : '/api/persons', {
    method: person ? 'PATCH' : 'POST',
    body: { name: data.get('name'), surname: data.get('surname'), ...(person ? { isActive: data.has('isActive') } : {}) }
  }));
}

function deviceForm(device) {
  const fields = [
    { name: 'deviceId', label: 'Oznaka uređaja', required: true, maxLength: 100, value: device?.deviceId },
    { name: 'serialNumber', label: 'Serijski broj', required: true, maxLength: 100, value: device?.serialNumber },
    { name: 'firmwareVersion', label: 'Verzija softvera uređaja', maxLength: 100, value: device?.firmwareVersion || '' }
  ];
  if (device) fields.push({ name: 'isActive', label: 'Uređaj je aktivan', type: 'checkbox', value: device.isActive });
  showForm(device ? 'Uredi uređaj' : 'Dodaj uređaj', fields, (data) => {
    const body = { deviceId: data.get('deviceId'), serialNumber: data.get('serialNumber') };
    if (data.get('firmwareVersion')) body.firmwareVersion = data.get('firmwareVersion');
    else if (device) body.firmwareVersion = null;
    if (device) body.isActive = data.has('isActive');
    return api(device ? `/api/devices/${device._id}` : '/api/devices', { method: device ? 'PATCH' : 'POST', body });
  });
}

function selectField(name, label, options) {
  return { name, label, type: 'select', required: true, options: [{ value: '', label: 'Odaberite…' }, ...options] };
}

function linkForm() {
  const devices = directory.devices.filter((device) => device.isActive).map((device) => ({ value: device._id, label: device.deviceId }));
  const persons = directory.persons.filter((person) => person.isActive).map((person) => ({ value: person._id, label: `${person.name} ${person.surname}` }));
  showForm('Poveži uređaj s osobom', [
    selectField('deviceId', 'Uređaj', devices),
    selectField('personId', 'Osoba', persons)
  ], (data) => {
    const device = directory.devices.find((entry) => entry._id === data.get('deviceId'));
    const personId = data.get('personId');
    if (device?.assignedPersonId && device.assignedPersonId !== personId &&
        !window.confirm('Uređaj je već povezan s drugom osobom. Zamijeniti povezivanje?')) {
      throw new Error('Povezivanje nije promijenjeno.');
    }
    return api(`/api/devices/${device._id}/person`, { method: 'PUT', body: { personId } });
  });
}

function grantForm(consent) {
  const users = directory.users.filter((user) => user.role === 'user' && user.isActive).map((user) => ({ value: user.id, label: `${user.name} ${user.surname} (${user.email})` }));
  const persons = directory.persons.filter((person) => person.isActive).map((person) => ({ value: person._id, label: `${person.name} ${person.surname}` }));
  const fields = [
    selectField('userId', 'Skrbnik', users),
    selectField('personId', 'Osoba', persons),
    { name: 'person:read', label: 'Pregled osobe', type: 'checkbox' },
    { name: 'device:read', label: 'Pregled uređaja', type: 'checkbox' },
    { name: 'location:read', label: 'Pregled lokacije i povijesti', type: 'checkbox' },
    { name: 'sensor:read', label: 'Pregled senzorskih podataka', type: 'checkbox' },
    { name: 'notification:read', label: 'Pregled obavijesti', type: 'checkbox' },
    { name: 'navigation:read', label: 'Pregled navigacijskih sesija i ruta', type: 'checkbox' },
    { name: 'navigation:write', label: 'Stvaranje i upravljanje navigacijskim sesijama', type: 'checkbox', help: 'Za navigaciju su također potrebne ovlasti za pregled osobe i lokacije.' }
  ];
  if (consent) fields.push(
    { name: 'notice', label: 'Tekst privole', type: 'textarea', required: true, minLength: 10, maxLength: 2000 },
    { name: 'evidenceReference', label: 'Oznaka dokaza', required: true, maxLength: 200, help: 'Nemojte unositi dodatne osobne podatke.' },
    { name: 'consentedAt', label: 'Vrijeme stvarnog davanja privole', type: 'datetime-local', required: true },
    { name: 'attested', label: 'Potvrđujem da je osoba stvarno i dobrovoljno dala ovu privolu.', type: 'checkbox', required: true }
  );
  showForm(consent ? 'Evidentiraj privolu' : 'Dodijeli ovlast', fields, (data) => {
    const permissions = Object.keys(permissionLabels).filter((permission) => data.has(permission));
    if (!permissions.length) throw new Error('Odaberite najmanje jednu ovlast.');
    const body = { userId: data.get('userId'), personId: data.get('personId'), permissions };
    if (consent) {
      const date = new Date(data.get('consentedAt'));
      if (Number.isNaN(date.getTime())) throw new Error('Unesite valjano vrijeme davanja privole.');
      Object.assign(body, { attested: data.has('attested'), notice: data.get('notice'), evidenceReference: data.get('evidenceReference'), consentedAt: date.toISOString() });
    }
    return api(consent ? '/api/consents' : '/api/access', { method: 'POST', body });
  });
}

function consentDetails(record) {
  document.querySelector('#dialog-title').textContent = 'Detalji privole';
  dialogFields.replaceChildren(
    node('strong', 'Tekst privole'),
    node('p', record.notice),
    node('strong', 'Oznaka dokaza'),
    node('p', record.evidenceReference),
    node('strong', 'Vrijeme davanja'),
    node('p', new Date(record.consentedAt).toLocaleString('hr-HR'))
  );
  dialogError.hidden = true;
  dialogSubmit.textContent = 'Zatvori';
  dialogForm.onsubmit = (event) => { event.preventDefault(); dialog.close(); };
  dialog.showModal();
}

dialog.addEventListener('cancel', (event) => { if (submitting) event.preventDefault(); });
dialog.addEventListener('close', () => {
  if (!dialog.open) {
    dialogFields.replaceChildren();
    dialogForm.onsubmit = null;
  }
});
window.addEventListener('hashchange', navigate);
window.setInterval(async () => {
  const section = window.location.hash.slice(1) || 'dashboard';
  if (document.hidden || section !== 'dashboard' || dashboardRefreshInProgress) return;
  dashboardRefreshInProgress = true;
  try {
    await loadDashboard();
  } catch (error) {
    notify(`Osvježavanje pregleda nije uspjelo: ${error.message}`, true);
  } finally {
    dashboardRefreshInProgress = false;
  }
}, 30000);

document.addEventListener('click', async (event) => {
  const button = event.target.closest('button');
  if (!button || button.disabled) return;
  const action = button.dataset.action;
  const id = button.dataset.id;
  try {
    if (action === 'close-dialog') return dialog.close();
    if (button.dataset.refresh) return await loadSection(button.dataset.refresh);
    if (action === 'activity-page') {
      const previousPage = activityPage;
      activityPage += Number(button.dataset.direction);
      try { await loadActivities(); } catch (error) { activityPage = previousPage; throw error; }
    } else if (action === 'page') {
      pages[id] += Number(button.dataset.direction);
      try { await loadList(id); } catch (error) { pages[id] -= Number(button.dataset.direction); throw error; }
    } else if (action === 'create-user') userForm();
    else if (action === 'edit-user') userForm(rows.users.find((user) => user.id === id));
    else if (action === 'create-person') personForm();
    else if (action === 'edit-person') personForm(rows.persons.find((person) => person._id === id));
    else if (action === 'create-device') deviceForm();
    else if (action === 'edit-device') deviceForm(rows.devices.find((device) => device._id === id));
    else if (['link-device', 'create-access', 'create-consent'].includes(action)) {
      button.disabled = true;
      try {
        await loadDirectory();
        if (action === 'link-device') linkForm();
        else grantForm(action === 'create-consent');
      } finally {
        button.disabled = false;
      }
    }
    else if (action === 'consent-details') consentDetails(rows.consents.find((record) => record._id === id));
    else if (action === 'rotate-device' && window.confirm('Stari token uređaja prestat će vrijediti. Nastaviti?')) {
      showForm('Zamijeni token uređaja', [{ name: 'confirm', label: 'Potvrđujem zamjenu tokena.', type: 'checkbox', required: true }],
        () => api(`/api/devices/${id}/rotate-token`, { method: 'POST' }));
    } else if (action === 'unlink-device' && window.confirm('Odspojiti uređaj od osobe?')) {
      await api(`/api/devices/${id}/person`, { method: 'PUT', body: { personId: null } });
      notify('Uređaj je odspojen.');
      await loadSection('connections');
    } else if ((action === 'revoke-access' || action === 'revoke-consents') && window.confirm('Opozvati ovaj zapis? Drugi aktivni temelj pristupa ostaje na snazi.')) {
      await api(`/api/${action === 'revoke-access' ? 'access' : 'consents'}/${id}`, { method: 'DELETE' });
      notify('Zapis je opozvan.');
      await loadSection('connections');
    } else if (button.id === 'logout') {
      await api('/api/auth/logout', { method: 'POST' });
      window.location.assign('/admin/prijava');
    }
  } catch (error) {
    notify(error.message, true);
  }
});

async function start() {
  try {
    const { user } = await api('/api/auth/me');
    document.querySelector('#account-name').textContent = `${user.name} ${user.surname}`;
    await navigate();
  } catch (error) {
    notify(error.message, true);
  }
}

start();
