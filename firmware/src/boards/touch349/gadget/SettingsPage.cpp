#ifdef BOARD_TOUCH349

#include "Settings.h"

// The settings page, served at /settings. Self-contained: the phone that opens it does the city search (Open-Meteo
// geocoding) and the station search (Radio Browser) itself, the device only stores the result as text.
const char SETTINGS_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Settings</title>
<style>
:root {
  --bg: #07100f; --panel: #0d1a19; --line: #1c302e; --ghost: #2a4643;
  --text: #cfe9e5; --dim: #7fa29d; --lit: #6ff3e0; --hot: #ff3ea5; --hot-dim: #6b2049;
  --r: 10px;
  color-scheme: dark;
}
* { box-sizing: border-box; }
body { margin: 0; background: var(--bg); color: var(--text); font: 15px/1.45 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 640px; margin: 0 auto; padding: 20px 16px 120px; }
h1 { font: 600 13px/1 ui-monospace, Menlo, monospace; letter-spacing: .18em; color: var(--lit); margin: 8px 0 4px; text-transform: uppercase; }
.sub { color: var(--dim); margin: 0 0 24px; font-size: 13px; }
section { border-top: 1px solid var(--line); padding: 22px 0 6px; }
h2 { font: 600 12px/1 ui-monospace, Menlo, monospace; letter-spacing: .14em; text-transform: uppercase; color: var(--dim); margin: 0 0 14px; }
label { display: block; color: var(--dim); font-size: 13px; margin: 0 0 6px; }
input, select, button { font: inherit; color: inherit; }
input[type=text], input[type=number], input[type=url], input[type=time], select {
  width: 100%; background: var(--panel); border: 1px solid var(--line); border-radius: var(--r); padding: 10px 12px; outline: none;
}
input:focus, select:focus { border-color: var(--lit); }
button { background: var(--panel); border: 1px solid var(--ghost); border-radius: var(--r); padding: 9px 14px; cursor: pointer; }
button:hover { border-color: var(--lit); }
button.primary { background: var(--lit); color: #04201c; border-color: var(--lit); font-weight: 600; }
button.icon { padding: 6px 10px; min-width: 38px; }
button.warn:hover { border-color: var(--hot); color: var(--hot); }
.row { display: flex; gap: 10px; align-items: center; }
.row > * { flex: 1; }
.row > .shrink { flex: 0 0 auto; }
.current { font-size: 17px; margin: 0 0 12px; }
.current b { color: var(--lit); font-weight: 600; }
.results { list-style: none; margin: 8px 0 0; padding: 0; }
.results li { padding: 10px 12px; border: 1px solid var(--line); border-radius: var(--r); margin-top: 6px; cursor: pointer; }
.results li:hover { border-color: var(--lit); }
.results small { color: var(--dim); display: block; }
.seg { display: inline-flex; border: 1px solid var(--ghost); border-radius: var(--r); overflow: hidden; }
.seg button { border: 0; border-radius: 0; background: transparent; padding: 9px 16px; }
.seg button.on { background: var(--lit); color: #04201c; font-weight: 600; }
.grid3 { display: grid; grid-template-columns: repeat(3, 1fr); gap: 10px; }
.group { border: 1px solid var(--line); border-radius: var(--r); padding: 12px; margin-bottom: 12px; }
.group-head { display: grid; grid-template-columns: 96px 1fr auto auto auto; gap: 8px; align-items: center; margin-bottom: 8px; }
.group-head input { padding: 8px 10px; }
.station { display: grid; grid-template-columns: 1fr auto auto auto auto; gap: 6px; align-items: center; padding: 6px 0; border-top: 1px solid var(--line); }
.station .name { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.station .name small { display: block; color: var(--dim); font-size: 12px; overflow: hidden; text-overflow: ellipsis; }
.empty { color: var(--dim); font-size: 13px; padding: 6px 0; }
.pages { display: grid; grid-template-columns: repeat(auto-fill, minmax(150px, 1fr)); gap: 8px; }
.pages label { display: flex; gap: 8px; align-items: center; margin: 0; padding: 9px 12px; border: 1px solid var(--line); border-radius: var(--r); color: var(--text); cursor: pointer; }
.pages label.off { color: var(--dim); }
.pages input { accent-color: var(--lit); width: 18px; height: 18px; margin: 0; }
.hint { color: var(--dim); font-size: 13px; margin: 8px 0 0; }
.add { margin-top: 18px; padding: 14px; border: 1px dashed var(--ghost); border-radius: var(--r); }
.tabs { display: flex; gap: 6px; margin-bottom: 12px; }
.bar { position: fixed; left: 0; right: 0; bottom: 0; background: color-mix(in srgb, var(--bg) 92%, transparent); border-top: 1px solid var(--line); backdrop-filter: blur(6px); }
.bar-in { max-width: 640px; margin: 0 auto; padding: 12px 16px; display: flex; gap: 12px; align-items: center; }
#status { flex: 1; color: var(--dim); font-size: 13px; }
#status.ok { color: var(--lit); } #status.err { color: var(--hot); }
.tools { display: flex; gap: 8px; flex-wrap: wrap; margin-top: 12px; }
</style>
</head>
<body>
<main>
  <h1 id="t-title">Settings</h1>
  <p class="sub" id="t-sub">Changes take effect on the device when you press Save.</p>

  <section>
    <h2 id="t-alarm">Alarm</h2>
    <p class="current"><span id="t-alarm-now">Alarm is</span> <b id="al-now">…</b></p>
    <div class="row" style="flex-wrap:wrap;gap:12px">
      <input id="al-time" type="time" step="60" class="shrink" style="width:auto;font-size:22px;padding:8px 12px">
      <button class="primary shrink" id="al-set">Set</button>
      <div class="seg shrink" id="al-on"><button data-v="on">On</button><button data-v="off">Off</button></div>
    </div>
    <div class="row" style="flex-wrap:wrap;gap:18px;margin-top:14px">
      <div class="shrink"><label id="t-al-sound">Sound</label>
        <div class="seg" id="al-sound"><button data-v="beep">Beeps</button><button data-v="radio">Radio</button></div></div>
      <div style="min-width:200px"><label><span id="t-al-vol">Alarm volume</span> <b id="al-vol-v"></b></label>
        <input id="al-vol" type="range" min="10" max="100" step="5" style="width:100%;accent-color:var(--lit)"></div>
    </div>
    <div class="tools">
      <button id="al-test">Test ring</button>
      <button id="al-stop">Stop ringing</button>
    </div>
    <p class="hint" id="t-alarm-hint">Applied on the device at once, no need to press Save. Every day at this time the alarm starts quiet and grows to the alarm volume within a minute. With beeps a playing radio pauses; afterwards the radio and its volume come back. A tap on the screen stops it.</p>
  </section>

  <section>
    <h2>Spotify</h2>
    <p class="current"><span id="t-sp-now">Spotify:</span> <b id="sp-now">…</b></p>
    <div class="row">
      <input id="sp-id" type="text" placeholder="Client ID" autocomplete="off" spellcheck="false">
      <button class="primary shrink" id="sp-login">Sign in</button>
    </div>
    <div class="row" id="sp-step2" style="margin-top:10px" hidden>
      <input id="sp-code" type="text" placeholder="The address you landed on: http://127.0.0.1:8888/callback?code=…" autocomplete="off" spellcheck="false">
      <button class="primary shrink" id="sp-done">Done</button>
    </div>
    <div class="tools"><button id="sp-logout">Sign out</button></div>
    <p class="hint" id="t-sp-hint">1. At developer.spotify.com/dashboard create an app: Redirect URI http://127.0.0.1:8888/callback, API: Web API. Copy its Client ID into the field above. 2. Press Sign in and allow access. 3. The browser then opens a page that does not load (127.0.0.1…): copy its whole address into the second field and press Done. Applied at once, no need to press Save. Controls need Spotify Premium.</p>
  </section>

  <section>
    <h2>Claude</h2>
    <label id="t-cl-url" for="claude-url">Address of the claude-usage server</label>
    <input id="claude-url" type="text" placeholder="http://192.168.1.10:8787" autocomplete="off" spellcheck="false">
    <p class="hint" id="t-cl-hint">The Claude page shows your plan's 5-hour and weekly limits. They come from the claude-usage relay (server/claude-usage in the firmware repository), which Claude Code on your computers feeds after every answer. Press Save after changing.</p>
  </section>

  <section>
    <h2 id="t-snd">Sound</h2>
    <div class="row" style="flex-wrap:wrap;gap:18px;align-items:center">
      <div class="seg shrink" id="sound"><button data-v="speaker">Built-in speaker</button><button data-v="receiver">Receiver</button></div>
      <b id="rx-now" class="shrink"></b>
    </div>
    <p class="hint" id="t-snd-hint">Receiver: a small box next to your hi-fi speaker (ESP32-C3 + VS1003B, plugged into its AUX / Line in) that plays the radio, the alarm and the beeps in stereo over Wi-Fi. While it is on the network the built-in speaker stays quiet (the alarm rings on both, in case the hi-fi speaker is off); without it the built-in speaker plays. Press Save after changing.</p>
  </section>

  <section>
    <h2 id="t-loc">Location</h2>
    <p class="current"><span id="t-now">Weather and time for</span> <b id="city-now"></b></p>
    <div class="row">
      <input id="city-q" type="text" placeholder="Search a city" autocomplete="off">
      <button class="shrink" id="city-go">Search</button>
    </div>
    <ul class="results" id="city-res"></ul>
  </section>

  <section>
    <h2 id="t-disp">Display</h2>
    <div class="row" style="flex-wrap:wrap;gap:18px">
      <div class="shrink"><label id="t-lang">Language</label>
        <div class="seg" id="lang"><button data-v="en">English</button><button data-v="ru">Русский</button></div></div>
      <div class="shrink"><label id="t-clock">Clock</label>
        <div class="seg" id="h24"><button data-v="1">24 h</button><button data-v="0">12 h</button></div></div>
      <div class="shrink"><label id="t-unit">Temperature</label>
        <div class="seg" id="unit"><button data-v="c">°C</button><button data-v="f">°F</button></div></div>
      <div class="shrink"><label id="t-night">Night dim (screen at 15%)</label>
        <div class="seg" id="night"><button data-v="0">Off</button><button data-v="1">22:00-07:00</button><button data-v="2">23:00-07:00</button><button data-v="3">00:00-08:00</button></div></div>
    </div>
  </section>

  <section>
    <h2 id="t-pages">Pages</h2>
    <p class="hint" id="t-pages-hint" style="margin:0 0 12px">Pages you swipe through on the device. Untick the ones you do not want; the clock and this settings page always stay.</p>
    <div class="pages" id="pages"></div>
  </section>

  <section>
    <h2 id="t-pomo">Focus timer (minutes)</h2>
    <div class="grid3">
      <div><label id="t-focus">Focus</label><input id="focus" type="number" min="1" max="180"></div>
      <div><label id="t-short">Short break</label><input id="short" type="number" min="1" max="60"></div>
      <div><label id="t-long">Long break</label><input id="long" type="number" min="1" max="120"></div>
    </div>
  </section>

  <section>
    <h2 id="t-radio">Radio</h2>
    <p class="hint" id="t-radio-hint" style="margin:0 0 14px">Each group is one button on the radio screen (up to 7). Tapping a button again steps to the next station in it.</p>
    <div id="groups"></div>
    <button id="add-group">+ Group</button>

    <div class="add">
      <div class="tabs"><div class="seg" id="add-mode"><button data-v="search" class="on">Search</button><button data-v="url">Stream URL</button></div></div>
      <div id="add-search">
        <div class="row">
          <input id="st-q" type="text" placeholder="Station name, genre or country" autocomplete="off">
          <button class="shrink" id="st-go">Search</button>
        </div>
        <ul class="results" id="st-res"></ul>
      </div>
      <div id="add-url" hidden>
        <label id="t-st-name">Name (16 letters)</label>
        <input id="st-name" type="text" maxlength="16" style="margin-bottom:10px">
        <label>URL</label>
        <input id="st-url" type="url" placeholder="http://...mp3" style="margin-bottom:10px">
        <div class="row"><button class="shrink" id="st-test">▶ Test</button><button class="shrink" id="st-add">Add</button></div>
      </div>
      <div style="margin-top:12px"><label id="t-into">Add to group</label><select id="st-group"></select></div>
      <p class="hint" id="t-codec">Only MP3 and AAC streams play on the device. Stations marked ? did not report a format: test them first.</p>
    </div>

    <div class="tools">
      <button id="export">Export list</button>
      <button id="import">Import list</button>
      <input id="import-file" type="file" accept=".txt,text/plain" hidden>
    </div>
  </section>
</main>
<div class="bar"><div class="bar-in"><span id="status"></span><button class="primary" id="save">Save</button></div></div>

<script>
const $ = s => document.querySelector(s);
let S = { city: '', lat: 0, lon: 0, lang: 'en', h24: '1', unit: 'c', night: '0', hide: '', sound: 'speaker', claude: '', focus: 25, short: 5, long: 15, groups: [], stations: [] };

const RU = {
  't-title': 'Настройки', 't-sub': 'Изменения применяются на устройстве после нажатия «Сохранить».', 't-loc': 'Город', 't-now': 'Погода и время для',
  't-alarm': 'Будильник', 't-alarm-now': 'Будильник:', 't-al-sound': 'Звук', 't-al-vol': 'Громкость будильника',
  't-alarm-hint': 'Применяется сразу, «Сохранить» нажимать не нужно. Каждый день в это время будильник начинает тихо и за минуту доходит до своей громкости. Со звуком «Сигнал» играющее радио встаёт на паузу, а после будильника радио и его громкость возвращаются. Касание экрана выключает будильник.',
  't-cl-url': 'Адрес сервера claude-usage', 't-cl-hint': 'Экран Claude показывает лимиты вашего тарифа на 5 часов и на неделю. Они берутся с сервера claude-usage (server/claude-usage в репозитории прошивки), куда Claude Code на ваших компьютерах отправляет их после каждого ответа. После изменения нажмите «Сохранить».',
  't-sp-now': 'Spotify:', 't-sp-hint': '1. На developer.spotify.com/dashboard создайте приложение: Redirect URI http://127.0.0.1:8888/callback, API: Web API. Скопируйте его Client ID в поле выше. 2. Нажмите «Войти» и разрешите доступ. 3. Браузер откроет страницу, которая не загрузится (127.0.0.1…): скопируйте её адрес целиком во второе поле и нажмите «Готово». Применяется сразу, «Сохранить» нажимать не нужно. Для управления нужен Spotify Premium.',
  't-snd': 'Звук', 't-snd-hint': 'Приёмник — маленькая коробочка возле колонки (ESP32-C3 + VS1003B, подключена к её AUX / Line in). Радио, будильник и сигналы играют на ней в стерео по Wi-Fi. Пока приёмник в сети, встроенный динамик молчит (будильник звонит на обоих — вдруг колонка выключена); без приёмника играет встроенный динамик. После изменения нажмите «Сохранить».',
  't-disp': 'Экран', 't-lang': 'Язык', 't-clock': 'Часы', 't-unit': 'Температура', 't-night': 'Ночью тише (экран на 15%)', 't-pages': 'Страницы', 't-pages-hint': 'Страницы, которые листаются на устройстве. Снимите галочки с ненужных; часы и эта страница настроек остаются всегда.', 't-pomo': 'Таймер фокуса (минуты)', 't-focus': 'Фокус',
  't-short': 'Короткий перерыв', 't-long': 'Длинный перерыв', 't-radio': 'Радио',
  't-radio-hint': 'Каждая группа — одна кнопка на экране радио (до 7). Повторное нажатие на ту же кнопку переключает на следующую станцию группы.',
  't-st-name': 'Название (16 букв)', 't-into': 'Добавить в группу', 't-codec': 'Устройство играет только потоки MP3 и AAC. У станций со знаком ? формат неизвестен: сначала проверьте.'
};
const EN = {};
document.querySelectorAll('[id^="t-"]').forEach(e => EN[e.id] = e.textContent);
const W = {
  en: { search: 'Search', city: 'Search a city', st: 'Station name, genre or country', save: 'Save', saved: 'Saved. The device is updated.',
        add: 'Add', test: '▶ Test', group: '+ Group', del: 'Delete', none: 'No stations yet', found0: 'Nothing found', testing: 'Playing on the device…',
        exp: 'Export list', imp: 'Import list', modeS: 'Search', modeU: 'Stream URL', loading: 'Searching…', unsaved: 'Not saved yet', try: 'test first',
        alSet: 'Set', alOn: 'On', alOff: 'Off', off: 'Off', alTest: 'Test ring', alStop: 'Stop ringing', alIsOn: 'on at', alIsOff: 'off',
        alRing: 'ringing now', alDone: 'Alarm set for', alErr: 'The device did not answer', beep: 'Beeps', radio: 'Radio',
        spLogin: 'Sign in', spDone: 'Done', spOut: 'Sign out', spNoApp: 'not set up', spSignedOut: 'not signed in', spSigning: 'waiting for the sign-in…',
        spOk: 'signed in', spPlaying: 'playing', spPaused: 'paused', spIdle: 'nothing playing', spOpened: 'Allow access in the new tab, then paste the address here',
        spAddr: 'The address you landed on: http://127.0.0.1:8888/callback?code=…',
        spk: 'Built-in speaker', rcv: 'Receiver', rxOk: 'receiver connected', rxNoCodec: 'receiver found, but its codec module does not answer', rxNone: 'no receiver on the network' },
  ru: { search: 'Найти', city: 'Поиск города', st: 'Название станции, жанр или страна', save: 'Сохранить', saved: 'Сохранено. Устройство обновлено.',
        add: 'Добавить', test: '▶ Проверить', group: '+ Группа', del: 'Удалить', none: 'Станций пока нет', found0: 'Ничего не найдено', testing: 'Играет на устройстве…',
        exp: 'Экспорт списка', imp: 'Импорт списка', modeS: 'Поиск', modeU: 'Адрес потока', loading: 'Ищу…', unsaved: 'Не сохранено', try: 'проверьте',
        alSet: 'Установить', alOn: 'Вкл', alOff: 'Выкл', off: 'Выкл', alTest: 'Проверить звонок', alStop: 'Остановить', alIsOn: 'включён на', alIsOff: 'выключен',
        alRing: 'звонит сейчас', alDone: 'Будильник установлен на', alErr: 'Устройство не ответило', beep: 'Сигнал', radio: 'Радио',
        spLogin: 'Войти', spDone: 'Готово', spOut: 'Выйти', spNoApp: 'не настроен', spSignedOut: 'вход не выполнен', spSigning: 'жду входа…',
        spOk: 'вход выполнен', spPlaying: 'играет', spPaused: 'на паузе', spIdle: 'ничего не играет', spOpened: 'Разрешите доступ в новой вкладке, потом вставьте адрес сюда',
        spAddr: 'Адрес, куда вас перекинуло: http://127.0.0.1:8888/callback?code=…',
        spk: 'Встроенный динамик', rcv: 'Приёмник у колонки', rxOk: 'приёмник на связи', rxNoCodec: 'приёмник найден, но его модуль VS1003B не отвечает', rxNone: 'приёмника в сети нет' }
};
const w = k => (W[S.lang] || W.en)[k];

function parse(text) {
  const s = { groups: [], stations: [] };
  for (const line of text.split('\n')) {
    const i = line.indexOf('='); if (i < 1) continue;
    const k = line.slice(0, i), v = line.slice(i + 1);
    if (k === 'group') { const [key, name] = v.split('|'); s.groups.push({ key, name: name || key }); }
    else if (k === 'station') { const p = v.split('|'); s.stations.push({ g: +p[0], name: p[1], url: p.slice(2).join('|') }); }
    else s[k] = v;
  }
  return s;
}
function serialize() {
  let t = `city=${S.city}\nlat=${S.lat}\nlon=${S.lon}\nlang=${S.lang}\nh24=${S.h24}\nunit=${S.unit}\nnight=${S.night || 0}\nhide=${S.hide || ''}\nsound=${S.sound || 'speaker'}\nclaude=${$('#claude-url').value.trim()}\nfocus=${$('#focus').value}\nshort=${$('#short').value}\nlong=${$('#long').value}\n`;
  S.groups.forEach(g => t += `group=${g.key}|${g.name}\n`);
  S.stations.forEach(s => t += `station=${s.g}|${s.name}|${s.url}\n`);
  return t;
}
function status(msg, cls) { const e = $('#status'); e.textContent = msg; e.className = cls || ''; }
function dirty() { status(w('unsaved')); }
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));

function seg(id, val, onPick) {
  document.querySelectorAll(`#${id} button`).forEach(b => {
    b.classList.toggle('on', b.dataset.v === val);
    b.onclick = () => { onPick(b.dataset.v); };
  });
}
function texts() {
  const T = S.lang === 'ru' ? RU : EN;
  for (const id in T) { const e = document.getElementById(id); if (e) e.textContent = T[id]; }
  document.documentElement.lang = S.lang;
  $('#city-go').textContent = $('#st-go').textContent = w('search');
  $('#city-q').placeholder = w('city'); $('#st-q').placeholder = w('st');
  $('#save').textContent = w('save'); $('#st-add').textContent = w('add'); $('#st-test').textContent = w('test');
  $('#add-group').textContent = w('group'); $('#export').textContent = w('exp'); $('#import').textContent = w('imp');
  const m = document.querySelectorAll('#add-mode button'); m[0].textContent = w('modeS'); m[1].textContent = w('modeU');
  document.querySelector('#night button').textContent = w('off');
  $('#al-set').textContent = w('alSet'); $('#al-test').textContent = w('alTest'); $('#al-stop').textContent = w('alStop');
  const a = document.querySelectorAll('#al-on button'); a[0].textContent = w('alOn'); a[1].textContent = w('alOff');
  const b = document.querySelectorAll('#al-sound button'); b[0].textContent = w('beep'); b[1].textContent = w('radio');
  const o = document.querySelectorAll('#sound button'); o[0].textContent = w('spk'); o[1].textContent = w('rcv');
  $('#sp-login').textContent = w('spLogin'); $('#sp-done').textContent = w('spDone'); $('#sp-logout').textContent = w('spOut');
  $('#sp-code').placeholder = w('spAddr');
  renderAlarm();
}
function render() {
  $('#city-now').textContent = S.city;
  seg('lang', S.lang, v => { S.lang = v; render(); dirty(); });
  seg('h24', String(S.h24), v => { S.h24 = v; render(); dirty(); });
  seg('unit', S.unit || 'c', v => { S.unit = v; render(); dirty(); });
  seg('night', String(S.night || '0'), v => { S.night = v; render(); dirty(); });
  seg('sound', S.sound || 'speaker', v => { S.sound = v; render(); dirty(); });
  renderPages();
  texts();
  const box = $('#groups'); box.innerHTML = '';
  S.groups.forEach((g, gi) => {
    const el = document.createElement('div'); el.className = 'group';
    el.innerHTML = `<div class="group-head"><input type="text" maxlength="6" value="${esc(g.key)}" title="Button" style="text-transform:uppercase"><input type="text" maxlength="16" value="${esc(g.name)}" title="Name">
      <button class="icon" data-a="up">↑</button><button class="icon" data-a="down">↓</button><button class="icon warn" data-a="del">✕</button></div>`;
    const [ik, inm] = el.querySelectorAll('input');
    ik.oninput = () => { g.key = ik.value.toUpperCase(); dirty(); fillGroupSelect(); };
    inm.oninput = () => { g.name = inm.value; dirty(); fillGroupSelect(); };
    el.querySelector('[data-a=up]').onclick = () => moveGroup(gi, -1);
    el.querySelector('[data-a=down]').onclick = () => moveGroup(gi, 1);
    el.querySelector('[data-a=del]').onclick = () => { if (S.groups.length > 1) { S.stations = S.stations.filter(s => s.g !== gi).map(s => ({ ...s, g: s.g > gi ? s.g - 1 : s.g })); S.groups.splice(gi, 1); render(); dirty(); } };
    const list = S.stations.map((s, i) => [s, i]).filter(([s]) => s.g === gi);
    if (!list.length) el.insertAdjacentHTML('beforeend', `<div class="empty">${w('none')}</div>`);
    list.forEach(([s, i]) => {
      const r = document.createElement('div'); r.className = 'station';
      r.innerHTML = `<div class="name">${esc(s.name)}<small>${esc(s.url)}</small></div>
        <button class="icon" data-a="play" title="Test">▶</button><button class="icon" data-a="up">↑</button><button class="icon" data-a="down">↓</button><button class="icon warn" data-a="del">✕</button>`;
      r.querySelector('[data-a=play]').onclick = () => test(s.url);
      r.querySelector('[data-a=up]').onclick = () => moveStation(i, -1);
      r.querySelector('[data-a=down]').onclick = () => moveStation(i, 1);
      r.querySelector('[data-a=del]').onclick = () => { S.stations.splice(i, 1); render(); dirty(); };
      el.appendChild(r);
    });
    box.appendChild(el);
  });
  $('#add-group').disabled = S.groups.length >= 7;
  fillGroupSelect();
}
const PAGES = [['clock', 'Clock', 'Часы', 1], ['spotify', 'Spotify', 'Spotify'], ['claude', 'Claude', 'Claude'], ['radio', 'Radio', 'Радио'], ['weather', 'Weather', 'Погода'], ['timer', 'Timer', 'Таймер'],
  ['study', 'Focus', 'Фокус'], ['hourglass', 'Hourglass', 'Песочные часы'], ['aquarium', 'Fish tank', 'Аквариум'], ['snow', 'Snow', 'Снег'],
  ['fire', 'Fireplace', 'Камин'], ['sea', 'Lighthouse', 'Маяк'], ['wave', 'Ship', 'Корабль'], ['lava', 'Lava lamp', 'Лава-лампа'],
  ['tools', 'Tools', 'Инструменты'], ['play', 'Play', 'Игры'], ['settings', 'Settings', 'Настройки', 1]];
function renderPages() {
  const hidden = new Set((S.hide || '').split(',').filter(Boolean)), box = $('#pages');
  box.innerHTML = '';
  PAGES.forEach(([key, en, ru, locked]) => {
    const l = document.createElement('label'), c = document.createElement('input');
    c.type = 'checkbox'; c.checked = locked || !hidden.has(key); c.disabled = !!locked;
    l.className = c.checked ? '' : 'off';
    c.onchange = () => {
      c.checked ? hidden.delete(key) : hidden.add(key);
      S.hide = PAGES.filter(p => hidden.has(p[0])).map(p => p[0]).join(',');
      l.className = c.checked ? '' : 'off'; dirty();
    };
    l.append(c, S.lang === 'ru' ? ru : en);
    box.appendChild(l);
  });
}
function fillGroupSelect() {
  const sel = $('#st-group'), keep = sel.value;
  sel.innerHTML = S.groups.map((g, i) => `<option value="${i}">${esc(g.key)} · ${esc(g.name)}</option>`).join('');
  if (keep && keep < S.groups.length) sel.value = keep;
}
function moveGroup(i, d) {
  const j = i + d; if (j < 0 || j >= S.groups.length) return;
  [S.groups[i], S.groups[j]] = [S.groups[j], S.groups[i]];
  S.stations.forEach(s => { if (s.g === i) s.g = j; else if (s.g === j) s.g = i; });
  render(); dirty();
}
function moveStation(i, d) {
  const g = S.stations[i].g; let j = i + d;
  while (j >= 0 && j < S.stations.length && S.stations[j].g !== g) j += d;
  if (j < 0 || j >= S.stations.length) return;
  [S.stations[i], S.stations[j]] = [S.stations[j], S.stations[i]];
  render(); dirty();
}
function addStation(name, url) {
  name = (name || 'Station').trim().slice(0, 16);
  S.stations.push({ g: +$('#st-group').value || 0, name, url: url.trim() });
  render(); dirty();
}
async function test(url) {
  status(w('testing'));
  const b = new URLSearchParams({ name: 'radiotest', arg: url });
  try { await fetch('/cmd', { method: 'POST', body: b }); } catch (e) {}
}

$('#city-go').onclick = async () => {
  const q = $('#city-q').value.trim(); if (!q) return;
  const ul = $('#city-res'); ul.innerHTML = `<li>${w('loading')}</li>`;
  try {
    const r = await fetch(`https://geocoding-api.open-meteo.com/v1/search?count=6&language=${S.lang}&name=${encodeURIComponent(q)}`);
    const j = await r.json();
    ul.innerHTML = '';
    (j.results || []).forEach(c => {
      const li = document.createElement('li');
      li.innerHTML = `${esc(c.name)}<small>${esc([c.admin1, c.country].filter(Boolean).join(', '))}</small>`;
      li.onclick = () => { S.city = c.admin1 && c.admin1 !== c.name ? `${c.name}, ${c.admin1}` : c.name; S.lat = c.latitude.toFixed(4); S.lon = c.longitude.toFixed(4); ul.innerHTML = ''; $('#city-q').value = ''; render(); dirty(); };
      ul.appendChild(li);
    });
    if (!ul.children.length) ul.innerHTML = `<li>${w('found0')}</li>`;
  } catch (e) { ul.innerHTML = `<li>${esc(e.message)}</li>`; }
};
$('#city-q').onkeydown = e => { if (e.key === 'Enter') $('#city-go').click(); };

$('#st-go').onclick = async () => {
  const q = $('#st-q').value.trim(); if (!q) return;
  const ul = $('#st-res'); ul.innerHTML = `<li>${w('loading')}</li>`;
  const base = 'https://all.api.radio-browser.info/json/stations/search?hidebroken=true&order=votes&reverse=true&limit=40&';
  try {
    const qs = ['name', 'tag', 'country'].map(f => fetch(base + f + '=' + encodeURIComponent(q)).then(r => r.json()).catch(() => []));
    const seen = new Set(), list = [];
    for (const arr of await Promise.all(qs)) for (const s of arr) {
      const codec = (s.codec || '').toUpperCase();
      const unknown = !codec || codec === 'UNKNOWN';
      if (!(unknown || codec === 'MP3' || codec.startsWith('AAC'))) continue;
      const url = s.url_resolved || s.url; if (!url || seen.has(url) || url.includes('.m3u8')) continue;
      seen.add(url); list.push({ name: s.name.trim(), url, meta: [s.country, unknown ? '? ' + w('try') : codec, s.bitrate ? s.bitrate + ' kbps' : ''].filter(Boolean).join(' · ') });
    }
    ul.innerHTML = '';
    list.slice(0, 25).forEach(s => {
      const li = document.createElement('li');
      li.innerHTML = `<div class="row"><div>${esc(s.name)}<small>${esc(s.meta)}</small></div>
        <button class="icon shrink" data-a="play">▶</button><button class="shrink" data-a="add">${w('add')}</button></div>`;
      li.style.cursor = 'default';
      li.querySelector('[data-a=play]').onclick = () => test(s.url);
      li.querySelector('[data-a=add]').onclick = e => { addStation(s.name, s.url); e.target.disabled = true; };
      ul.appendChild(li);
    });
    if (!ul.children.length) ul.innerHTML = `<li>${w('found0')}</li>`;
  } catch (e) { ul.innerHTML = `<li>${esc(e.message)}</li>`; }
};
$('#st-q').onkeydown = e => { if (e.key === 'Enter') $('#st-go').click(); };

seg('add-mode', 'search', function pick(v) {
  $('#add-search').hidden = v !== 'search'; $('#add-url').hidden = v !== 'url'; seg('add-mode', v, pick);
});
$('#st-test').onclick = () => { const u = $('#st-url').value.trim(); if (u) test(u); };
$('#st-add').onclick = () => {
  const u = $('#st-url').value.trim(); if (!/^https?:\/\//.test(u)) { status('URL: http://…', 'err'); return; }
  addStation($('#st-name').value, u); $('#st-url').value = ''; $('#st-name').value = '';
};
$('#add-group').onclick = () => { if (S.groups.length < 7) { S.groups.push({ key: 'NEW', name: 'New' }); render(); dirty(); } };
['focus', 'short', 'long'].forEach(id => $('#' + id).oninput = dirty);

$('#export').onclick = () => {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([serialize()], { type: 'text/plain' }));
  a.download = 'desk-settings.txt'; a.click();
};
$('#import').onclick = () => $('#import-file').click();
$('#import-file').onchange = async e => {
  const f = e.target.files[0]; if (!f) return;
  const s = parse(await f.text());
  if (s.groups.length) { S.groups = s.groups; S.stations = s.stations; render(); dirty(); }
};

$('#save').onclick = async () => {
  try {
    const r = await fetch('/api/settings', { method: 'POST', headers: { 'Content-Type': 'text/plain', 'X-Phosphor': '1' }, body: serialize() });
    const t = await r.text();
    r.ok ? status(w('saved'), 'ok') : status(t, 'err');
  } catch (e) { status(e.message, 'err'); }
};

// Alarm: kept by the device itself (not in the settings text), read and changed through POST /cmd name=alarm.
let A = null;  // { alarm: "07:30", alarm_on: true, ringing: false } from the device
function renderAlarm() {
  const now = $('#al-now');
  if (!A) { now.textContent = '…'; return; }
  now.textContent = A.ringing ? w('alRing') : A.alarm_on ? `${w('alIsOn')} ${A.alarm}` : w('alIsOff');
  now.style.color = A.ringing ? 'var(--hot)' : A.alarm_on ? '' : 'var(--dim)';
  seg('al-on', A.alarm_on ? 'on' : 'off', v => alarm(v));
  seg('al-sound', A.alarm_sound || 'beep', v => alarm('sound=' + v));
  if (document.activeElement !== $('#al-time')) $('#al-time').value = A.alarm;
  if (document.activeElement !== $('#al-vol') && A.alarm_vol) $('#al-vol').value = A.alarm_vol;
  $('#al-vol-v').textContent = $('#al-vol').value + '%';
  renderSpotify(A.spotify);
  const rx = $('#rx-now');
  rx.textContent = { ok: w('rxOk'), nocodec: w('rxNoCodec'), none: w('rxNone') }[A.receiver] || '';
  rx.style.color = A.receiver === 'ok' ? 'var(--lit)' : 'var(--dim)';
}
async function alarm(arg, okMsg) {
  try {
    const r = await fetch('/cmd', { method: 'POST', body: new URLSearchParams({ name: 'alarm', arg }) });
    if (!r.ok) throw new Error(await r.text());
    A = await r.json();
    renderAlarm();
    if (okMsg) status(okMsg, 'ok');
  } catch (e) { status(w('alErr') + (e.message ? ': ' + e.message : ''), 'err'); }
}
// Spotify: sign-in and status, through POST /cmd name=spotify (the device keeps the sign-in itself).
function renderSpotify(sp) {
  const now = $('#sp-now');
  if (!sp) { now.textContent = '…'; return; }
  let t = { noapp: w('spNoApp'), signedout: w('spSignedOut'), signingin: w('spSigning'), ok: w('spOk'), error: sp.error }[sp.link] || sp.link;
  if (sp.link === 'ok') t += ' · ' + (sp.active ? `${sp.playing ? w('spPlaying') : w('spPaused')}: ${sp.artist} — ${sp.title}` : w('spIdle'));
  if (sp.error) t += ' · ' + sp.error;
  now.textContent = t;
  now.style.color = sp.link === 'ok' ? 'var(--lit)' : 'var(--dim)';
  $('#sp-logout').hidden = sp.link !== 'ok';
  if (sp.link === 'signingin') $('#sp-step2').hidden = false;
  if (sp.link === 'ok') $('#sp-step2').hidden = true;
}
async function spotify(arg) {
  const r = await fetch('/cmd', { method: 'POST', body: new URLSearchParams({ name: 'spotify', arg }) });
  const j = await r.json();
  if (j.error) status(j.error, 'err');
  return j;
}
$('#sp-login').onclick = async () => {
  const id = $('#sp-id').value.trim();
  if (!id) { $('#sp-id').focus(); return; }
  const j = await spotify('login:' + id);
  if (j.url) { window.open(j.url, '_blank'); $('#sp-step2').hidden = false; status(w('spOpened'), 'ok'); $('#sp-code').focus(); }
};
$('#sp-done').onclick = async () => {
  const v = $('#sp-code').value.trim();
  if (!v) return;
  const j = await spotify('code:' + v);
  if (j.ok) { status(w('spSigning'), 'ok'); $('#sp-code').value = ''; setTimeout(pollAlarm, 2500); setTimeout(pollAlarm, 6000); }
};
$('#sp-code').onkeydown = e => { if (e.key === 'Enter') $('#sp-done').click(); };
$('#sp-logout').onclick = async () => { renderSpotify(await spotify('logout')); };

$('#al-set').onclick = () => {
  const v = $('#al-time').value;  // "HH:MM"
  if (/^\d{2}:\d{2}/.test(v)) alarm(v.slice(0, 5), `${w('alDone')} ${v.slice(0, 5)}`);
};
$('#al-time').onkeydown = e => { if (e.key === 'Enter') $('#al-set').click(); };
$('#al-test').onclick = () => alarm('ring');
$('#al-vol').oninput = () => { $('#al-vol-v').textContent = $('#al-vol').value + '%'; };
$('#al-vol').onchange = () => alarm('vol=' + $('#al-vol').value);
$('#al-stop').onclick = () => alarm('stop');
const pollAlarm = () => fetch('/cmd', { method: 'POST', body: new URLSearchParams({ name: 'state' }) })
  .then(r => r.json()).then(j => { A = j; renderAlarm(); }).catch(() => {});
pollAlarm();
setInterval(pollAlarm, 5000);

fetch('/api/settings').then(r => r.text()).then(t => {
  const s = parse(t);
  Object.assign(S, s);
  $('#focus').value = S.focus; $('#short').value = S.short; $('#long').value = S.long;
  $('#claude-url').value = S.claude || '';
  $('#claude-url').oninput = dirty;
  render(); status('');
});
</script>
</body>
</html>
)HTML";

#endif
