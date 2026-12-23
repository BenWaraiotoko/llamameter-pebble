'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const usage = require('../src/pkjs/usage');

const fixture = (name) => fs.readFileSync(path.join(__dirname, 'fixtures', name), 'utf8');
const unix = (iso) => Date.parse(iso) / 1000;
const quotas = (session, extra) => JSON.stringify({ included: { session, ...extra } });

test('abonnement à quotas : part restante convertie en part utilisée', () => {
  const m = usage.snapshotMessage(usage.parseBalance(fixture('balance-legacy.json')), 42, 1000, true);
  assert.deepEqual(m, {
    STATUS: 0, ACCOUNT: 42, FETCHED_AT: 1000, PLAN: 1,
    SESSION_USED: 3550, SESSION_RESET: unix('2026-10-07T13:00:00Z'),
    WEEKLY_USED: 2875, WEEKLY_RESET: unix('2026-10-12T00:00:00Z'),
    CREDITS_USED: -1, CREDITS_RESET: 0, CREDITS_BALANCE: '', CREDITS_ALLOWANCE: '',
    PURCHASED: '3,14 $',
  });
});

test('abonnement à crédits', () => {
  const m = usage.snapshotMessage(usage.parseBalance(fixture('balance-credits.json')), 42, 1000, true);
  assert.deepEqual(m, {
    STATUS: 0, ACCOUNT: 42, FETCHED_AT: 1000, PLAN: 2,
    SESSION_USED: -1, SESSION_RESET: 0, WEEKLY_USED: -1, WEEKLY_RESET: 0,
    CREDITS_USED: 2750, CREDITS_RESET: unix('2026-10-15T09:30:00Z'),
    CREDITS_BALANCE: '72,50 $', CREDITS_ALLOWANCE: '100,00 $', PURCHASED: '25,00 $',
  });
});

test('nombres transmis en texte, fenêtre absente, date absente', () => {
  const u = usage.parseBalance(quotas({ remaining_percent: '91.99' }));
  assert.deepEqual(u.session, { used: 801, resetsAt: 0 });
  const m = usage.snapshotMessage(u, 1, 1);
  assert.equal(m.WEEKLY_USED, -1);
  assert.equal(m.PURCHASED, '');
});

test('léger dépassement ramené entre 0 et 100 %, valeur invraisemblable refusée', () => {
  assert.equal(usage.parseBalance(quotas({ remaining_percent: -3 })).session.used, 10000);
  assert.equal(usage.parseBalance(quotas({ remaining_percent: 100.4 })).session.used, 0);
  assert.throws(() => usage.parseBalance(quotas({ remaining_percent: 6450 })));
});

test('crédits : aucun crédit inclus, solde négatif', () => {
  const none = usage.parseBalance('{"included":{"balance_usd":0,"allowance_usd":0}}');
  assert.equal(none.used, usage.UNKNOWN);
  assert.equal(usage.snapshotMessage(none, 1, 1).CREDITS_ALLOWANCE, '');
  assert.equal(usage.parseBalance('{"included":{"balance_usd":-2,"allowance_usd":100}}').used, 10000);
});

test('format inconnu refusé', () => {
  for (const text of ['', 'null', '[]', '{}', '<html>', '{"included":null}', '{"included":{"balance_usd":5}}',
    '{"included":{"balance_usd":5,"allowance_usd":-1}}', '{"included":{"session":{"remaining_percent":true}}}']) {
    assert.throws(() => usage.parseBalance(text), undefined, text);
  }
});

test('dates : nanosecondes, secondes, millisecondes, illisible', () => {
  assert.equal(usage.toUnix('2026-10-07T09:24:53.029346533Z'), unix('2026-10-07T09:24:53Z'));
  assert.equal(usage.toUnix(1791365093), 1791365093);
  assert.equal(usage.toUnix(1791365093000), 1791365093);
  assert.equal(usage.toUnix('demain'), 0);
  assert.equal(usage.toUnix(undefined), 0);
});

test('montants', () => {
  const values = [1234567.891, 0.042, 0, -3.5];
  assert.deepEqual(values.map((v) => usage.dollars(v, true)), ['1 234 567,89 $', '0,042 $', '0,00 $', '-3,50 $']);
  assert.deepEqual(values.map((v) => usage.dollars(v, false)), ['$1,234,567.89', '$0.042', '$0.00', '-$3.50']);
});

test('codes HTTP', () => {
  const s = usage.STATUS;
  assert.deepEqual([200, 0, 401, 403, 429, 500, 302].map(usage.statusForHttp),
    [s.OK, s.OFFLINE, s.UNAUTHORIZED, s.UNAUTHORIZED, s.RATE_LIMITED, s.HTTP, s.HTTP]);
});
