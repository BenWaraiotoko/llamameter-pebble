'use strict';

var client = require('./client');
var config = require('./config');
var settings = require('./settings');
var usage = require('./usage');

// Ollama accepte 10 requêtes par minute et par utilisateur, tous appareils confondus.
var MIN_INTERVAL_MS = 6000;
var SEND_ATTEMPTS = 3;

var requestId = 0;     // une réponse d'une requête remplacée est ignorée
var inFlight = false;
var startedAt = 0;
var lastMessage = null;
var sendId = 0;        // un nouvel envoi annule les nouvelles tentatives du précédent

function send(message) {
  var id = ++sendId;
  var attempts = 0;
  (function attempt() {
    attempts++;
    Pebble.sendAppMessage(message, null, function () {
      if (id === sendId && attempts < SEND_ATTEMPTS) setTimeout(attempt, 1000);
    });
  })();
}

/** `force` : la clé vient de changer, la requête en cours et l'intervalle minimal ne comptent plus. */
function refresh(force) {
  var account = settings.get();
  if (!account) {
    requestId++;
    inFlight = false;
    lastMessage = null;
    send(usage.errorMessage(usage.STATUS.NO_KEY, 0));
    return;
  }
  if (!force && inFlight) return;
  if (!force && lastMessage && Date.now() - startedAt < MIN_INTERVAL_MS) {
    send(lastMessage);
    return;
  }

  var id = ++requestId;
  inFlight = true;
  startedAt = Date.now();
  client.fetchBalance(account.apiKey, account.account, function (message) {
    if (id !== requestId) return;
    inFlight = false;
    lastMessage = message;
    send(message);
  });
}

Pebble.addEventListener('ready', function () { refresh(false); });

Pebble.addEventListener('appmessage', function () { refresh(false); });

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(config.url(settings.get() !== null));
});

Pebble.addEventListener('webviewclosed', function (e) {
  var response = config.parseResponse(e && e.response);
  if (!response) return;
  if (response.action === 'delete') {
    settings.clear();
  } else {
    var apiKey = settings.normalize(response.apiKey);
    if (!apiKey) return;
    settings.save(apiKey);
  }
  refresh(true);
});
