// sensors.js - shows the robot's sensor readings on top of the video,
// and the red PERSON DETECTED banner.
//
// The readings go: ESP32 --USB--> Pi (sensor_relay.py) --WebSocket--> this page.
// A WebSocket stays open, so the Pi can send new readings as soon as it has them.
//
// Messages from the Pi look like this:
//   {"type":"telemetry","distance_cm":82.4,"gas_raw":1234,"gas_increase":12,
//    "temperature_c":21.0,"humidity_pct":45.0,"status":"NORMAL"}
//   {"type":"person_detection","detected":true,"confidence":0.87}
// null means "no reading" and shows as "--".
//
// The MQ2 gas sensor isn't calibrated, so we show how much it has risen above
// normal air (the baseline) rather than ppm. NORMAL/CAUTION/WARNING come from
// our own thresholds on the ESP32, so it's a warning hint, not a proper gas alarm.

const distanceText = document.getElementById('distanceValue');
const gasText = document.getElementById('gasValue');
const tempText = document.getElementById('tempValue');
const humidityText = document.getElementById('humidityValue');
const statusPill = document.getElementById('statusValue');
const sensorModeText = document.getElementById('sensorMode');
const personWarning = document.getElementById('personWarning');
const warningDetail = document.getElementById('warningDetail');
const sensorStatus = document.getElementById('sensorStatus');
const sensorHint = document.getElementById('sensorHint');
const sensorUrlInput = document.getElementById('sensorUrl');
const connectSensorsButton = document.getElementById('connectSensors');
const disconnectSensorsButton = document.getElementById('disconnectSensors');

let sensorSocket = null;
let lastReadingTime = 0;       // when the last reading came in (0 = none)
let personClearTimer = null;

const STALE_AFTER_MS = 6000;   // no readings for 6 s = data is stale
const PERSON_HOLD_MS = 3500;   // keep the banner up a bit so it doesn't flicker


function clearReadings(modeText = 'NO LIVE DATA') {
  distanceText.textContent = '-- cm';
  gasText.textContent = '--';
  tempText.textContent = '-- °C';
  humidityText.textContent = '-- %';
  showStatus(null);
  sensorModeText.textContent = modeText;
  lastReadingTime = 0;
}

// turns a value into a number, or null if it's missing or rubbish.
// negatives are rejected (e.g. -1 when the ultrasonic gets no echo),
// apart from temperature which can go below zero
function toNumber(value, allowNegative = false) {
  if (value === null || value === undefined || value === '') return null;
  const number = Number(value);
  if (!Number.isFinite(number)) return null;
  if (number < 0 && !allowNegative) return null;
  return number;
}

// green NORMAL, amber CAUTION, red WARNING, grey for anything else
function showStatus(status) {
  const text = typeof status === 'string' ? status.toUpperCase() : '';
  statusPill.textContent = text || '--';
  let colour = 'other';
  if (text === 'NORMAL') colour = 'normal';
  if (text === 'CAUTION') colour = 'caution';
  if (text === 'WARNING') colour = 'warning';
  statusPill.className = 'status-pill ' + (text ? colour : '');
}

function showReadings(data) {
  const distance = toNumber(data.distance_cm);
  const gasIncrease = toNumber(data.gas_increase);
  const gasRaw = toNumber(data.gas_raw);
  const temperature = toNumber(data.temperature_c, true);
  const humidity = toNumber(data.humidity_pct);

  distanceText.textContent = distance === null ? '-- cm' : distance.toFixed(1) + ' cm';
  tempText.textContent = temperature === null ? '-- °C' : temperature.toFixed(1) + ' °C';
  humidityText.textContent = humidity === null ? '-- %' : Math.round(humidity) + ' %';

  // e.g. "+12 (raw 1234)". No number yet while the MQ2 is warming up
  if (gasIncrease === null) {
    gasText.textContent = data.status === 'WARMING UP' ? 'warming up' : '--';
  } else {
    gasText.textContent = '+' + Math.round(gasIncrease) + (gasRaw === null ? '' : ` (raw ${Math.round(gasRaw)})`);
  }

  showStatus(data.status);
  sensorModeText.textContent = 'LIVE · ROBOT';
  lastReadingTime = Date.now();
}

