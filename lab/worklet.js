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
    this.port.onmessage = ({data}) => {
      if (data.stop) {
        if (this.playing && !this.fade) this.fade = this.ramp;
        return;
      }
      if (data.cast || this.fade) {
        this.engine.stop();
        this.at = 128;
        this.fade = 0;
      }
      if (data.cast && !this.engine.cast(sampleRate, ...data.cast)) {
        this.port.postMessage('This audio sample rate is unsupported.');
        return;
      }
      this.playing = true;
      if (!this.engine.strike(...data.strike)) this.port.postMessage('Strike rejected: too many simultaneous impacts.');
    };
  }
  process(inputs, outputs) {
    if (!this.playing) return true;
    const l = outputs[0][0], r = outputs[0][1];
    for (let i=0; i<l.length; ++i) {
      if (this.at === 128) {
        if (!this.engine.active()) {
          this.playing = false;
          this.fade = 0;
          this.port.postMessage(null);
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
    return true;
  }
}
registerProcessor('bellfoundry', BellProcessor);
