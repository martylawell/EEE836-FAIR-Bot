// pcm-worklet.js - used by voice.js. Turns the mic sound into the raw
// audio format the Pi's speaker player (aplay) wants:
// 16,000 samples a second, 16-bit, stereo (must match pi_audio_receiver.py).
//
// It has to be in its own file because the browser runs it on a separate
// audio thread, so the sound doesn't stutter when the page is busy.

const BLOCK_SIZE = 2048;   // samples per block sent to the Pi (about 0.13 s)
const VOLUME = 0.3;        // 30% volume, the small speaker distorts at full volume

class FairPcmProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.samples = new Int16Array(BLOCK_SIZE * 2);   // x2 for left + right
    this.position = 0;
  }

  // the browser calls this over and over with new bits of sound
  process(inputs, outputs) {
    // send silence to the laptop speakers, otherwise you'd hear yourself (feedback)
    for (const channel of outputs[0] || []) channel.fill(0);

    const micSamples = inputs[0] && inputs[0][0];
    if (!micSamples) return true;

    for (const sample of micSamples) {
      // mic gives numbers from -1 to 1, turn them into 16-bit numbers
      const clamped = Math.max(-1, Math.min(1, sample));
      const value = Math.round(clamped * VOLUME * 32767);

      // same sound on both channels, the Pi's speaker driver wants stereo
      this.samples[this.position++] = value;
      this.samples[this.position++] = value;

      // block full - send it to voice.js and start a new one
      if (this.position === this.samples.length) {
        this.port.postMessage(this.samples.buffer, [this.samples.buffer]);
        this.samples = new Int16Array(BLOCK_SIZE * 2);
        this.position = 0;
      }
    }
    return true;   // keep running
  }
}

registerProcessor('fair-pcm', FairPcmProcessor);
