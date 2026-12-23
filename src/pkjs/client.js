'use strict';

var activity = require('./activity');
var usage = require('./usage');

var API_URL = 'https://ollama.com/api';
var BALANCE_TIMEOUT_MS = 15000;
var USAGE_TIMEOUT_MS = 10000;

/**
 * GET authentifié. Appelle `done(status, httpCode, text)` une seule fois.
 * Sur iPhone, l'XMLHttpRequest de l'app Pebble n'a ni propriété `timeout` ni `event.target` :
 * on gère le délai ici et on lit le résultat sur l'objet lui-même.
 */
function get(path, apiKey, timeout, done) {
  var xhr = new XMLHttpRequest();
  var finished = false;

  function finish(status, code, text) {
    if (finished) return;
    finished = true;
    clearTimeout(timer);
    done(status, code, text);
  }

  var timer = setTimeout(function () {
    finish(usage.STATUS.OFFLINE, 0);
    xhr.abort();
  }, timeout);

  xhr.onload = function () { finish(usage.statusForHttp(xhr.status), xhr.status, xhr.responseText); };
  xhr.onerror = function () { finish(usage.STATUS.OFFLINE, 0); };
  xhr.ontimeout = xhr.onerror;

  xhr.open('GET', API_URL + path, true);
  xhr.setRequestHeader('Authorization', 'Bearer ' + apiKey);
  xhr.setRequestHeader('Accept', 'application/json');
  xhr.send();
}

function now() {
  return Math.floor(Date.now() / 1000);
}

/** Appelle `done(message)` avec le message de quotas ou d'erreur à envoyer à la montre. */
function fetchBalance(apiKey, account, french, done) {
  get('/balance', apiKey, BALANCE_TIMEOUT_MS, function (status, code, text) {
    if (status !== usage.STATUS.OK) return done(usage.errorMessage(status, account, code));
    var message;
    try {
      message = usage.snapshotMessage(usage.parseBalance(text), account, now(), french);
    } catch (e) {
      message = usage.errorMessage(usage.STATUS.FORMAT, account);
    }
    done(message);
  });
}

/** Appelle `done(message)` avec les requêtes des 30 derniers jours. */
function fetchActivity(apiKey, account, done) {
  function handle(status, code, text) {
    if (status !== usage.STATUS.OK) return done(activity.errorMessage(status, account, code));
    var message;
    try {
      message = activity.activityMessage(activity.parseActivity(text), account, now());
    } catch (e) {
      message = activity.errorMessage(usage.STATUS.FORMAT, account);
    }
    done(message);
  }

  get('/usage?range=30d&group_by=model', apiKey, USAGE_TIMEOUT_MS, function (status, code, text) {
    // 400 : `group_by` refusé. On se contente alors des requêtes par jour.
    if (code === 400) get('/usage?range=30d', apiKey, USAGE_TIMEOUT_MS, handle);
    else handle(status, code, text);
  });
}

module.exports = { fetchBalance: fetchBalance, fetchActivity: fetchActivity };
