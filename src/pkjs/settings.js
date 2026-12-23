'use strict';

// La clé API reste sur l'iPhone, dans le localStorage de l'app Pebble. Elle n'a volontairement
// pas de clé AppMessage dans package.json : elle ne peut pas être envoyée à la montre.

var API_KEY = 'apiKey';
var ACCOUNT = 'account';

function get() {
  var apiKey = localStorage.getItem(API_KEY);
  // `account` est un numéro aléatoire sans rapport avec la clé. Il change avec elle, pour que la
  // montre efface les mesures d'un ancien compte même si elle était éteinte au moment du changement.
  return apiKey ? { apiKey: apiKey, account: Number(localStorage.getItem(ACCOUNT)) } : null;
}

/** Espaces retirés ; null si la clé contient des caractères interdits dans un en-tête HTTP. */
function normalize(apiKey) {
  var trimmed = typeof apiKey === 'string' ? apiKey.trim() : '';
  return /^[\x21-\x7e]+$/.test(trimmed) ? trimmed : null;
}

function save(apiKey) {
  localStorage.setItem(API_KEY, apiKey);
  localStorage.setItem(ACCOUNT, String(1 + Math.floor(Math.random() * 0x7ffffffe)));
}

function clear() {
  localStorage.removeItem(API_KEY);
  localStorage.removeItem(ACCOUNT);
}

module.exports = { get: get, normalize: normalize, save: save, clear: clear };