function showPersonWarning(show, confidence) {
  personWarning.hidden = !show;
  if (!show) return;
  const confidenceText = typeof confidence === 'number' ? ` (${Math.round(confidence * 100)}% sure)` : '';
  warningDetail.textContent = 'Possible person in camera view, please check' + confidenceText;
}


function handleMessage(data) {
  if (data.type === 'telemetry') {
    showReadings(data);
    sensorStatus.textContent = 'Robot data: Live';
    sensorHint.textContent = 'Receiving readings from the robot.';
  }

  if (data.type === 'person_detection') {
    if (data.detected === true) {
      clearTimeout(personClearTimer);
      personClearTimer = null;
      showPersonWarning(true, data.confidence);
    } else if (data.detected === false && !personWarning.hidden && !personClearTimer) {
      // wait a few seconds before hiding it, only start one countdown
      personClearTimer = setTimeout(() => {
        personClearTimer = null;
        showPersonWarning(false);
      }, PERSON_HOLD_MS);
    }
  }
}

function connectSensors() {
  let address;
  try {
    address = new URL(sensorUrlInput.value.trim());
  } catch {
    address = null;
  }
  if (!address || (address.protocol !== 'ws:' && address.protocol !== 'wss:')) {
    sensorHint.textContent = 'The address should look like ws://172.20.10.2:8765';
    return;
  }

  disconnectSensors();
  const socket = new WebSocket(address.href);
  sensorSocket = socket;

  connectSensorsButton.disabled = true;
  disconnectSensorsButton.disabled = false;
  clearReadings('WAITING FOR DATA');
  sensorStatus.textContent = 'Robot data: Connecting...';
  sensorHint.textContent = 'Connecting to ' + address.host + '...';

  // "socket !== sensorSocket" means it's an old connection we've already
  // closed, so we ignore anything it does
  socket.addEventListener('open', () => {
    if (socket !== sensorSocket) return;
    sensorStatus.textContent = 'Robot data: Connected';
    sensorHint.textContent = 'Connected to the Pi, waiting for readings...';
  });

  socket.addEventListener('message', event => {
    if (socket !== sensorSocket) return;
    try {
      handleMessage(JSON.parse(event.data));
    } catch {
      // ignore anything that isn't proper JSON
    }
  });

  socket.addEventListener('close', () => {
    if (socket !== sensorSocket) return;
    disconnectSensors();
    sensorHint.textContent = 'Connection closed. Is sensor_relay.py running on the Pi? Is the address right?';
  });
}

function disconnectSensors() {
  if (sensorSocket) {
    const oldSocket = sensorSocket;
    sensorSocket = null;   // set this first so the close event gets ignored
    oldSocket.close();
  }
  clearTimeout(personClearTimer);
  personClearTimer = null;
  clearReadings();
  showPersonWarning(false);
  connectSensorsButton.disabled = false;
  disconnectSensorsButton.disabled = true;
  sensorStatus.textContent = 'Robot data: Disconnected';
}

// every second, check the readings aren't old.
// old numbers looking live would be worse than no numbers
setInterval(() => {
  if (lastReadingTime && Date.now() - lastReadingTime > STALE_AFTER_MS) {
    clearReadings('DATA STALE');
    sensorStatus.textContent = 'Robot data: No new readings (stale)';
  }
}, 1000);


connectSensorsButton.addEventListener('click', connectSensors);
disconnectSensorsButton.addEventListener('click', () => {
  disconnectSensors();
  sensorHint.textContent = 'Disconnected.';
});
sensorUrlInput.addEventListener('keydown', event => {
  if (event.key === 'Enter') connectSensors();
});
window.addEventListener('pagehide', disconnectSensors);
