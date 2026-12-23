'use strict';

// Page de réglages embarquée (URL data:) : rien n'est chargé depuis un serveur.
// La clé enregistrée n'est jamais réinjectée dans la page, seule sa présence est indiquée.

var ENGLISH = {
  code: 'en',
  saved: '✓ An API key is saved.',
  key: 'Ollama API key',
  replace: 'Replace the API key',
  keep: 'Leave empty to keep it',
  invalid: 'Paste a valid key, with no spaces or accents.',
  language: 'Language',
  auto: 'Automatic',
  save: 'Save',
  remove: 'Delete the key',
  create: 'Create a key just for your watch on ollama.com, in Settings → Keys. You can revoke it later without affecting your other keys.',
  storage: 'The key stays on your phone, in the Pebble app’s data (not in the system’s secure keychain), and is only sent to ollama.com.',
  independent: 'LlamaMeter is an independent project. It is not affiliated with, endorsed or sponsored by Ollama.'
};
var FRENCH = {
  code: 'fr',
  saved: '✓ Une clé est enregistrée.',
  key: 'Clé API Ollama',
  replace: 'Remplacer la clé API',
  keep: 'Laisse vide pour la garder',
  invalid: 'Colle une clé valide, sans espace ni accent.',
  language: 'Langue',
  auto: 'Automatique',
  save: 'Enregistrer',
  remove: 'Supprimer la clé',
  create: 'Crée une clé réservée à la montre sur ollama.com, dans Settings → Keys. Tu pourras la révoquer sans toucher aux autres.',
  storage: 'La clé reste sur ton téléphone, dans les données de l’app Pebble (pas dans le trousseau sécurisé du système), et n’est envoyée qu’à ollama.com.',
  independent: 'LlamaMeter est un projet indépendant, ni affilié à Ollama, ni approuvé ou sponsorisé par Ollama.'
};

function option(value, label, selected) {
  return '<option value="' + value + '"' + (value === selected ? ' selected' : '') + '>' + label + '</option>';
}

/** `language` : choix enregistré, « auto », « en » ou « fr ». */
function page(hasKey, french, language) {
  var text = french ? FRENCH : ENGLISH;
  return [
    '<!DOCTYPE html><html lang="', text.code, '"><head><meta charset="utf-8">',
    '<meta name="viewport" content="width=device-width,initial-scale=1">',
    '<title>LlamaMeter</title><style>',
    'body{margin:0;padding:24px 20px;background:#000;color:#fff;font:17px/1.45 -apple-system,system-ui,sans-serif}',
    'h1{font-size:28px;margin:0 0 20px}',
    '.card{background:#161616;border-radius:16px;padding:18px;margin-bottom:16px}',
    'label{display:block;font-weight:600;margin-bottom:8px}',
    'input,select{box-sizing:border-box;width:100%;padding:13px;border:1px solid #444;border-radius:10px;background:#000;color:#fff;font:16px ui-monospace,monospace}',
    'select{font-family:inherit;-webkit-appearance:none;appearance:none}#language-label{margin-top:18px}',
    '.select{position:relative}.select:after{content:"▾";position:absolute;right:16px;top:11px;color:#b0b0b0;pointer-events:none}',
    'button{width:100%;padding:14px;border:0;border-radius:12px;font:600 17px -apple-system,system-ui,sans-serif;margin-top:12px}',
    '#save{background:#7399ff;color:#000;margin-top:18px}#delete{background:#2a1416;color:#ff6b70}',
    'p{margin:0 0 10px;color:#b0b0b0;font-size:15px}p:last-child{margin:0}',
    '.ok{color:#40db8c}#error{color:#ff6b70;margin-top:10px}',
    '</style></head><body><h1>LlamaMeter</h1>',
    '<form class="card" id="form">',
    hasKey ? '<p class="ok">' + text.saved + '</p>' : '',
    '<label for="key">', hasKey ? text.replace : text.key, '</label>',
    '<input id="key" type="password" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false" placeholder="',
    hasKey ? text.keep : '', '">',
    '<p id="error" role="alert" hidden>', text.invalid, '</p>',
    '<label for="language" id="language-label">', text.language, '</label>',
    '<div class="select"><select id="language">', option('auto', text.auto, language), option('en', 'English', language),
    option('fr', 'Français', language), '</select></div>',
    '<button id="save" type="submit">', text.save, '</button>',
    hasKey ? '<button id="delete" type="button">' + text.remove + '</button>' : '',
    '</form><div class="card">',
    '<p>', text.create, '</p><p>', text.storage, '</p><p>', text.independent, '</p>',
    '</div><script>',
    // L'émulateur ouvre la page dans un navigateur et attend la réponse sur un port local.
    'var m=/[?&]return_to=([^&]*)/.exec(location.search),r=m?decodeURIComponent(m[1]):"";',
    'if(!/^http:\\/\\/localhost:\\d+\\//.test(r))r="pebblejs://close#";',
    'function done(o){location.href=r+encodeURIComponent(JSON.stringify(o))}',
    'document.getElementById("form").onsubmit=function(e){e.preventDefault();',
    'var k=document.getElementById("key").value.trim();',
    // Une clé déjà enregistrée peut être gardée en laissant le champ vide.
    'if(!(', hasKey ? 'k===""||' : '', '/^[\\x21-\\x7e]+$/.test(k))){document.getElementById("error").hidden=false;return}',
    'done({action:"save",apiKey:k,language:document.getElementById("language").value})};',
    'var d=document.getElementById("delete");if(d)d.onclick=function(){done({action:"delete"})};',
    '</script></body></html>'
  ].join('');
}

function url(hasKey, french, language) {
  return 'data:text/html;charset=utf-8,' + encodeURIComponent(page(hasKey, french, language));
}

/** Réponse de la page, ou null si elle a été fermée sans rien changer. */
function parseResponse(response) {
  if (!response) return null;
  var candidates = [response];
  try { candidates.push(decodeURIComponent(response)); } catch (e) { /* déjà décodée */ }
  for (var i = 0; i < candidates.length; i++) {
    try {
      var parsed = JSON.parse(candidates[i]);
      if (parsed && (parsed.action === 'save' || parsed.action === 'delete')) return parsed;
    } catch (e) { /* essai suivant */ }
  }
  return null;
}

module.exports = { page: page, url: url, parseResponse: parseResponse };
