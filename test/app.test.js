'use strict';

// index.js entier, avec des doubles de Pebble, XMLHttpRequest et localStorage limités
// à ce que l'app Pebble propose sur iPhone (ni `fetch`, ni `event.target`, ni `timeout`).

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const PKJS = path.join(__dirname, '../src/pkjs');
const balance = fs.readFileSync(path.join(__dirname, 'fixtures/balance-legacy.json'), 'utf8');
const usage30d = fs.readFileSync(path.join(__dirname, 'fixtures/usage-30d.json'), 'utf8');
const KEY = 'sk-secret-de-test';

function start(t, stored = {}, { phone = 'en-US', watch = 'en_US' } = {}) {
  t.mock.timers.enable({ apis: ['setTimeout', 'Date'], now: Date.parse('2026-10-07T10:00:00Z') });
  const app = { store: new Map(Object.entries(stored)), sent: [], requests: [], opened: [], sendFails: 0, acks: true };
  const handlers = {};
  global.localStorage = {
    getItem: (k) => (app.store.has(k) ? app.store.get(k) : null),
    setItem: (k, v) => app.store.set(k, String(v)),
    removeItem: (k) => app.store.delete(k),
  };
  Object.defineProperty(global, 'navigator', { value: { language: phone }, configurable: true });
  global.Pebble = {
    getActiveWatchInfo: () => (watch ? { language: watch } : null),
    addEventListener: (name, fn) => { handlers[name] = fn; },
    openURL: (url) => app.opened.push(url),
    sendAppMessage: (message, ok, fail) => {
      app.sent.push(message);
      if (app.sendFails > 0) { app.sendFails--; fail({}); } else if (app.acks) ok({});
    },
  };
  global.XMLHttpRequest = class {
    constructor() { this.status = 0; this.headers = {}; this.aborted = false; }
    open(method, url) { this.method = method; this.url = url; }
    setRequestHeader(name, value) { this.headers[name] = value; }
    send() { app.requests.push(this); }
    abort() { this.aborted = true; }
    respond(status, text) { this.status = status; this.responseText = text; this.onload({ type: 'load' }); }
  };
  for (const file of fs.readdirSync(PKJS)) delete require.cache[path.join(PKJS, file)];
  require(path.join(PKJS, 'index.js'));
  app.emit = (name, event = {}) => handlers[name](event);
  app.save = (apiKey) => app.emit('webviewclosed', { response: JSON.stringify({ action: 'save', apiKey }) });
  app.last = () => app.sent[app.sent.length - 1];
  return app;
}
const withKey = { apiKey: KEY, account: '7' };

test('sans clé : aucun appel réseau', (t) => {
  const app = start(t);
  app.emit('ready');
  assert.equal(app.requests.length, 0);
  assert.deepEqual(app.sent, [{ STATUS: 1, ACCOUNT: 0, HTTP_CODE: 0, LANGUAGE: 0 }]);
});

test('avec une clé : quotas puis activité, à ollama.com, et la clé ne part jamais vers la montre', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  assert.equal(app.requests.length, 1);
  app.requests[0].respond(200, balance);
  assert.deepEqual([app.last().STATUS, app.last().ACCOUNT], [0, 7]);
  app.requests[1].respond(200, usage30d);
  assert.deepEqual([app.last().ACTIVITY_STATUS, app.last().ACCOUNT, app.last().STATUS], [0, 7, undefined]);
  assert.deepEqual(app.requests.map((r) => `${r.method} ${r.url} ${r.headers.Authorization}`), [
    `GET https://ollama.com/api/balance Bearer ${KEY}`,
    `GET https://ollama.com/api/usage?range=30d&group_by=model Bearer ${KEY}`,
  ]);
  assert.equal(app.sent.length, 2);
  assert.ok(!JSON.stringify(app.sent).includes(KEY));
});

test('détail par modèle refusé (400) : repli sans détail', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.requests[0].respond(200, balance);
  app.requests[1].respond(400, '');
  assert.equal(app.requests[2].url, 'https://ollama.com/api/usage?range=30d');
  app.requests[2].respond(200, JSON.stringify({ granularity: 'day', until: '2026-10-07T09:00:00Z',
    buckets: [{ from: '2026-10-07T00:00:00Z', request_count: 5 }] }));
  assert.equal(app.last().ACTIVITY_HAS_MODELS, 0);
  assert.equal(app.last().MODELS_RECENT, undefined);
  assert.equal(app.last().ACTIVITY_TOTAL, 5);
});

