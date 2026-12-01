#pragma once
const char kIndexHtml[] PROGMEM = R"HTML(
<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>XIAO Caméra</title><style>
*{box-sizing:border-box}body{margin:0;background:#111b20;color:#eaf1f3;font:16px system-ui}
main{max-width:980px;margin:auto;padding:20px}section{background:#1b292f;padding:18px;border-radius:12px;margin:14px 0}
h1,h2{margin:0 0 12px}h2{font-size:1.15rem}button,input,select{font:inherit;padding:8px;border-radius:6px;border:1px solid #71898e}
button{cursor:pointer;background:#d9ebe7;color:#102624}button:disabled{opacity:.5;cursor:default}
.primary{background:#80dfba}.danger{background:#ffd3c6}.row{display:flex;flex-wrap:wrap;gap:10px;align-items:end}
label{display:grid;gap:4px}input[type=number]{width:8em}img{max-width:100%;display:block;border-radius:6px}
#video{margin:12px auto 0}#gallery{display:grid;grid-template-columns:repeat(auto-fit,minmax(120px,1fr));gap:10px;margin-top:12px}
figure{margin:0}figcaption{text-align:center;font-size:.85rem}p{margin:8px 0}
</style></head><body><main>
<h1>XIAO Caméra</h1><p id="state" role="status">Connexion…</p>
<section><h2>Vidéo en direct</h2><button id="live" aria-pressed="false">Activer le direct</button>
<img id="video" alt="Vidéo en direct" hidden></section>
<section><h2>Prise de vue programmée</h2>
<form id="schedule" class="row">
<label>Intervalle (s)<input id="interval" type="number" value="10" min="1" max="86400" required></label>
<label>Mode<select id="mode"><option value="finite">Durée définie</option><option value="infinite">En continu</option></select></label>
<label>Durée (min)<input id="duration" type="number" value="5" min="1" max="525600" required></label>
<button id="start" class="primary">Démarrer</button><button type="button" id="stop">Arrêter</button>
<button type="button" id="shot">Prendre un cliché</button></form></section>
<section><h2>Clichés sur la carte SD</h2><div class="row">
<button id="newer">Plus récents</button><button id="older">Plus anciens</button></div>
<div id="gallery"></div></section>
<section><h2>Carte mémoire</h2><div class="row">
<button id="erase" class="danger">Effacer les clichés</button>
<button id="format" class="danger">Formater toute la carte (FAT32)</button>
</div></section></main>
<script>
const el = id => document.getElementById(id);
let latest = 0, page = 0, generation = 0, busy = false, refreshing = false;
let current = {sd:false,running:false,status:'Connexion…'};
function controls() {
  for (const id of ['start','shot','erase']) el(id).disabled = busy || current.running || !current.sd;
  el('format').disabled = busy || current.running;
  el('stop').disabled = busy || !current.running;
}
function gallery() {
  const top = Math.max(0, latest - page * 12);
  el('older').disabled = top <= 12;
  el('newer').disabled = !page;
  el('gallery').replaceChildren();
  for (let id = top; id > Math.max(0, top - 12); id--) {
    const tile = document.createElement('figure');
    const link = document.createElement('a');
    const image = new Image();
    const caption = document.createElement('figcaption');
    link.href = '/photo?id=' + id + '&v=' + generation;
    link.target = '_blank';
    link.rel = 'noopener';
    image.alt = 'Cliché ' + id;
    image.loading = 'lazy';
    image.onerror = () => tile.remove();
    image.src = link.href;
    caption.textContent = 'Cliché ' + id;
    link.append(image);
    tile.append(link, caption);
    el('gallery').append(tile);
  }
}
async function refresh(force = false) {
  if ((!force && busy) || refreshing) return;
  refreshing = true;
  try {
    const response = await fetch('/info', {cache:'no-store'});
    if (!response.ok) throw Error();
    current = await response.json();
    el('state').textContent = (current.sd ? 'SD prête · ' : 'SD indisponible · ') + current.status;
    if (force || latest !== current.last) {
      latest = current.last;
      page = Math.min(page, Math.max(0, Math.ceil(latest / 12) - 1));
      gallery();
    }
  } catch { el('state').textContent = 'Connexion à la caméra interrompue'; }
  finally { refreshing = false; controls(); }
}
async function action(path) {
  if (busy) return;
  busy = true;
  controls();
  try {
    const response = await fetch(path, {method:'POST', headers:{'X-Camera':'local'}});
    if (!response.ok) throw Error(await response.text());
    if (path === '/erase' || path === '/format') { page = 0; generation++; }
    await refresh(true);
  } catch (error) { alert(error.message); }
  finally { busy = false; controls(); }
}
el('mode').onchange = () => { el('duration').disabled = el('mode').value === 'infinite'; };
el('schedule').onsubmit = event => {
  event.preventDefault();
  const duration = el('duration').disabled ? 0 : Number(el('duration').value) * 60;
  action('/start?i=' + el('interval').value + '&d=' + duration);
};
el('stop').onclick = () => action('/stop');
el('shot').onclick = () => action('/shot');
el('older').onclick = () => { page++; gallery(); };
el('newer').onclick = () => { page--; gallery(); };
el('erase').onclick = () => {
  if (confirm('Effacer définitivement les clichés de la caméra ?')) action('/erase');
};
el('format').onclick = () => {
  if (prompt('Toutes les données de la carte seront perdues. Tapez FORMATER pour confirmer.') === 'FORMATER') action('/format');
};
el('live').onclick = () => {
  const video = el('video');
  video.hidden = !video.hidden;
  el('live').setAttribute('aria-pressed', String(!video.hidden));
  el('live').textContent = video.hidden ? 'Activer le direct' : 'Couper le direct';
  if (video.hidden) video.removeAttribute('src');
  else video.src = 'http://' + location.hostname + ':81/stream';
};
gallery();
controls();
refresh();
setInterval(refresh, 2000);
</script></body></html>)HTML";
