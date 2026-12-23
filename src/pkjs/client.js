'use strict';

var usage = require('./usage');

var BALANCE_URL = 'https://ollama.com/api/balance';
var TIMEOUT_MS = 15000;

/**
 * GET authentifié. Appelle `done(message)` une seule fois, avec le message à envoyer à la montre.
 * Sur iPhone, l'XMLHttpRequest de l'app Pebble n'a ni propriété `timeout` ni `event.target` :
 * on gère le délai ici et on lit le résultat sur l'objet lui-même.
 */
function fetchBalance(apiKey, account, done) {
  var xhr = new XMLHttpRequest();
  var finished = false;

  function finish(message) {
    if (finished) return;
    finished = true;
    clearTimeout(timer);
    done(message);
  }

  function fail(status, code) {
    finish(usage.errorMessage(status, account, code));
  }

  var timer = setTimeout(function () {
    fail(usage.STATUS.OFFLINE);
    xhr.abort();
  }, TIMEOUT_MS);

  xhr.onload = function () {
    var status = usage.statusForHttp(xhr.status);
    if (status !== usage.STATUS.OK) return fail(status, xhr.status);
    var message;
    try {
      message = usage.snapshotMessage(usage.parseBalance(xhr.responseText), account, Math.floor(Date.now() / 1000));
    } catch (e) {
      return fail(usage.STATUS.FORMAT);
    }
    finish(message);
  };
  xhr.onerror = function () { fail(usage.STATUS.OFFLINE); };
  xhr.ontimeout = xhr.onerror;

  xhr.open('GET', BALANCE_URL, true);
  xhr.setRequestHeader('Authorization', 'Bearer ' + apiKey);
  xhr.setRequestHeader('Accept', 'application/json');
  xhr.send();
}

module.exports = { fetchBalance: fetchBalance };
