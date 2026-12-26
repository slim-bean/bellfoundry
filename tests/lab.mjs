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
    [undefined, 2, 10, 2048].map(limit => ({profile,name,limit})));
  cases.push({profile:0,name:'minster',limit:2048,shell:true});
  for (const {profile,name,limit,shell} of cases) {
    messages.length=0;
    const file = join(dir, name+'.wav');
    const options = limit ? ['--modes',String(limit)] : [];
    if (shell) options.push('--family','shell','--damping','.35');
    execFileSync(join(build, 'bellfoundry'), ['render', file, '--profile', name, '--seconds', '1', ...options]);
    const pcm = readFileSync(file);
    const node = new Processor({processorOptions: {module}});
    const block = () => {
      const channels = [new Float32Array(128), new Float32Array(128)];
      assert.equal(node.process([], [channels]), true);
      return channels;
    };
    assert.ok(block().every(channel => !channel.some(Boolean)));
    const [alloy,pitch,decay,split,seed,mallet,velocity,height,angle,space,modes,damping,family] =
      new Float64Array(api.memory.buffer, api.preset(profile), 13);
    const cap = limit ?? modes;
    node.port.onmessage({data: {
      id:7, cast: [profile,alloy,pitch,decay,split,seed,2048,shell ? .35 : damping,space],
      listen:[cap,shell ? 4 : family], strike: [mallet,velocity,height,angle]
    }});
    assert.ok(messages[0].active>0 && messages[0].active<=cap);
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
    assert.ok(peak > (shell || limit === 2 ? .01 : .05) && peak < 1);
    assert.ok(error <= 1, `${name}: ${error} PCM steps of error`);
    assert.ok(messages.some(m=>m.load !== null && Number.isFinite(m.load) && m.load>=0));
    if (cap===2048) assert.ok(messages.at(-1).active<messages[0].active);
    if (cap===2048 && !shell) {
      node.port.onmessage({data:{listen:[2,0]}});
      for (let i=0; i<42; i++) block();
      assert.equal(messages.at(-1).active,2);
    }
    node.port.onmessage({data:{stop:true}});
    for (let i=0; i<6; i++) block();
    assert.ok(block().every(channel => !channel.some(Boolean)));
    assert.ok(messages.every(m=>m.id===7));
    assert.ok(messages.at(-1).done && !messages.at(-1).active);
    console.log(`${name} (${shell ? 'shell' : limit ?? 'factory'}): native vs worklet, max error ${error} PCM steps`);
  }
} finally {
  rmSync(dir, {recursive:true,force:true});
}
