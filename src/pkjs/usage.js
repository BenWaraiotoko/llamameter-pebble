'use strict';

// Lecture de GET https://ollama.com/api/balance, avec les mêmes règles que l'app iOS
// (Shared/UsageModels.swift) : décodage tolérant, puis refus d'une réponse invraisemblable
// plutôt qu'affichage d'une valeur fausse.

// Mêmes valeurs que UsageStatus et UsagePlan dans src/c/usage.h.
var STATUS = { OK: 0, NO_KEY: 1, UNAUTHORIZED: 2, OFFLINE: 3, RATE_LIMITED: 4, HTTP: 5, FORMAT: 6 };
var PLAN = { QUOTAS: 1, CREDITS: 2 };

// Part utilisée transmise à la montre en dix-millièmes, -1 si inconnue (pas de nombres à virgule).
var UNKNOWN = -1;
var FULL = 10000;

/** Nombre JSON ou texte (« "4.32" »), sinon null. */
function toNumber(value) {
  if (typeof value === 'string' && value.trim() !== '') value = Number(value);
  return typeof value === 'number' && isFinite(value) ? value : null;
}

/** Date ISO 8601 (nanosecondes comprises) ou timestamp Unix, en secondes ; 0 si absente ou illisible. */
function toUnix(value) {
  var ms = NaN;
  if (typeof value === 'number') {
    ms = value > 1e12 ? value : value * 1000;
  } else if (typeof value === 'string') {
    ms = Date.parse(value.replace(/(\.\d{3})\d+/, '$1'));
  }
  return isFinite(ms) && ms > 0 ? Math.floor(ms / 1000) : 0;
}

function toShare(used) {
  return Math.round(Math.min(Math.max(used, 0), 1) * FULL);
}

/** Fenêtre de quota : l'API donne la part restante (0 à 100), on affiche la part utilisée. */
function parseWindow(raw) {
  var remaining = raw ? toNumber(raw.remaining_percent) : null;
  if (remaining === null) return null;
  var used = 1 - remaining / 100;
  // Très au-delà de 0–100 % : l'API a probablement changé d'unité.
  if (used < -0.5 || used > 1.5) throw new Error('quota invraisemblable');
  return { used: toShare(used), resetsAt: toUnix(raw.resets_at) };
}

/** « $72.50 » ou « 72,50 $ », avec 3 décimales sous 0,10 $ pour ne pas afficher « 0,00 $ » à tort. */
function dollars(value, french) {
  var parts = Math.abs(value).toFixed(value > 0 && value < 0.1 ? 3 : 2).split('.');
  var units = parts[0].replace(/\B(?=(\d{3})+$)/g, french ? ' ' : ',');
  var sign = value < 0 ? '-' : '';
  return french ? sign + units + ',' + parts[1] + ' $' : sign + '$' + units + '.' + parts[1];
}

/** Lève une erreur si le format est inconnu. */
function parseBalance(text) {
  var root = JSON.parse(text);
  var included = (root && root.included) || {};
  var session = parseWindow(included.session);
  var weekly = parseWindow(included.weekly);
  var purchased = root && root.purchased ? toNumber(root.purchased.balance_usd) : null;

  if (session || weekly) {
    return { plan: PLAN.QUOTAS, session: session, weekly: weekly, purchased: purchased };
  }

  var balance = toNumber(included.balance_usd);
  var allowance = toNumber(included.allowance_usd);
  if (balance === null || allowance === null || allowance < 0) throw new Error('format inconnu');
  return {
    plan: PLAN.CREDITS,
    balance: balance,
    allowance: allowance,
    used: allowance > 0 ? toShare(1 - balance / allowance) : UNKNOWN,
    resetsAt: toUnix(included.period && included.period.until),
    purchased: purchased
  };
}

/** Message pour la montre. Tous les champs sont présents : un champ absent garderait l'ancienne valeur. */
function snapshotMessage(usage, account, fetchedAt, french) {
  var isQuotas = usage.plan === PLAN.QUOTAS;
  var session = usage.session || { used: UNKNOWN, resetsAt: 0 };
  var weekly = usage.weekly || { used: UNKNOWN, resetsAt: 0 };
  return {
    STATUS: STATUS.OK,
    ACCOUNT: account,
    FETCHED_AT: fetchedAt,
    PLAN: usage.plan,
    SESSION_USED: session.used,
    SESSION_RESET: session.resetsAt,
    WEEKLY_USED: weekly.used,
    WEEKLY_RESET: weekly.resetsAt,
    CREDITS_USED: isQuotas ? UNKNOWN : usage.used,
    CREDITS_RESET: isQuotas ? 0 : usage.resetsAt,
    CREDITS_BALANCE: isQuotas ? '' : dollars(usage.balance, french),
    CREDITS_ALLOWANCE: isQuotas || usage.allowance <= 0 ? '' : dollars(usage.allowance, french),
    PURCHASED: usage.purchased > 0 ? dollars(usage.purchased, french) : ''
  };
}

function errorMessage(status, account, httpCode) {
  return { STATUS: status, ACCOUNT: account, HTTP_CODE: httpCode || 0 };
}

/** Statut correspondant à un code HTTP (0 : aucune réponse reçue). */
function statusForHttp(code) {
  if (code >= 200 && code < 300) return STATUS.OK;
  if (code === 0) return STATUS.OFFLINE;
  if (code === 401 || code === 403) return STATUS.UNAUTHORIZED;
  if (code === 429) return STATUS.RATE_LIMITED;
  return STATUS.HTTP;
}

module.exports = {
  STATUS: STATUS,
  PLAN: PLAN,
  UNKNOWN: UNKNOWN,
  toUnix: toUnix,
  dollars: dollars,
  parseBalance: parseBalance,
  snapshotMessage: snapshotMessage,
  errorMessage: errorMessage,
  statusForHttp: statusForHttp
};
