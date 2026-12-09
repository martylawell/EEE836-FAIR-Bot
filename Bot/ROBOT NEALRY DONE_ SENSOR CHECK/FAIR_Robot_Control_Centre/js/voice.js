// voice.js - push-to-talk, like a walkie-talkie.
// The operator talks into the laptop mic and it comes out of the robot's speaker.
//
// 1. CONNECT SPEAKER - connects to pi_audio_receiver.py on the Pi (port 8766)
//                      and sends the PIN. The Pi replies "ready".
// 2. first press of the big button - Chrome asks to use the mic (starts muted)
// 3. hold the button - unmute and send the audio to the Pi
// 4. let go          - mute again
//
// Audio path: laptop mic -> pcm-worklet.js -> WebSocket -> Pi -> amplifier -> speaker
// The audio isn't encrypted, so this is only for a private network.

const talkButton = document.getElementById('talkButton');
const talkLabel = document.getElementById('talkLabel');
const micStatus = document.getElementById('micStatus');
const micDot = document.getElementById('micDot');

const speakerStatus = document.getElementById('speakerStatus');
const speakerSettings = document.getElementById('speakerSettings');
const speakerUrlInput = document.getElementById('speakerUrl');
const speakerPinInput = document.getElementById('speakerPin');
const connectSpeakerButton = document.getElementById('connectSpeaker');
const disconnectSpeakerButton = document.getElementById('disconnectSpeaker');

let micStream = null;
let micTrack = null;          // the track we mute and unmute
let askingForMic = false;
let talking = false;

let audioContext = null;
let micSource = null;
let pcmProcessor = null;

let speakerSocket = null;
let speakerReady = false;     // true once the Pi has accepted the PIN

function speakerIsConnected() {
  return speakerReady && speakerSocket && speakerSocket.readyState === WebSocket.OPEN;
}

function setMicStatus(message, colour) {
  micStatus.textContent = 'Microphone: ' + message;
  micDot.style.backgroundColor = `var(--${colour})`;
}

function setTalkButton(isTalking) {
  talking = isTalking;
  talkButton.classList.toggle('is-talking', isTalking);
  talkButton.setAttribute('aria-pressed', String(isTalking));
  talkLabel.innerHTML = isTalking ? 'MIC<br>ACTIVE' : 'HOLD TO<br>TALK';
}


// ---------- Microphone ----------

// only asks for the mic once, after that holding the button just
// mutes/unmutes it, which is instant
async function enableMicrophone() {
  if (askingForMic || micTrack) return;
  askingForMic = true;
  talkButton.classList.add('is-connecting');
  talkLabel.innerHTML = 'ALLOW<br>MIC';
  setMicStatus('Asking for permission...', 'yellow');

  try {
    micStream = await navigator.mediaDevices.getUserMedia({ audio: true });
    micTrack = micStream.getAudioTracks()[0];
    micTrack.enabled = false;   // muted to start with
    await startAudioProcessing(micStream);

    micTrack.addEventListener('ended', () => {   // e.g. mic unplugged
      turnMicrophoneOff();
      setMicStatus('Disconnected (mic unplugged?)', 'red');
    });

    setTalkButton(false);
    setMicStatus('Ready (muted)', 'grey');
  } catch {
    // usually permission was blocked, or the page wasn't opened through a local server
    turnMicrophoneOff();
    setMicStatus('Unavailable - check mic permission and use localhost', 'red');
  } finally {
    askingForMic = false;
    talkButton.classList.remove('is-connecting');
  }
}

function turnMicrophoneOff() {
  if (micStream) micStream.getTracks().forEach(track => track.stop());
  micStream = null;
  micTrack = null;
  stopAudioProcessing();
  setTalkButton(false);
  talkLabel.innerHTML = 'ENABLE<br>MIC';
}

function startTalking() {
  if (talking || !micTrack) return;
  micTrack.enabled = true;
  if (audioContext && audioContext.state === 'suspended') audioContext.resume();
  if (speakerIsConnected()) speakerSocket.send(JSON.stringify({ type: 'start' }));
  setTalkButton(true);
  setMicStatus(speakerIsConnected() ? 'Sending voice to robot' : 'Active (local test only)', 'green');
}

function stopTalking() {
  if (!talking) return;
  if (micTrack) micTrack.enabled = false;
  if (speakerIsConnected()) speakerSocket.send(JSON.stringify({ type: 'stop' }));
  setTalkButton(false);
  setMicStatus('Ready (muted)', 'grey');
}

// mouse / touch
talkButton.addEventListener('pointerdown', event => {
  if (event.pointerType === 'mouse' && event.button !== 0) return;   // left click only
  event.preventDefault();
  if (!micTrack) enableMicrophone();
  else startTalking();
});

// letting go anywhere stops talking, so the mic can't get stuck on
window.addEventListener('pointerup', stopTalking);
window.addEventListener('pointercancel', stopTalking);

