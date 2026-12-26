const $ = id => document.getElementById(id);
const engineModule = new WebAssembly.Module(Uint8Array.from(atob(wasm), c => c.charCodeAt(0)));
function instrument() {
  const api = new WebAssembly.Instance(engineModule).exports;
  api._initialize();
  return api;
}
const model = instrument();
const words = {
  profile: ['minster','carillon','temple'], alloy: ['bronze','brass','steel'],
  mallet: ['iron','steel','wood','felt'], space: ['dry','tower','cathedral']
};
const properties = ['profile','alloy','pitch','decay','split','seed','mallet','velocity','height','angle','space','modes'];
const casting = ['profile','alloy','pitch','decay','split','seed','modes','space'];
const ranges = {modes:[2,64],pitch:[45,1200],decay:[.2,2.5],split:[0,4],seed:[0,4294967295],velocity:[.1,5],height:[.2,1],angle:[-180,180]};
const noteNames = ['C','C♯','D','D♯','E','F','F♯','G','G♯','A','A♯','B'];
function factory(index) {
  const values = new Float64Array(model.memory.buffer, model.preset(index), properties.length-1);
  return Object.fromEntries(properties.map((key,i) => [key, i ? values[i-1] : index]));
}
let patch = factory(0), art = '', doublets = [], hover = null;
let noticeTimer;
function notice(message) {
  $('notice').textContent = message;
  clearTimeout(noticeTimer);
  noticeTimer = setTimeout(() => { $('notice').textContent = ''; }, 4200);
}
function design(p) { return casting.map(k => p[k]); }
function blow(p) { return [p.mallet, p.velocity, p.height, p.angle]; }
function percent(range) {
  range.style.setProperty('--pct', 100 * (range.value-range.min) / (range.max-range.min) + '%');
}
function update(changes, recast = true) {
  const p = patch = {...patch, ...changes};
  for (const [key, options] of Object.entries(words)) {
    const parent = $(key === 'profile' ? 'profiles' : key);
    options.forEach((_,i) => parent.children[i].setAttribute('aria-pressed', String(p[key] === i)));
  }
  for (const key of ['pitch','decay','split','velocity','height','angle']) {
    const input = $(key);
    input.value = key === 'pitch' ? Math.log(p.pitch/45)/Math.log(1200/45) : p[key];
    percent(input);
    if (key === 'pitch') {
      const note = Math.round(69 + 12*Math.log2(p.pitch/440));
      $('hz').value = p.pitch.toFixed(2);
      $('note').textContent = noteNames[note%12] + (Math.floor(note/12)-1);
      input.setAttribute('aria-valuetext', `${$('hz').value} hertz, ${$('note').textContent}`);
      continue;
    }
    const text = key==='angle' ? p.angle+'°' : key==='height' ? Math.round(100*p.height)+'%' :
      key==='velocity' ? p.velocity.toFixed(2)+' m/s' : p[key].toFixed(2)+'×';
    document.querySelector(`output[for="${key}"]`).textContent = text;
    input.setAttribute('aria-valuetext', text);
  }
  $('seed').value = p.seed;
  const key = `${p.profile}:${p.alloy}`;
  if (key !== art) { sculpture.draw(p.alloy,p.profile); art = key; }
  const [x,y] = sculpture.marker(p.height,p.angle);
  $('target').style.left = (100*x)+'%'; $('target').style.top = (100*y)+'%';
  $('target').classList.toggle('back', Math.abs(p.angle)>90);
  if (recast) {
    stop();
    // Inspect the full 48 kHz bank to find the usable range, even when the
    // current recipe caps playback. Don't lose that cap on a pitch change.
    if (!model.cast(48000,...design({...p,modes:ranges.modes[1]}))) throw new Error('Invalid casting');
    const count = Math.min(model.count(),p.modes);
    $('modes').max = model.count();
    $('modes').value = count;
    percent($('modes'));
    document.querySelector('output[for="modes"]').textContent = `${count} / ${model.count()}`;
    $('mass').textContent = model.mass().toLocaleString('en-US',{maximumFractionDigits:model.mass()<10?2:0})+' kg';
    const diameter = $('diameter');
    // For similar shells of one alloy, D × f is constant. Use the engine's
    // unrounded value so the browser need not duplicate its material tables.
    const scale = model.diameter()*p.pitch;
    diameter.min = (scale/1200).toFixed(3);
    diameter.max = (scale/45).toFixed(3);
    diameter.title = `Mouth diameter in meters (${diameterRange()}). Scale the whole bell.`;
    diameter.value = model.diameter().toFixed(3);
    $('count').textContent = count+' modes';
    doublets = [];
    for (let i=0; i<count; i+=2) {
      const a=model.mode(i,0), b=model.mode(i+1,0);
      doublets.push({hz:(a+b)/2, strength:model.mode(i,2), beat:b-a, t60:model.mode(i,1), order:model.mode(i,3)});
    }
    hover=null;
    $('info').textContent='';
    plot();
  }
}

