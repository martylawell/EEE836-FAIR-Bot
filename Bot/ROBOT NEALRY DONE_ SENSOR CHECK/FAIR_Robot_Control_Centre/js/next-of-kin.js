// next-of-kin.js - saves one emergency contact and lets the operator call them.
//
// There's one CALL button, and it works in one of two ways:
//  - Twilio set up (page opened through call_server.py with a .env file):
//    Twilio rings the phone automatically (colleague's Twilio work).
//    It rings the number in the server's .env file, not the one saved here,
//    so the page can't ring random numbers.
//  - No Twilio: it's a normal tel: link, so the laptop opens its phone app
//    (e.g. Phone Link) with the number ready to ring.
//
// The contact is saved in localStorage, so it's only kept in this browser.

const nokSummary = document.getElementById('nokSummary');
const nokCall = document.getElementById('nokCall');
const nokSettings = document.getElementById('nokSettings');
const nokEditLabel = document.getElementById('nokEditLabel');
const nokName = document.getElementById('nokName');
const nokRelation = document.getElementById('nokRelation');
const nokPhone = document.getElementById('nokPhone');
const nokSave = document.getElementById('nokSave');
const nokClear = document.getElementById('nokClear');
const nokHint = document.getElementById('nokHint');
const nokStatus = document.getElementById('nokStatus');


const autoCallSettings = document.getElementById('autoCallSettings');
const callAccessCode = document.getElementById('callAccessCode');
const autoCallInfo = document.getElementById('autoCallInfo');

const STORAGE_KEY = 'fair-next-of-kin';
let twilioReady = false;            // becomes true if call_server.py says Twilio is set up
let twilioNumber = 'the test number';


// turns "+44 (7700) 900-123" into "+447700900123" for the tel: link
function cleanPhoneNumber(typed) {
  const trimmed = typed.trim();
  return (trimmed.startsWith('+') ? '+' : '') + trimmed.replace(/\D/g, '');
}

function showContact(contact) {
  if (!contact) {
    nokSummary.textContent = 'No contact saved yet';
    nokCall.hidden = true;
    nokEditLabel.textContent = 'Add contact';
    nokName.value = '';
    nokRelation.value = '';
    nokPhone.value = '';
    return;
  }

  // e.g. "Mary Murphy (Daughter) · +44 7700 900123"
  const relation = contact.relation ? ` (${contact.relation})` : '';
  nokSummary.textContent = `${contact.name}${relation} · ${contact.phone}`;
  nokCall.href = 'tel:' + cleanPhoneNumber(contact.phone);
  nokCall.textContent = 'CALL ' + contact.name.split(' ')[0].toUpperCase();
  nokCall.hidden = false;
  nokEditLabel.textContent = 'Edit contact';

  nokName.value = contact.name;
  nokRelation.value = contact.relation || '';
  nokPhone.value = contact.phone;
}

function loadContact() {
  try {
    return JSON.parse(localStorage.getItem(STORAGE_KEY));
  } catch {
    return null;
  }
}


nokSave.addEventListener('click', () => {
  const contact = {
    name: nokName.value.trim(),
    relation: nokRelation.value.trim(),
    phone: nokPhone.value.trim(),
  };

  if (!contact.name) {
    nokHint.textContent = 'Please enter a name.';
    return;
  }
  // a real phone number has roughly 7 to 15 digits
  const digits = cleanPhoneNumber(contact.phone).replace('+', '').length;
  if (digits < 7 || digits > 15) {
    nokHint.textContent = "That phone number doesn't look right (e.g. +44 7700 900123).";
    return;
  }

  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(contact));
    nokHint.textContent = '';
    nokSettings.open = false;
  } catch {
    nokHint.textContent = "Saved for now, but this browser won't remember it.";
  }
  showContact(contact);
});

nokClear.addEventListener('click', () => {
  if (!confirm('Delete the next-of-kin contact?')) return;
  try {
    localStorage.removeItem(STORAGE_KEY);
  } catch {}
  showContact(null);
  nokHint.textContent = 'Contact deleted.';
});

[nokName, nokRelation, nokPhone].forEach(box => {
  box.addEventListener('keydown', event => {
    if (event.key === 'Enter') nokSave.click();
  });
});


// ---------- calling through Twilio ----------
// The page never talks to Twilio itself, because that would need the Twilio
// password in this file where anyone could read it. Instead it asks
// call_server.py, which keeps the password in the .env file:
//   GET  /api/call-service   - is calling set up? (+ last 4 digits of the number)
//   POST /api/emergency-call - make the call (needs the team access code)

// if the page wasn't opened through call_server.py this just fails quietly
// and the CALL button stays a normal tel: link
async function checkForCallServer() {
  try {
    const response = await fetch('/api/call-service', { cache: 'no-store' });
    if (!response.ok) return;
    const info = await response.json();
    if (info.ready !== true) return;

    twilioReady = true;
    twilioNumber = info.recipient_masked || twilioNumber;
    autoCallSettings.hidden = false;
    autoCallInfo.textContent = `CALL goes through Twilio and rings ${twilioNumber} (set in the .env file), not the number above.`;
  } catch {}
}

async function makeTwilioCall() {
  const code = callAccessCode.value;
  if (!code.trim()) {
    nokSettings.open = true;
    callAccessCode.focus();
    nokStatus.textContent = 'Type the call access code first, then press CALL again.';
    return;
  }

  // this rings a real phone, so double check
  if (!confirm(`Make a REAL automated call to ${twilioNumber} through Twilio?\n\nOnly for the agreed test contact. Never 999 / 112.`)) return;

  nokCall.classList.add('is-calling');
  nokSettings.open = false;
  nokStatus.textContent = 'Asking Twilio to make the call...';

  try {
    const response = await fetch('/api/emergency-call', {
      method: 'POST',
      headers: { 'X-FAIR-Call-Key': code },
      cache: 'no-store',
    });
    const result = await response.json();
    // the server explains what went wrong, e.g. "Wrong access code"
    if (!response.ok) throw new Error(result.error || 'the server said no');

    const time = new Date().toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });
    nokStatus.textContent = `Twilio accepted the call at ${time} (we can't tell if it was answered).`;
  } catch (error) {
    nokStatus.textContent = 'Call not made: ' + error.message;
  } finally {
    nokCall.classList.remove('is-calling');
  }
}

// with Twilio, stop the tel: link opening the phone app and use Twilio instead
nokCall.addEventListener('click', event => {
  if (!twilioReady) return;
  event.preventDefault();
  makeTwilioCall();
});
callAccessCode.addEventListener('keydown', event => {
  if (event.key === 'Enter') makeTwilioCall();
});

showContact(loadContact());
checkForCallServer();
