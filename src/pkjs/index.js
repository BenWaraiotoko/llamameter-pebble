'use strict';

var client = require('./client');
var config = require('./config');
var settings = require('./settings');
var usage = require('./usage');

// Ollama accepte 10 requêtes par minute et par utilisateur, tous appareils confondus,
// et une actualisation en fait deux.
var MIN_INTERVAL_MS = 12000;
var SEND_ATTEMPTS = 3;

var requestId = 0;      // une réponse d'une requête remplacée est ignorée
var inFlight = false;
var startedAt = 0;
var lastMessages = [];
var queue = [];         // la montre n'accepte qu'un message à la fois
var sending = false;

function send(message) {
  message.LANGUAGE = settings.isFrench() ? 1 : 0;
  queue.push(message);
  if (!sending) sendNext();
}

function sendNext() {
  var message = queue.shift();
  var attempts = 0;
  sending = message !== undefined;
  if (!sending) return;
  (function attempt() {
    attempts++;
    Pebble.sendAppMessage(message, sendNext, function () {
      if (attempts < SEND_ATTEMPTS) setTimeout(attempt, 1000);
      else sendNext();
    });
  })();
}

/** `force` : la clé ou la langue vient de changer, la requête en cours et l'intervalle minimal ne comptent plus. */
function refresh(force) {
  var account = settings.get();
  if (force || !account) {
    requestId++;
    inFlight = false;
    lastMessages = [];
    queue = [];
  }
  if (!account) {
    send(usage.errorMessage(usage.STATUS.NO_KEY, 0));
    return;
  }
  if (inFlight) return;
  // Hors ligne, rien n'est arrivé jusqu'à Ollama : on peut réessayer tout de suite.
  var reached = lastMessages.length > 0 && lastMessages[0].STATUS !== usage.STATUS.OFFLINE;
  if (reached && Date.now() - startedAt < MIN_INTERVAL_MS) {
    lastMessages.forEach(send);
    return;
  }

  var id = ++requestId;
  inFlight = true;
  startedAt = Date.now();
  lastMessages = [];

  function deliver(message) {
    lastMessages.push(message);
    send(message);
  }
  client.fetchBalance(account.apiKey, account.account, settings.isFrench(), function (balance) {
    if (id !== requestId) return;
    deliver(balance);
    // Comme l'app iOS : si le premier appel échoue, le second n'est pas tenté.
    if (balance.STATUS !== usage.STATUS.OK) {
      inFlight = false;
      return;
    }
    client.fetchActivity(account.apiKey, account.account, function (activity) {
      if (id !== requestId) return;
      inFlight = false;
      deliver(activity);
    });
  });
}

Pebble.addEventListener('ready', function () { refresh(false); });

Pebble.addEventListener('appmessage', function () { refresh(false); });

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(config.url(settings.get() !== null, settings.isFrench(), settings.language()));
});

Pebble.addEventListener('webviewclosed', function (e) {
  var response = config.parseResponse(e && e.response);
  if (!response) return;
  if (response.action === 'delete') {
    settings.clear();
  } else {
    // Champ laissé vide : la clé enregistrée est gardée, seule la langue change.
    var apiKey = settings.normalize(response.apiKey);
    if (!apiKey && (response.apiKey || !response.language)) return;
    if (apiKey) settings.save(apiKey);
    settings.saveLanguage(response.language);
  }
  refresh(true);
});
