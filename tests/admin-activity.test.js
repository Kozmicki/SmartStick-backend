const test = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const vm = require('node:vm');

test('prikaz aktivnosti obrađuje praznu stranicu, stranice, grešku i osvježavanje', async () => {
  const elements = new Map();
  const handlers = {};
  class Element {
    constructor() {
      this.children = [];
      this.dataset = {};
      this.textContent = '';
    }
    append(...children) { this.children.push(...children); }
    replaceChildren(...children) { this.children = children; }
    addEventListener() {}
  }
  const document = {
    hidden: false,
    querySelector(selector) {
      if (!elements.has(selector)) elements.set(selector, new Element());
      return elements.get(selector);
    },
    createElement() { return new Element(); },
    addEventListener(name, callback) { handlers[name] = callback; }
  };
  let interval;
  let mode = 'empty';
  const requests = [];
  const context = vm.createContext({
    document,
    window: {
      location: { hash: '', assign() {} },
      addEventListener() {},
      setInterval(callback, delay) {
        assert.equal(delay, 30000);
        interval = callback;
      }
    },
    fetch: async (path) => {
      if (path === '/api/auth/me') return new Promise(() => {});
      requests.push(path);
      if (mode === 'error') throw new Error('offline');
      const data = path === '/api/admin/dashboard'
        ? { users: 0, persons: 0, devices: 0, online: 0, offline: 0 }
        : mode === 'empty'
          ? { activities: [], page: 1, hasMore: false }
          : {
              activities: [{ type: 'sos', deviceId: '123', createdAt: '2026-01-01T12:00:00.000Z' }],
              page: path.endsWith('2') ? 2 : 1,
              hasMore: !path.endsWith('2')
            };
      return { status: 200, ok: true, json: async () => data };
    }
  });
  vm.runInContext(readFileSync(join(__dirname, '../src/public/admin/admin.js'), 'utf8'), context);
  const list = document.querySelector('#activity-list');
  const pagination = document.querySelector('#activity-pagination');

  await context.loadActivities();
  assert.equal(list.children[0].textContent, 'Nema zabilježenih događaja.');
  assert.equal(pagination.children[1].disabled, true);
  assert.equal(pagination.children[2].disabled, true);

  mode = 'records';
  await context.loadActivities();
  assert.equal(list.children[0].children[0].children[0].textContent, 'Primljen SOS signal');
  assert.equal(list.children[0].children[0].children[1].textContent, 'Uređaj: 123');
  const next = pagination.children[2];
  await handlers.click({ target: { closest: () => next } });
  assert.equal(requests.at(-1), '/api/admin/activity?page=2');
  assert.equal(pagination.children[1].disabled, false);
  assert.equal(pagination.children[2].disabled, true);

  mode = 'error';
  await assert.rejects(context.loadActivities(), /povezati/);
  assert.equal(list.children[0].textContent, 'Događaje nije moguće učitati.');

  mode = 'records';
  const count = requests.length;
  await interval();
  assert.deepEqual(requests.slice(count).sort(), ['/api/admin/activity?page=2', '/api/admin/dashboard']);
  document.hidden = true;
  await interval();
  assert.equal(requests.length, count + 2);
});
