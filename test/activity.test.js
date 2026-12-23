'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const activity = require('../src/pkjs/activity');

const sample = fs.readFileSync(path.join(__dirname, 'fixtures/usage-30d.json'), 'utf8');
const day = (date, requests, extra) => ({ from: `${date}T00:00:00Z`, request_count: requests, ...extra });
const response = (buckets, extra) => JSON.stringify({ granularity: 'day', until: '2026-10-07T09:24:53.029346533Z', buckets, ...extra });
const model = (name, requests) => ({ model: name, request_count: requests });

function decode(bytes) {
  const buffer = Buffer.from(bytes);
  const rows = [];
  for (let i = 0; i < buffer.length; i += 36) {
    rows.push([buffer.toString('latin1', i, i + 28).replace(/\0.*$/s, ''), buffer.readUInt32LE(i + 28), buffer.readUInt32LE(i + 32)]);
  }
  return rows;
}

test('exemple réel : cohérent avec les données brutes', () => {
  const raw = JSON.parse(sample);
  const message = activity.activityMessage(activity.parseActivity(sample), 7, 1000);
  const days = Buffer.from(message.ACTIVITY_DAYS);
  assert.equal(days.length, 8 * 4);
  assert.deepEqual([...Array(8).keys()].map((i) => days.readUInt32LE(i * 4)), raw.buckets.slice(-8).map((b) => b.request_count));
  assert.equal(message.ACTIVITY_WEEKDAY, new Date('2026-10-07T00:00:00Z').getUTCDay());
  assert.equal(message.ACTIVITY_TOTAL, 825);
  assert.deepEqual(decode(message.MODELS_MONTH), [
    ['gpt-oss:120b', 484, 5867], ['qwen3-coder:480b', 235, 2848], ['web_search', 106, 1285], ['', 0, 0], ['', 0, 0],
  ]);
  const recent = {};
  for (const b of raw.buckets.slice(-8)) for (const g of b.groups) recent[g.model] = (recent[g.model] || 0) + g.request_count;
  for (const [name, requests] of decode(message.MODELS_RECENT).filter((r) => r[0])) assert.equal(requests, recent[name], name);
});

test('jours absents à 0, fenêtre calée sur la fin de la période', () => {
  const parsed = activity.parseActivity(response([day('2026-09-20', 99), day('2026-10-02', 4), day('2026-10-07', 6)]));
  assert.deepEqual(activity.recentDays(parsed).map((d) => d.requests), [0, 0, 4, 0, 0, 0, 0, 6]);
  assert.equal(parsed.total, 109);
  assert.equal(parsed.models, null);
});

test('au plus 5 lignes, le reste réuni sous un nom vide, que la montre traduit', () => {
  const six = ['a', 'b', 'c', 'd', 'e', 'f'].map((name, i) => ({ name, requests: 10 - i }));
  const rows = activity.modelRows(six, 3, 48);
  assert.deepEqual(rows.map((r) => [r.name, r.requests]), [['a', 10], ['b', 9], ['c', 8], ['d', 7], ['', 14]]);
  assert.equal(activity.modelRows(six.slice(0, 5), 0, 40).length, 5);
  assert.deepEqual(activity.modelRows(six.slice(0, 5), 1, 41).map((r) => r.name), ['a', 'b', 'c', 'd', '']);
});

test('parts : jamais au-delà de 100 %, ordre stable, modèles à 0 ignorés', () => {
  const rows = activity.modelRows([{ name: 'b', requests: 5 }, { name: 'a', requests: 5 }, { name: 'z', requests: 0 }], 0, 1);
  assert.deepEqual(rows, [{ name: 'a', requests: 5, share: 5000 }, { name: 'b', requests: 5, share: 5000 }]);
  assert.deepEqual(activity.modelRows([], 0, 0), []);
});

test('groupes illisibles ignorés sans perdre les requêtes par jour', () => {
  const parsed = activity.parseActivity(response([day('2026-10-07', 20, { groups: 'illisible', remainder: { request_count: 5 } })], {
    totals: { request_count: 20, groups: [model('glm-5.3', 12), { request_count: 3 }, model('kimi-k3', -1), null], remainder: { request_count: 5 } },
  }));
  assert.deepEqual(parsed.models, [{ name: 'glm-5.3', requests: 12 }]);
  assert.deepEqual(activity.recentModelRows(parsed), [{ name: '', requests: 5, share: 2500 }]);
});

test('noms de modèle inattendus', () => {
  const parsed = activity.parseActivity(response([day('2026-10-07', 3, { groups: [model('constructor', 1), model('__proto__', 2)] })]));
  assert.deepEqual(activity.recentModelRows(parsed).map((r) => [r.name, r.requests]), [['__proto__', 2], ['constructor', 1]]);
  const [[name]] = decode(activity.encodeRows([{ name: 'modèle-au-nom-vraiment-très-long:671b', requests: 1, share: 1 }]));
  assert.equal(name, 'mod?le-au-nom-vraiment-tr?s');
});

test('réponse inexploitable refusée', () => {
  for (const text of ['', 'null', '{}', response([]), response([day('2026-10-07', -1)]), response([day('2026-10-07', 1.5)]),
    response([day('hier', 1)]), response([day('2026-10-07', 1), day('2026-10-06', 1)]),
    response([day('2026-10-07', 1)], { granularity: 'hour' }), response([day('2026-10-07', 1)], { until: null })]) {
    assert.throws(() => activity.parseActivity(text), undefined, text);
  }
});