// keyboard (space or enter)
talkButton.addEventListener('keydown', event => {
  if (event.key !== ' ' && event.key !== 'Enter') return;
  event.preventDefault();
  if (event.repeat) return;   // holding a key repeats keydown, ignore that
  if (!micTrack) enableMicrophone();
  else startTalking();
});
talkButton.addEventListener('keyup', event => {
  if (event.key === ' ' || event.key === 'Enter') stopTalking();
});

// mute straight away if you switch tab or window
window.addEventListener('blur', stopTalking);
document.addEventListener('visibilitychange', () => {
  if (document.hidden) stopTalking();
});


// ---------- Audio processing ----------
async function startAudioProcessing(stream) {
  // 16,000 samples a second is plenty for a voice and keeps the data small
  audioContext = new AudioContext({ sampleRate: 16000 });
  await audioContext.audioWorklet.addModule('js/pcm-worklet.js');

  micSource = audioContext.createMediaStreamSource(stream);
  pcmProcessor = new AudioWorkletNode(audioContext, 'fair-pcm');
  micSource.connect(pcmProcessor);
  pcmProcessor.connect(audioContext.destination);   // needed to keep it running (it's silent)

  // pcm-worklet.js sends us a block of audio every ~0.13 s
  pcmProcessor.port.onmessage = event => {
    if (!talking || !speakerIsConnected()) return;
    // if the Wi-Fi is slow and audio is piling up, skip this block.
    // better to lose a bit of sound than have the voice arrive late
    if (speakerSocket.bufferedAmount > 16384) return;
    speakerSocket.send(event.data);
  };

  await audioContext.resume();
}

function stopAudioProcessing() {
  if (micSource) micSource.disconnect();
  if (pcmProcessor) pcmProcessor.disconnect();
  if (audioContext) audioContext.close().catch(() => {});
  micSource = null;
  pcmProcessor = null;
  audioContext = null;
}


// ---------- Connecting to the Pi speaker ----------
function connectSpeaker() {
  const address = speakerUrlInput.value.trim();
  const pin = speakerPinInput.value.trim();

  if (!address.startsWith('ws://') && !address.startsWith('wss://')) {
    speakerStatus.textContent = 'Speaker: address should start with ws://';
    speakerSettings.open = true;
    return;
  }
  if (!pin) {
    speakerStatus.textContent = 'Speaker: enter the PIN in Speaker settings';
    speakerSettings.open = true;
    speakerPinInput.focus();
    return;
  }

  disconnectSpeaker();
  speakerSettings.open = false;

  let socket;
  try {
    socket = new WebSocket(address);
  } catch {
    speakerStatus.textContent = "Speaker: that address isn't valid";
    return;
  }
  speakerSocket = socket;
  speakerStatus.textContent = 'Speaker: Connecting...';
  connectSpeakerButton.disabled = true;
  disconnectSpeakerButton.hidden = false;

  socket.addEventListener('open', () => {
    if (socket !== speakerSocket) return;
    socket.send(JSON.stringify({ type: 'auth', pin: pin }));
  });

  socket.addEventListener('message', event => {
    if (socket !== speakerSocket) return;
    let message;
    try {
      message = JSON.parse(event.data);
    } catch {
      return;
    }
    if (message.type === 'ready') {
      speakerReady = true;
      speakerStatus.textContent = 'Speaker: Connected to robot ✔';
    } else if (message.type === 'error') {
      speakerStatus.textContent = 'Speaker: ' + message.message;
    }
  });

  // work out why it closed (the codes come from pi_audio_receiver.py)
  socket.addEventListener('close', event => {
    if (socket !== speakerSocket) return;
    let reason;
    if (event.code === 1008) reason = 'Wrong PIN';
    else if (event.code === 1013) reason = 'Someone else is already connected';
    else if (speakerReady) reason = 'Connection to robot lost';
    else reason = "Couldn't connect. Check the IP, that pi_audio_receiver.py is running, and that it's the updated version";
    disconnectSpeaker(reason);
  });
}

function disconnectSpeaker(reason = 'Disconnected') {
  speakerReady = false;
  if (speakerSocket) {
    const oldSocket = speakerSocket;
    speakerSocket = null;   // set this first so the close event gets ignored
    oldSocket.close();
  }
  if (talking) stopTalking();
  speakerStatus.textContent = 'Speaker: ' + reason;
  connectSpeakerButton.disabled = false;
  disconnectSpeakerButton.hidden = true;
}

connectSpeakerButton.addEventListener('click', connectSpeaker);
disconnectSpeakerButton.addEventListener('click', () => disconnectSpeaker());
speakerPinInput.addEventListener('keydown', event => {
  if (event.key === 'Enter') connectSpeaker();
});

window.addEventListener('pagehide', () => {
  stopTalking();
  turnMicrophoneOff();
  disconnectSpeaker();
});

setMicStatus('Off', 'grey');