// The audio context does not exist until the first explicit strike. Passing
// the compiled module keeps compilation and file I/O off the audio thread.
let audio, player, level, analyser, fft, starting, playingKey, animation, lastHit=0, generation=0;
let lastVolume = 55;
function volume() {
  const value = Number($('volume').value);
  if (value) lastVolume = value;
  if (level) level.gain.setTargetAtTime(value/100, audio.currentTime, .007);
  percent($('volume'));
  $('mute').querySelector('use').setAttribute('href',value ? '#i-volume' : '#i-muted');
  $('mute').title = value ? 'Mute output' : 'Unmute output';
  $('mute').setAttribute('aria-label',$('mute').title);
}
async function start() {
  if (!window.AudioContext || !window.AudioWorkletNode) throw new Error('Use a current browser over HTTPS, localhost or a local file.');
  audio = new AudioContext({latencyHint:'interactive'});
  if (!audio.audioWorklet) throw new Error('AudioWorklet unavailable. Use a secure browser context.');
  // A file:// document can have an opaque origin. Chromium rejects its
  // blob:null worklet URLs, but accepts a self-contained data module.
  const url = 'data:text/javascript;charset=utf-8,' + encodeURIComponent(workletSource);
  await audio.audioWorklet.addModule(url);
  player = new AudioWorkletNode(audio, 'bellfoundry', {numberOfInputs:0, numberOfOutputs:1,
    outputChannelCount:[2], processorOptions:{module:engineModule}});
  player.port.onmessage = e => {
    if (e.data) notice(e.data);
    else if (performance.now()-lastHit>200) lastHit=0;
  };
  player.onprocessorerror = () => notice('Audio worker stopped. Reload to restart.');
  level = audio.createGain(); level.gain.value = Number($('volume').value)/100;
  analyser = audio.createAnalyser(); analyser.fftSize=8192; analyser.smoothingTimeConstant=.6;
  fft = new Float32Array(analyser.frequencyBinCount);
  player.connect(analyser).connect(level).connect(audio.destination);
}
function stop() {
  ++generation;
  player?.port.postMessage({stop:true});
  $('target').classList.remove('hit');
  if (animation) cancelAnimationFrame(animation);
  animation=0; lastHit=0;
  if (doublets.length) plot();
}
async function hit() {
  const p = patch, token = generation;
  try {
    if (!starting) starting = start();
    const resume = audio?.resume();
    await Promise.all([starting,resume]);
    if (token !== generation) return;
    const params = design(p), key = params.join(':');
    player.port.postMessage({cast:key===playingKey?null:params, strike:blow(p)});
    playingKey=key;
    $('target').classList.remove('hit');
    void $('target').offsetWidth;
    $('target').classList.add('hit');
    $('strike').classList.add('active');
    setTimeout(()=>$('strike').classList.remove('active'),95);
    lastHit=performance.now();
    if (!animation) drawLive();
  } catch(e) {
    starting=null; audio?.close(); audio=null;
    notice(`Cannot start audio: ${e.message}`);
  }
}

