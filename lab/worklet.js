// currentTime follows the audio clock and does not advance inside process().
// Chromium worklets have Date but no performance; average over many quanta.
const clock = globalThis.performance?.now ? () => performance.now() : Date.now;

class BellProcessor extends AudioWorkletProcessor {
  constructor({processorOptions}) {
    super();
    this.engine = new WebAssembly.Instance(processorOptions.module).exports;
    this.engine._initialize();
    this.samples = new Float32Array(this.engine.memory.buffer, this.engine.buffer(), 256);
    this.at = 128;
    this.playing = false;
    this.fade = 0;
    this.ramp = Math.round(.012 * sampleRate);
    this.frames = this.busy = 0;
    this.port.onmessage = ({data}) => {
      if (data.stop) {
        if (this.playing && !this.fade) this.fade = this.ramp;
        return;
      }
      if (data.cast || (data.strike && this.fade)) {
        this.engine.stop();
        this.at = 128;
        this.fade = 0;
      }
      if (data.cast && !this.engine.cast(sampleRate, ...data.cast)) {
        this.port.postMessage('This audio sample rate is unsupported.');
        return;
      }
      if (data.listen) this.engine.listen(...data.listen);
      if (!data.strike) return;
      if (!this.engine.strike(...data.strike)) {
        this.port.postMessage('Strike rejected: too many simultaneous impacts.');
        return;
      }
      this.playing = true;
      this.id = data.id;
      this.frames = this.busy = 0;
      this.report(null);
    };
  }
  report(load) {
    this.port.postMessage({id:this.id, active:this.engine.ringing(), load, done:!this.playing});
  }
  process(inputs, outputs) {
    if (!this.playing) return true;
    const start = clock();
    const l = outputs[0][0], r = outputs[0][1];
    for (let i=0; i<l.length; ++i) {
      if (this.at === 128) {
        if (!this.engine.active()) {
          this.playing = false;
          this.fade = 0;
          break;
        }
        this.engine.render();
        this.at = 0;
      }
      const amp = this.fade ? this.fade / this.ramp : 1;
      l[i] = this.samples[2*this.at] * amp;
      r[i] = this.samples[2*this.at+1] * amp;
      ++this.at;
      if (this.fade && --this.fade === 0) {
        this.engine.stop();
        this.at = 128;
        this.playing = false;
        break;
      }
    }
    this.busy += Math.max(0,clock()-start);
    this.frames += l.length;
    if (!this.playing || this.frames >= sampleRate/10) {
      this.report(this.playing ? 100 * this.busy / (1000 * this.frames / sampleRate) : 0);
      this.frames = this.busy = 0;
    }
    return true;
  }
}
registerProcessor('bellfoundry', BellProcessor);
