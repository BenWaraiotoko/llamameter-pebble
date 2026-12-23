'use strict';

// Page de réglages embarquée (URL data:) : rien n'est chargé depuis un serveur.
// La clé enregistrée n'est jamais réinjectée dans la page, seule sa présence est indiquée.

function page(hasKey) {
  return [
    '<!DOCTYPE html><html lang="fr"><head><meta charset="utf-8">',
    '<meta name="viewport" content="width=device-width,initial-scale=1">',
    '<title>LlamaMeter</title><style>',
    'body{margin:0;padding:24px 20px;background:#000;color:#fff;font:17px/1.45 -apple-system,system-ui,sans-serif}',
    'h1{font-size:28px;margin:0 0 20px}',
    '.card{background:#161616;border-radius:16px;padding:18px;margin-bottom:16px}',
    'label{display:block;font-weight:600;margin-bottom:8px}',
    'input{box-sizing:border-box;width:100%;padding:13px;border:1px solid #444;border-radius:10px;background:#000;color:#fff;font:16px ui-monospace,monospace}',
    'button{width:100%;padding:14px;border:0;border-radius:12px;font:600 17px -apple-system,system-ui,sans-serif;margin-top:12px}',
    '#save{background:#7399ff;color:#000}#delete{background:#2a1416;color:#ff6b70}',
    'p{margin:0 0 10px;color:#b0b0b0;font-size:15px}p:last-child{margin:0}',
    '.ok{color:#40db8c}#error{color:#ff6b70;margin-top:10px}',
    '</style></head><body><h1>LlamaMeter</h1>',
    '<form class="card" id="form">',
    hasKey ? '<p class="ok">✓ Une clé est enregistrée.</p>' : '',
    '<label for="key">', hasKey ? 'Remplacer la clé API' : 'Clé API Ollama', '</label>',
    '<input id="key" type="password" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false">',
    '<p id="error" role="alert" hidden>Colle une clé valide, sans espace ni accent.</p>',
    '<button id="save" type="submit">Enregistrer</button>',
    hasKey ? '<button id="delete" type="button">Supprimer la clé</button>' : '',
    '</form><div class="card">',
    '<p>Crée une clé réservée à la montre sur ollama.com, dans Settings → Keys. Tu pourras la révoquer sans toucher aux autres.</p>',
    '<p>Elle reste sur ton iPhone, dans les données de l’app Pebble (pas dans le trousseau), et n’est envoyée qu’à ollama.com.</p>',
    '</div><script>',
    // L'émulateur ouvre la page dans un navigateur et attend la réponse sur un port local.
    'var m=/[?&]return_to=([^&]*)/.exec(location.search),r=m?decodeURIComponent(m[1]):"";',
    'if(!/^http:\\/\\/localhost:\\d+\\//.test(r))r="pebblejs://close#";',
    'function done(o){location.href=r+encodeURIComponent(JSON.stringify(o))}',
    'document.getElementById("form").onsubmit=function(e){e.preventDefault();',
    'var k=document.getElementById("key").value.trim();',
    'if(!/^[\\x21-\\x7e]+$/.test(k)){document.getElementById("error").hidden=false;return}',
    'done({action:"save",apiKey:k})};',
    'var d=document.getElementById("delete");if(d)d.onclick=function(){done({action:"delete"})};',
    '</script></body></html>'
  ].join('');
}

function url(hasKey) {
  return 'data:text/html;charset=utf-8,' + encodeURIComponent(page(hasKey));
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