test('activité en échec : signalée à part, les quotas restent valables', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.requests[0].respond(200, balance);
  app.requests[1].onerror({ type: 'error' });
  assert.equal(app.sent[0].STATUS, 0);
  assert.deepEqual(app.last(), { ACTIVITY_STATUS: 3, ACCOUNT: 7, HTTP_CODE: 0, LANGUAGE: 0 });
});

test('quotas en échec : l’activité n’est pas demandée', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.requests[0].respond(429, '');
  assert.equal(app.requests.length, 1);
});

test('un seul message à la fois vers la montre', (t) => {
  const app = start(t, withKey);
  const acks = [];
  global.Pebble.sendAppMessage = (message, ok) => { app.sent.push(message); acks.push(ok); };
  app.emit('ready');
  app.requests[0].respond(200, balance);
  app.requests[1].respond(200, usage30d);
  assert.equal(app.sent.length, 1);
  acks[0]({});
  assert.equal(app.sent.length, 2);
});

test('tous les champs envoyés sont déclarés dans package.json, et aucun ne porte la clé', (t) => {
  const { pebble } = require('../package.json');
  const app = start(t, withKey);
  app.emit('ready');
  app.requests[0].respond(200, balance);
  app.requests[1].respond(200, usage30d);
  app.save('sk-autre');
  app.requests[2].respond(500, '');
  for (const message of app.sent) {
    for (const name of Object.keys(message)) assert.ok(pebble.messageKeys.includes(name), name);
  }
  assert.ok(!pebble.messageKeys.some((name) => /key/i.test(name)));
  assert.deepEqual(pebble.usesPermissions.map((p) => p.parameters.domains), [['ollama.com']]);
});

test('erreurs HTTP, réseau et format', (t) => {
  for (const [act, status, code] of [
    [(r) => r.respond(401, ''), 2, 401],
    [(r) => r.respond(429, ''), 4, 429],
    [(r) => r.respond(503, ''), 5, 503],
    [(r) => r.respond(200, '<html>'), 6, 0],
    [(r) => r.onerror({ type: 'error' }), 3, 0],
  ]) {
    const app = start(t, withKey);
    app.emit('ready');
    act(app.requests[0]);
    assert.deepEqual(app.last(), { LANGUAGE: 0, STATUS: status, ACCOUNT: 7, HTTP_CODE: code });
    t.mock.timers.reset();
  }
});

test('sans réponse après 15 s : hors ligne, et une réponse tardive est ignorée', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  t.mock.timers.tick(15000);
  assert.equal(app.last().STATUS, 3);
  assert.ok(app.requests[0].aborted);
  app.requests[0].respond(200, balance);
  assert.equal(app.sent.length, 1);
});

test('Select répété : pas plus d’une actualisation toutes les 12 s', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.emit('appmessage');
  assert.equal(app.requests.length, 1, 'requête déjà en cours');
  app.requests[0].respond(200, balance);
  app.emit('appmessage');
  assert.equal(app.requests.length, 2, 'activité en cours');
  app.requests[1].respond(200, usage30d);
  app.emit('appmessage');
  assert.equal(app.requests.length, 2);
  assert.equal(app.sent.length, 4, 'la montre reçoit quand même les deux réponses');
  t.mock.timers.tick(12000);
  app.emit('appmessage');
  assert.equal(app.requests.length, 3);
});

test('hors ligne : Select réessaie tout de suite', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.requests[0].onerror({ type: 'error' });
  app.emit('appmessage');
  assert.equal(app.requests.length, 2);
});

test('nouvelle clé : nouveau compte, et la réponse de l’ancienne est ignorée', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.save('  sk-nouvelle\n');
  assert.equal(app.requests[1].headers.Authorization, 'Bearer sk-nouvelle');
  app.requests[0].respond(200, balance);
  assert.equal(app.sent.length, 0);
  app.requests[1].respond(200, balance);
  assert.notEqual(app.last().ACCOUNT, 7);
  assert.ok(app.last().ACCOUNT > 0 && app.last().ACCOUNT <= 0x7fffffff);
});

test('clé supprimée : effacée du téléphone, réponse en cours ignorée', (t) => {
  const app = start(t, withKey);
  app.emit('ready');
  app.emit('webviewclosed', { response: '{"action":"delete"}' });
  app.requests[0].respond(200, balance);
  assert.equal(app.store.size, 0);
  assert.deepEqual(app.sent, [{ STATUS: 1, ACCOUNT: 0, HTTP_CODE: 0, LANGUAGE: 0 }]);
});

