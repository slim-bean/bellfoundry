// Optional, device-free check of the packaged engine and AudioWorklet in
// Node. Run after building both targets: node tests/lab.mjs build
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join, resolve} from 'node:path';
import {runInNewContext} from 'node:vm';

const build = resolve(process.argv[2] || 'build');
const html = readFileSync(join(build, 'Bellfoundry.html'), 'utf8');
const encoded = html.match(/const wasm = '([A-Za-z0-9+/=]+)'/)[1];
const module = new WebAssembly.Module(Buffer.from(encoded, 'base64'));
assert.deepEqual(WebAssembly.Module.imports(module), []);
const api = new WebAssembly.Instance(module).exports;
api._initialize();
const messages = [];
let Processor;
runInNewContext(JSON.parse(html.match(/const workletSource = (.+);/)[1]), {
  sampleRate: 48000,
  AudioWorkletProcessor: class { port = {postMessage: msg => messages.push(msg)}; },
  registerProcessor: (name, cls) => { assert.equal(name, 'bellfoundry'); Processor = cls; }
});

const dir = mkdtempSync(join(tmpdir(), 'bellfoundry-'));
try {
  const cases = ['minster', 'carillon', 'temple'].flatMap((name,profile) =>
    [undefined, 2, 10].map(limit => ({profile,name,limit})));
  for (const {profile,name,limit} of cases) {
    const file = join(dir, name+'.wav');
    const options = limit ? ['--modes',String(limit)] : [];
    execFileSync(join(build, 'bellfoundry'), ['render', file, '--profile', name, '--seconds', '1', ...options]);
    const pcm = readFileSync(file);
    const node = new Processor({processorOptions: {module}});
    const block = () => {
      const channels = [new Float32Array(128), new Float32Array(128)];
      assert.equal(node.process([], [channels]), true);
      return channels;
    };
    assert.ok(block().every(channel => !channel.some(Boolean)));
    const [alloy,pitch,decay,split,seed,mallet,velocity,height,angle,space,modes] =
      new Float64Array(api.memory.buffer, api.preset(profile), 11);
    node.port.onmessage({data: {
      cast: [profile,alloy,pitch,decay,split,seed,limit ?? modes,space], strike: [mallet,velocity,height,angle]
    }});
    // Ignore the CLI's end fade. Allow one integer step for libm and
    // multiply-add rounding differences between CPUs and WebAssembly.
    let peak = 0, error = 0;
    for (let n = 0; n < 320; ++n) {
      const channels = block();
      for (let i = 0; i < 128; ++i) for (let ch = 0; ch < 2; ++ch) {
        const expected = pcm.readInt16LE(44 + (n*128+i)*4 + ch*2);
        const sample = channels[ch][i];
        peak = Math.max(peak, Math.abs(sample));
        error = Math.max(error, Math.abs(Math.round(sample*32767)-expected));
      }
    }
    // The isolated hum is quieter than the complete bell; no auto-gain.
    assert.ok(peak > (limit === 2 ? .01 : .05) && peak < 1);
    assert.ok(error <= 1, `${name}: ${error} PCM steps of error`);
    node.port.onmessage({data:{stop:true}});
    for (let i=0; i<6; i++) block();
    assert.ok(block().every(channel => !channel.some(Boolean)));
    console.log(`${name} (${limit ?? 'full'}): native vs worklet, max error ${error} PCM steps`);
  }
  assert.deepEqual(messages, []);
} finally {
  rmSync(dir, {recursive:true,force:true});
}
