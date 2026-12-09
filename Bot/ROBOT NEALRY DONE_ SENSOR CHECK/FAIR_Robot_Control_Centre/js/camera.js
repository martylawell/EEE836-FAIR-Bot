// camera.js - picks where the video comes from:
//   Camera Offline, the laptop webcam (for testing without the robot),
//   or the Raspberry Pi camera (MJPEG stream or the Pi's own camera webpage).

const cameraPlaceholder = document.getElementById('cameraPlaceholder');
const cameraVideo = document.getElementById('cameraVideo');
const piImage = document.getElementById('piImage');
const piFrame = document.getElementById('piFrame');
const cameraModeLabel = document.getElementById('cameraMode');
const cameraSource = document.getElementById('cameraSource');
const cameraHint = document.getElementById('cameraHint');
const cameraDot = document.getElementById('cameraDot');
const cameraStatus = document.getElementById('cameraStatus');

const laptopControls = document.getElementById('laptopControls');
const startCameraButton = document.getElementById('startCamera');
const stopCameraButton = document.getElementById('stopCamera');

const piControls = document.getElementById('piControls');
const piUrlInput = document.getElementById('piUrl');
const piFormat = document.getElementById('piFormat');
const connectPiButton = document.getElementById('connectPi');
const disconnectPiButton = document.getElementById('disconnectPi');
const openPiTab = document.getElementById('openPiTab');

let laptopStream = null;   // kept so we can turn the webcam off again


function setCameraStatus(message, colour) {
  cameraStatus.textContent = 'Camera: ' + message;
  cameraDot.style.backgroundColor = `var(--${colour})`;
}

// remember the last Pi address + stream type so we don't have to retype it
// (try/catch in case the browser blocks storage)
function savePiSettings() {
  try {
    localStorage.setItem('fair-pi-camera', JSON.stringify({ url: piUrlInput.value.trim(), format: piFormat.value }));
  } catch {}
}

function loadPiSettings() {
  try {
    const saved = JSON.parse(localStorage.getItem('fair-pi-camera'));
    if (saved) {
      piUrlInput.value = saved.url || '';
      piFormat.value = saved.format || 'mjpeg';
    }
  } catch {}
}


// turn every video source off and go back to the "camera offline" picture
function stopAllVideo() {
  if (laptopStream) {
    laptopStream.getTracks().forEach(track => track.stop());   // turns the webcam light off
    laptopStream = null;
  }
  cameraVideo.srcObject = null;
  cameraVideo.hidden = true;
  piImage.removeAttribute('src');   // stops the MJPEG download
  piImage.hidden = true;
  piFrame.src = 'about:blank';
  piFrame.hidden = true;

  cameraPlaceholder.hidden = false;
  cameraModeLabel.hidden = true;

  startCameraButton.hidden = false;
  startCameraButton.disabled = false;
  stopCameraButton.hidden = true;
  connectPiButton.hidden = false;
  disconnectPiButton.hidden = true;
  openPiTab.hidden = true;

  setCameraStatus('Disconnected', 'red');
}

function showModeLabel(text) {
  cameraModeLabel.textContent = text;
  cameraModeLabel.hidden = false;
  cameraPlaceholder.hidden = true;
}

// runs when the camera source dropdown changes
function onSourceChanged() {
  stopAllVideo();
  const choice = cameraSource.value;
  laptopControls.hidden = choice !== 'laptop';
  piControls.hidden = choice !== 'pi';

  if (choice === 'laptop') cameraHint.textContent = 'Laptop test only, this is NOT the robot camera.';
  else if (choice === 'pi') cameraHint.textContent = 'Type the Pi camera address, pick the stream type, then click CONNECT.';
  else cameraHint.textContent = 'Camera offline. Pick a source when you want video.';
}


