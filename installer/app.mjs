import {locales} from './locales.mjs';
import {bindLanguage} from './language.mjs';
import {checkBoard, flash, getImage} from './flash.mjs';

const $ = id => document.getElementById(id);
const messages = {
  idle: ['Choose the serial port in Chrome or Edge. This step only checks the board.', 'Elige el puerto serie en Chrome o Edge. Este paso solo comprueba la placa.'],
  unsupported: ['Use desktop Chrome or Edge over HTTPS for USB access.', 'Abre esta página por HTTPS en Chrome o Edge en una computadora.'],
  checking: ['Checking the board and firmware…', 'Comprobando la placa y el firmware…'],
  ready: ['ESP32-S3 · 32 MB verified. Confirm the model before erasing.', 'ESP32-S3 · 32 MB verificados. Confirma el modelo antes de borrar.'],
  chip: ['Wrong chip. Select an ESP32-S3. Nothing was written.', 'Chip incompatible. Selecciona un ESP32-S3. No se ha escrito nada.'],
  capacity: ['Could not verify 32 MB of flash. Installation blocked.', 'No se pudieron verificar los 32 MB de flash. Instalación bloqueada.'],
  download: ['Firmware verification failed. Reload and try again.', 'Falló la verificación del firmware. Recarga la página e inténtalo de nuevo.'],
  error: ['Could not connect. Close the serial monitor and retry with BOOT.', 'No se pudo conectar. Cierra el monitor serie y prueba con BOOT.'],
  failed: ['Installation incomplete. Reconnect in BOOT mode and retry.', 'Instalación incompleta. Reconecta en modo BOOT e inténtalo de nuevo.'],
  writing: ['Erasing, writing and verifying. Keep USB connected.', 'Borrando, escribiendo y verificando. Mantén el USB conectado.'],
  done: ['Verified! Scan the QR on Mimo. If needed, reconnect USB to restart.', '¡Verificado! Escanea el QR de Mimo. Si hace falta, reconecta el USB para reiniciar.'],
};
let state = navigator.serial && window.isSecureContext ? 'idle' : 'unsupported';
let loader, transport, image;
const progress = document.querySelector('progress');
const button = $('go');
const consent = $('consent');

function render(next = state) {
  state = next;
  const lang = document.documentElement.lang;
  const es = lang === 'es';
  const phrase = (en, spanish) => es ? spanish : en;
  const ready = state === 'ready';
  const writing = state === 'writing';
  document.body.dataset.state = state;
  $('cancel').hidden = $('prompt').hidden = !ready;
  progress.hidden = !writing;
  $('status').textContent = messages[state][Number(es)];
  button.disabled = ready ? !consent.checked : ['unsupported', 'checking', 'writing'].includes(state);
  $('action').textContent = ready ? phrase('Erase & install', 'Borrar e instalar') :
    writing ? phrase('Installing', 'Instalando') :
    state === 'done' ? phrase('Install another', 'Instalar otro') :
    state === 'checking' ? phrase('Checking…', 'Comprobando…') : locales[lang].connect;
}

async function close() {
  const active = transport;
  loader = transport = image = undefined;
  consent.checked = false;
  try { await active?.disconnect(); } catch { /* The USB device may have rebooted already. */ }
}

async function connect() {
  render('checking');
  let reason = 'error';
  try {
    const port = await navigator.serial.requestPort();
    reason = 'download';
    const tool = await import('./esptool.mjs');
    // Both localized pages share the same verified factory image beside this module.
    image = await getImage((path, options) => fetch(new URL(path, import.meta.url), options));
    reason = 'error';
    transport = new tool.Transport(port, false);
    loader = new tool.ESPLoader({transport, baudrate: 460800, debugLogging: false});
    await checkBoard(loader);
    $('build').textContent = '32 MB · ' + image.meta.version.slice(0, 8);
    render('ready');
    consent.focus();
    return;
  } catch (error) {
    if (error.name === 'NotFoundError') reason = 'idle';
    if (['chip', 'capacity'].includes(error.message)) reason = error.message;
  }
  await close();
  render(reason);
}

async function install() {
  if (!consent.checked || !loader || !image) return;
  progress.value = 0;
  render('writing');
  let outcome = 'failed';
  try {
    await flash(loader, image, value => { progress.value = value; });
    outcome = 'done';
    await loader.after();
  } catch { /* A reset failure after verification only needs a power cycle. */ }
  await close();
  render(outcome);
}

button.addEventListener('click', () => state === 'ready' ? install() : connect());
$('cancel').addEventListener('click', async () => {
  render('checking');
  try { await loader.after(); } catch { /* Disconnected */ }
  await close();
  render('idle');
});
bindLanguage(() => render());
consent.addEventListener('change', () => render());
window.addEventListener('beforeunload', event => {
  if (state === 'writing') {
    event.preventDefault();
    event.returnValue = true;
  }
});
render();