test('réglages fermés sans enregistrer, réponse illisible ou clé invalide : rien ne change', (t) => {
  const app = start(t, withKey);
  for (const response of [undefined, '', 'CANCELLED', '{}', '%', '{"action":"save","apiKey":"a\\nb"}',
    '{"action":"save","apiKey":"clé"}', '{"action":"save"}']) app.emit('webviewclosed', { response });
  assert.equal(app.store.get('apiKey'), KEY);
  assert.equal(app.requests.length, 0);
});

test('réponse des réglages encore encodée (émulateur)', (t) => {
  const app = start(t);
  app.emit('webviewclosed', { response: encodeURIComponent('{"action":"save","apiKey":"sk-x"}') });
  assert.equal(app.store.get('apiKey'), 'sk-x');
});

test('la page de réglages ne contient jamais la clé', (t) => {
  const app = start(t, withKey);
  app.emit('showConfiguration');
  const html = decodeURIComponent(app.opened[0].split(',').slice(1).join(','));
  assert.ok(app.opened[0].startsWith('data:text/html;charset=utf-8,'));
  assert.ok(html.includes('An API key is saved'));
  assert.ok(!html.includes(KEY));
});

test('langue : français si la montre ou le téléphone l’est, sauf choix contraire', (t) => {
  const language = (stored, locales) => {
    const app = start(t, stored, locales);
    app.emit('ready');
    t.mock.timers.reset();
    return app.last().LANGUAGE;
  };
  assert.equal(language({}, { phone: 'en-US', watch: 'en_US' }), 0);
  assert.equal(language({}, { phone: 'fr_FR', watch: 'en_US' }), 1);
  assert.equal(language({}, { phone: 'en-US', watch: 'fr_FR' }), 1);
  assert.equal(language({}, { phone: 'fr', watch: null }), 1);
  assert.equal(language({}, { phone: null, watch: null }), 0);
  assert.equal(language({}, { phone: 'frr-DE', watch: 'de_DE' }), 0);
  assert.equal(language({ language: 'en' }, { phone: 'fr_FR', watch: 'fr_FR' }), 0);
  assert.equal(language({ language: 'fr' }, { phone: 'en-US', watch: 'en_US' }), 1);
});

test('changer de langue garde la clé et le compte, et redemande les montants', (t) => {
  const app = start(t, withKey);
  app.emit('webviewclosed', { response: '{"action":"save","apiKey":"","language":"fr"}' });
  assert.deepEqual(Object.fromEntries(app.store), { ...withKey, language: 'fr' });
  app.requests[0].respond(200, balance);
  assert.deepEqual([app.last().LANGUAGE, app.last().ACCOUNT, app.last().PURCHASED], [1, 7, '3,14 $']);
  app.emit('webviewclosed', { response: '{"action":"save","apiKey":"","language":"auto"}' });
  assert.deepEqual(Object.fromEntries(app.store), withKey);
});

test('page de réglages : langue proposée, champ vide accepté seulement si une clé existe', (t) => {
  const submit = (hasKey, key) => {
    const html = require(path.join(PKJS, 'config.js')).page(hasKey, true, 'fr');
    assert.ok(html.includes('<html lang="fr">') && html.includes('<option value="fr" selected>'));
    const elements = { form: {}, key: { value: key }, error: { hidden: true }, language: { value: 'fr' } };
    const location = { search: '' };
    const document = { getElementById: (id) => elements[id] || null };
    new Function('document', 'location', html.match(/<script>(.*)<\/script>/s)[1])(document, location);
    elements.form.onsubmit({ preventDefault() {} });
    return location.href ? JSON.parse(decodeURIComponent(location.href.replace('pebblejs://close#', ''))) : elements.error;
  };
  assert.deepEqual(submit(true, ''), { action: 'save', apiKey: '', language: 'fr' });
  assert.deepEqual(submit(false, ' sk-x '), { action: 'save', apiKey: 'sk-x', language: 'fr' });
  assert.deepEqual(submit(false, ''), { hidden: false });
  assert.deepEqual(submit(true, 'a b'), { hidden: false });
});

test('envoi à la montre refusé : 3 essais au plus', (t) => {
  const app = start(t);
  app.sendFails = 5;
  app.emit('ready');
  t.mock.timers.tick(1000);
  t.mock.timers.tick(1000);
  t.mock.timers.tick(5000);
  assert.equal(app.sent.length, 3);
});