// ---------- Laptop webcam (testing) ----------
async function startLaptopCamera() {
  startCameraButton.disabled = true;
  setCameraStatus('Asking for permission...', 'yellow');

  try {
    // Chrome shows the "allow camera?" pop-up here
    const stream = await navigator.mediaDevices.getUserMedia({ video: true });

    // if they changed the dropdown while the pop-up was open, turn it straight off
    if (cameraSource.value !== 'laptop') {
      stream.getTracks().forEach(track => track.stop());
      return;
    }

    laptopStream = stream;
    cameraVideo.srcObject = stream;
    cameraVideo.hidden = false;
    showModeLabel('LAPTOP CAMERA · TEST MODE');
    startCameraButton.hidden = true;
    stopCameraButton.hidden = false;
    setCameraStatus('Laptop test (not the robot)', 'green');
    cameraHint.textContent = 'This picture is from your laptop webcam, not the Pi.';
  } catch {
    // usually means permission was blocked or Teams/Zoom is using the webcam
    stopAllVideo();
    setCameraStatus('Laptop camera unavailable', 'red');
    cameraHint.textContent = 'Check the camera permission in Chrome and close any app using the webcam.';
  }
}


// ---------- Raspberry Pi camera ----------
function connectPiCamera() {
  let address;
  try {
    address = new URL(piUrlInput.value.trim());
  } catch {
    address = null;
  }
  if (!address || (address.protocol !== 'http:' && address.protocol !== 'https:')) {
    setCameraStatus('Pi address needed', 'red');
    cameraHint.textContent = 'The address should look like http://172.20.10.2:8000/stream.mjpg';
    return;
  }

  stopAllVideo();
  savePiSettings();
  showModeLabel('RASPBERRY PI CAMERA');
  connectPiButton.hidden = true;
  disconnectPiButton.hidden = false;
  openPiTab.href = address.href;      // backup: open the stream in its own tab
  openPiTab.hidden = false;
  setCameraStatus('Connecting to Pi...', 'yellow');
  cameraHint.textContent = 'Waiting for video...';

  if (piFormat.value === 'page') {
    // embed the Pi's camera webpage. "loaded" only means the page opened,
    // not that there's definitely video in it
    piFrame.onload = () => {
      if (piFrame.hidden) return;
      setCameraStatus('Pi page loaded, check the video', 'yellow');
      cameraHint.textContent = 'If the box stays blank, use OPEN IN NEW TAB.';
    };
    piFrame.hidden = false;
    piFrame.src = address.href;
  } else {
    // MJPEG = the Pi keeps sending JPEG pictures, an <img> shows them as video
    piImage.onload = () => {
      if (piImage.hidden) return;
      setCameraStatus('Pi camera live', 'green');
      cameraHint.textContent = 'Receiving video from the Pi.';
    };
    piImage.onerror = () => {
      if (piImage.hidden) return;
      piImage.hidden = true;
      cameraPlaceholder.hidden = false;
      setCameraStatus('Pi stream unavailable', 'red');
      cameraHint.textContent = "Couldn't load the stream. Is the Pi on and is the address right?";
    };
    piImage.hidden = false;
    piImage.src = address.href;
  }
}


// ---------- Buttons ----------
cameraSource.addEventListener('change', onSourceChanged);
startCameraButton.addEventListener('click', startLaptopCamera);
stopCameraButton.addEventListener('click', () => {
  stopAllVideo();
  cameraHint.textContent = 'Webcam stopped.';
});
connectPiButton.addEventListener('click', connectPiCamera);
disconnectPiButton.addEventListener('click', () => {
  stopAllVideo();
  cameraHint.textContent = 'Pi camera disconnected.';
});
piFormat.addEventListener('change', () => {
  if (!disconnectPiButton.hidden) stopAllVideo();   // reconnect with the new type
});
piUrlInput.addEventListener('keydown', event => {
  if (event.key === 'Enter') connectPiCamera();
});

// privacy: turn the webcam off if the tab gets hidden
document.addEventListener('visibilitychange', () => {
  if (document.hidden && laptopStream) stopAllVideo();
});
window.addEventListener('pagehide', stopAllVideo);

loadPiSettings();
onSourceChanged();