// The fine, stationary lines are model frequencies; the moving trace is
// measured at the actual stereo output, before the listening volume control.
const chart=$('chart'), pen=chart.getContext('2d');
const freqX = (hz,w) => 8 + Math.log(hz/20)/Math.log(1000)*(w-16);
function plot() {
  const w=chart.clientWidth, h=chart.clientHeight, bottom=h-23;
  const dpr=Math.min(2,window.devicePixelRatio || 1);
  if (!w || !h) return;
  if (chart.width!==Math.round(w*dpr) || chart.height!==Math.round(h*dpr)) {
    chart.width=Math.round(w*dpr); chart.height=Math.round(h*dpr);
  }
  pen.setTransform(dpr,0,0,dpr,0,0); pen.clearRect(0,0,w,h);
  function line(x,y,u,v,color,width=1) {
    pen.strokeStyle=color; pen.lineWidth=width; pen.beginPath(); pen.moveTo(x,y); pen.lineTo(u,v); pen.stroke();
  }
  pen.font='11px Consolas, monospace'; pen.fillStyle='#939a98';
  for(const f of w>640 ? [20,50,100,200,500,1000,2000,5000,10000,20000] : [20,100,500,2000,10000]) {
    const x=freqX(f,w);
    line(x,4,x,bottom,'#ffffff10');
    pen.textAlign=f===20?'left':f===20000?'right':'center';
    pen.fillText((f<1000?f:(f/1000)+'k')+(f===20?' Hz':''),Math.min(w,Math.max(0,x)),h-3);
  }
  for (let j=1;j<=3;j++) line(0,j*bottom/3,w,j*bottom/3,j===3?'#ffffff32':'#ffffff0e');
  if (analyser && lastHit) {
    analyser.getFloatFrequencyData(fft);
    pen.beginPath(); pen.moveTo(0,bottom);
    for (let i=1;i<fft.length;i++) {
      const x=freqX(i*audio.sampleRate/analyser.fftSize,w);
      const y=bottom-Math.max(0,Math.min(1,(fft[i]+90)/80))*(bottom-2);
      pen.lineTo(x,y);
    }
    pen.lineTo(w,bottom); pen.strokeStyle='#ffcc80'; pen.lineWidth=1.4; pen.stroke();
    pen.fillStyle='#eab16b28'; pen.fill();
  }
  for (const pair of doublets) {
    const x=freqX(pair.hz,w), y=bottom*(1-.93*Math.sqrt(pair.strength));
    const active=pair===hover;
    if(active) line(x,0,x,bottom,'#edb66760',12);
    line(x,bottom,x,y,active?'#fff4cb':lastHit?'#daa36466':'#d7a868bc',active?2.5:1.5);
    if(!lastHit || active) {
      pen.fillStyle=active?'#ffffff':'#ffda93'; pen.beginPath(); pen.arc(x,y,active?3:1.7,0,2*Math.PI); pen.fill();
    }
  }
}
function drawLive() {
  if (!lastHit) { animation=0; plot(); return; }
  plot(); animation=requestAnimationFrame(drawLive);
}
chart.onpointermove = e => {
  const w=chart.clientWidth, x=e.clientX-chart.getBoundingClientRect().left;
  hover=doublets.reduce((a,b) => Math.abs(freqX(a.hz,w)-x)<Math.abs(freqX(b.hz,w)-x)?a:b);
  const i=doublets.indexOf(hover);
  const label=patch.profile!==2 && i<5 ? ['Hum','Prime','Tierce','Quint','Nominal'][i] : 'Pair '+(i+1);
  $('info').textContent=`${label} · ${hover.hz.toFixed(1)} Hz · ${hover.beat.toFixed(2)} Hz beat · ${hover.t60.toFixed(1)} s T60`;
  plot();
};
chart.onpointerleave = () => { hover=null; $('info').textContent=''; plot(); };
new ResizeObserver(plot).observe(chart);

function download(data, type, ext) {
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([data],{type}));
  a.download=`${words.profile[patch.profile]}-${patch.seed}.${ext}`;
  a.click(); setTimeout(()=>URL.revokeObjectURL(a.href),30000);
}
function saveRecipe() {
  const lines=properties.map(k=>k+'='+(words[k]?words[k][patch[k]]:patch[k]));
  download('# Bellfoundry 1\n'+lines.join('\n')+'\n','text/plain','bell');
}
async function openRecipe(file) {
  if (!file) return;
  try {
    if (file.size>16384) throw new Error('file too large');
    const fields=new Map();
    for (let line of (await file.text()).split('\n')) {
      line=line.trim();
      if (!line || line.startsWith('#')) continue;
      const [k,s,...extra]=line.split('=').map(v=>v.trim());
      if (!properties.includes(k) || fields.has(k) || !s || extra.length) throw new Error('invalid line: '+line);
      const v=words[k]?words[k].indexOf(s):Number(s);
      const [lo,hi]=ranges[k] || [0,words[k].length-1];
      if (!(lo<=v && v<=hi) || (k==='seed' && !Number.isInteger(v))) throw new Error('invalid '+k);
      if (k==='modes' && v%2!==0) throw new Error('expected an even mode count');
      fields.set(k,v);
    }
    if (!fields.size) throw new Error('empty file');
    update({...factory(fields.get('profile') || 0),...Object.fromEntries(fields)});
    notice('Recipe loaded');
  } catch(e) { notice('Cannot open recipe: '+e.message); }
}
function exportAudio() {
  // Offline render from rest. Match the CLI's end fade and signed rounding.
  const engine=instrument(), frames=20*48000;
  engine.cast(48000,...design(patch)); engine.strike(...blow(patch));
  const buffer=new Float32Array(engine.memory.buffer,engine.buffer(),256);
  const file=new DataView(new ArrayBuffer(44+frames*4));
  const text=(offset,s)=>[...s].forEach((ch,i)=>file.setUint8(offset+i,ch.charCodeAt(0)));
  const u32=(offset,n)=>file.setUint32(offset,n,true);
  text(0,'RIFF'); u32(4,frames*4+36); text(8,'WAVEfmt '); u32(16,16);
  u32(20,0x00020001); u32(24,48000); u32(28,192000); u32(32,0x00100004); text(36,'data'); u32(40,frames*4);
  for(let i=0;i<frames;i+=128) {
    engine.render();
    for(let j=0;j<256;j++) {
      const v=buffer[j]*32767*Math.min(1,(frames-1-i-(j>>1))/2400);
      file.setInt16(44+4*i+2*j,Math.trunc(v+(v<0?-.5:.5)),true);
    }
  }
  download(file,'audio/wav','wav');
}

