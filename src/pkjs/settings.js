'use strict';

// La clé API reste sur le téléphone, dans le localStorage de l'app Pebble. Elle n'a volontairement
// pas de clé AppMessage dans package.json : elle ne peut pas être envoyée à la montre.

var API_KEY = 'apiKey';
var ACCOUNT = 'account';
var LANGUAGE = 'language';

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

/** « fr », « en », ou « auto » si l'utilisateur n'a rien imposé. */
function language() {
  var choice = localStorage.getItem(LANGUAGE);
  return choice === 'fr' || choice === 'en' ? choice : 'auto';
}

function saveLanguage(choice) {
  if (choice === 'fr' || choice === 'en') localStorage.setItem(LANGUAGE, choice);
  else localStorage.removeItem(LANGUAGE);
}

/** En automatique, le français l'emporte dès que la montre ou le téléphone est en français. */
function isFrench() {
  var choice = language();
  if (choice !== 'auto') return choice === 'fr';
  var watch = Pebble.getActiveWatchInfo ? Pebble.getActiveWatchInfo() : null;
  var phone = typeof navigator === 'undefined' ? null : navigator.language;
  return [watch && watch.language, phone].some(function (locale) { return /^fr([-_]|$)/i.test(locale || ''); });
}

module.exports = {
  get: get,
  normalize: normalize,
  save: save,
  clear: clear,
  language: language,
  saveLanguage: saveLanguage,
  isFrench: isFrench
};
