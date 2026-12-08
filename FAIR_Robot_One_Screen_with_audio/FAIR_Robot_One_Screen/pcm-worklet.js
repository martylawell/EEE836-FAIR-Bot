// Capture speech as low-volume 16 kHz, 16-bit stereo PCM blocks.
// Both channels contain the same voice so the Pi I2S driver accepts it.
class FairPcmProcessor extends AudioWorkletProcessor {
  constructor() {
    super();
    this.samples = new Int16Array(2048 * 2);
    this.position = 0;
  }

  process(inputs, outputs) {
    // Never play microphone audio through the laptop's own speakers.
    for (const channel of outputs[0] || []) channel.fill(0);

    const input = inputs[0] && inputs[0][0];
    if (!input) return true;

    for (const sample of input) {
      const safe = Math.max(-1, Math.min(1, sample)) * 0.3;
      const value = Math.round(safe * 32767);
      this.samples[this.position++] = value; // Left
      this.samples[this.position++] = value; // Right

      if (this.position === this.samples.length) {
        this.port.postMessage(this.samples.buffer, [this.samples.buffer]);
        this.samples = new Int16Array(2048 * 2);
        this.position = 0;
      }
    }
    return true;
  }
}

registerProcessor('fair-pcm', FairPcmProcessor);
