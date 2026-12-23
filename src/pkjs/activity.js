'use strict';

// Lecture de GET https://ollama.com/api/usage?range=30d&group_by=model, avec les mêmes règles que
// l'app iOS (RequestActivity dans Shared/UsageModels.swift). Les jours sont des jours UTC, comme l'API.

var usage = require('./usage');

var DAY = 86400;
// 7 derniers jours et aujourd'hui, comme l'app iOS. Même valeur que ACTIVITY_DAYS dans src/c/activity.h.
var RECENT_DAYS = 8;
// Mêmes valeurs que ACTIVITY_MODELS et la taille de ModelShare dans src/c/activity.h.
var MODEL_ROWS = 5;
var NAME_SIZE = 28;

function toCount(value) {
  return typeof value === 'number' && value >= 0 && Math.floor(value) === value ? value : null;
}

/** Entrées sans nom ou sans compte valide ignorées ; null si l'API n'a pas donné le détail. */
function parseModels(groups) {
  if (!Array.isArray(groups)) return null;
  return groups.map(function (group) {
    return { name: group && group.model, requests: toCount(group && group.request_count) };
  }).filter(function (model) {
    return typeof model.name === 'string' && model.name !== '' && model.requests !== null;
  });
}

function parseOther(remainder) {
  return toCount(remainder && remainder.request_count) || 0;
}

/** Lève une erreur si la réponse n'est pas exploitable : la montre garde alors les chiffres précédents. */
function parseActivity(text) {
  var root = JSON.parse(text);
  if (!root || root.granularity !== 'day' || !Array.isArray(root.buckets) || !root.buckets.length) {
    throw new Error('format inconnu');
  }
  var previous = 0;
  var days = root.buckets.map(function (bucket) {
    var start = usage.toUnix(bucket && bucket.from);
    var requests = toCount(bucket && bucket.request_count);
    if (start <= previous || requests === null) throw new Error('jour illisible');
    previous = start;
    return {
      day: Math.floor(start / DAY),
      requests: requests,
      models: parseModels(bucket.groups) || [],
      other: parseOther(bucket.remainder)
    };
  });
  var end = usage.toUnix(root.until) || usage.toUnix(root.buckets[root.buckets.length - 1].until);
  if (!end) throw new Error('période illisible');

  var totals = root.totals || {};
  var total = toCount(totals.request_count);
  return {
    lastDay: Math.floor(end / DAY),
    days: days,
    total: total !== null ? total : sumRequests(days),
    models: parseModels(totals.groups),
    other: parseOther(totals.remainder)
  };
}

function sumRequests(items) {
  return items.reduce(function (sum, item) { return sum + item.requests; }, 0);
}

/** Les `RECENT_DAYS` derniers jours, le dernier en cours. Un jour absent de la réponse compte 0. */
function recentDays(activity) {
  var byDay = {};
  activity.days.forEach(function (day) { byDay[day.day] = day; });
  var days = [];
  for (var day = activity.lastDay - RECENT_DAYS + 1; day <= activity.lastDay; day++) {
    days.push(byDay[day] || { day: day, requests: 0, models: [], other: 0 });
  }
  return days;
}

/**
 * Au plus `MODEL_ROWS` lignes triées par nombre de requêtes. Au-delà, la dernière réunit les autres
 * modèles, sous un nom vide que la montre traduit. `share` : part du total de la période, en dix-millièmes.
 */
function modelRows(models, other, total) {
  var rows = models.filter(function (model) { return model.requests > 0; }).sort(function (a, b) {
    return b.requests - a.requests || (a.name < b.name ? -1 : 1);
  });
  var kept = rows.length + (other > 0 ? 1 : 0) > MODEL_ROWS ? MODEL_ROWS - 1 : rows.length;
  other += sumRequests(rows.slice(kept));
  rows = rows.slice(0, kept);
  if (other > 0) rows.push({ name: '', requests: other });

  // Total de la période, ou à défaut la somme du détail (jamais de part au-delà de 100 %).
  var denominator = Math.max(total, sumRequests(rows));
  return rows.map(function (row) {
    return { name: row.name, requests: row.requests, share: Math.round(row.requests / denominator * 10000) };
  });
}

function recentModelRows(activity) {
  var days = recentDays(activity);
  var byName = Object.create(null);
  var other = 0;
  days.forEach(function (day) {
    other += day.other;
    day.models.forEach(function (model) { byName[model.name] = (byName[model.name] || 0) + model.requests; });
  });
  var models = Object.keys(byName).map(function (name) { return { name: name, requests: byName[name] }; });
  return modelRows(models, other, sumRequests(days));
}

function uint32(value) {
  return [value & 255, (value >>> 8) & 255, (value >>> 16) & 255, (value >>> 24) & 255];
}

/** Tableau de `ModelShare` (src/c/activity.h) : nom sur 28 octets terminé par 0, requêtes, part. */
function encodeRows(rows) {
  var bytes = [];
  for (var i = 0; i < MODEL_ROWS; i++) {
    var row = rows[i] || { name: '', requests: 0, share: 0 };
    var name = row.name.replace(/[^\x20-\x7e]/g, '?').slice(0, NAME_SIZE - 1);
    for (var c = 0; c < NAME_SIZE; c++) bytes.push(c < name.length ? name.charCodeAt(c) : 0);
    bytes = bytes.concat(uint32(row.requests), uint32(row.share));
  }
  return bytes;
}

function activityMessage(activity, account, fetchedAt) {
  var days = recentDays(activity);
  var message = {
    ACTIVITY_STATUS: usage.STATUS.OK,
    ACCOUNT: account,
    FETCHED_AT: fetchedAt,
    // 1er janvier 1970 : un jeudi (0 : dimanche).
    ACTIVITY_WEEKDAY: (activity.lastDay + 4) % 7,
    ACTIVITY_DAYS: days.reduce(function (bytes, day) { return bytes.concat(uint32(day.requests)); }, []),
    ACTIVITY_TOTAL: activity.total,
    ACTIVITY_HAS_MODELS: activity.models ? 1 : 0
  };
  if (activity.models) {
    message.MODELS_RECENT = encodeRows(recentModelRows(activity));
    message.MODELS_MONTH = encodeRows(modelRows(activity.models, activity.other, activity.total));
  }
  return message;
}

function errorMessage(status, account, httpCode) {
  return { ACTIVITY_STATUS: status, ACCOUNT: account, HTTP_CODE: httpCode || 0 };
}

module.exports = {
  parseActivity: parseActivity,
  recentDays: recentDays,
  recentModelRows: recentModelRows,
  modelRows: modelRows,
  encodeRows: encodeRows,
  activityMessage: activityMessage,
  errorMessage: errorMessage
};