$('strike').onclick=hit; $('stop').onclick=stop;
$('volume').oninput=volume;
$('mute').onclick=()=>{ $('volume').value=Number($('volume').value)?0:lastVolume; volume(); };
$('open').onclick=()=>$('file').click();
$('file').onchange=()=>{ openRecipe($('file').files[0]); $('file').value=''; };
$('save').onclick=saveRecipe; $('export').onclick=exportAudio;
$('bell').onclick=e=>{
  const pt=sculpture.location(e.clientX,e.clientY);
  if (pt) { update({height:pt[0],angle:pt[1]},false); hit(); }
};
for (const key of Object.keys(words)) {
  const parent=$(key==='profile'?'profiles':key);
  Array.from(parent.children).forEach((button,i)=>{
    button.onclick=()=>{
      if (key==='profile') update(factory(i));
      else update({[key]:i},casting.includes(key));
    };
  });
}
for (const key of ['pitch','velocity','height','angle','decay','split','modes']) {
  $(key).oninput=()=>{
    const n=Number($(key).value);
    update({[key]:key==='pitch'?Math.round(45*Math.pow(1200/45,n)*100)/100:n},casting.includes(key));
  };
}
function diameterRange() {
  const d = $('diameter');
  return `${d.min}–${d.max} m`;
}
$('diameter').onchange = ({target}) => {
  if (!target.validity.valid) {
    target.value = model.diameter().toFixed(3);
    notice(`Enter a diameter of ${diameterRange()} for this casting.`);
    return;
  }
  const pitch = patch.pitch * model.diameter() / target.valueAsNumber;
  update({pitch:Math.max(45,Math.min(1200,pitch))});
};
$('diameter').onkeydown = e => { if (e.key==='Enter') e.target.blur(); };
for (const [id,key] of [['hz','pitch'],['seed','seed']]) {
  const input=$(id);
  input.onchange=()=>{
    const x=input.valueAsNumber;
    if (!input.validity.valid || !Number.isFinite(x)) { input.value=patch[key]; notice('Invalid '+key); return; }
    update({[key]:x});
  };
  input.onkeydown=e=>{ if(e.key==='Enter') input.blur(); };
}
for(const [id,step] of [['down',-1],['up',1]]) {
  $(id).onclick=()=>update({pitch:Math.max(45,Math.min(1200,patch.pitch*Math.pow(2,step/12)))});
}
$('random').onclick=()=>update({seed:Math.floor(Math.random()*100000)});
for (const button of document.querySelectorAll('.reset')) {
  button.onclick=()=>{
    const p=factory(patch.profile), keys=button.dataset.reset==='casting'?casting.slice(1,-1):['velocity','height','angle','mallet','space'];
    update(Object.fromEntries(keys.map(k=>[k,p[k]])));
  };
}
// A mouse click on a mallet shouldn't capture the next Space. Preserve
// normal focus and activation for Tab / assistive-technology navigation.
document.addEventListener('click',e=>{
  if (e.detail > 0) e.target.closest('button')?.blur();
});
window.addEventListener('keydown',e=>{
  if(e.code==='Escape') stop();
  if(e.code!=='Space' || e.altKey || e.ctrlKey || e.metaKey || e.target.matches('input[type=number],button:focus-visible')) return;
  e.preventDefault(); if (!e.repeat) hit();
});
volume(); update(patch);
