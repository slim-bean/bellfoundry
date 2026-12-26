"""Package the C++ synth and browser lab as one offline HTML file."""
import base64
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

lab = Path(__file__).resolve().parent
out = Path(sys.argv[1] if len(sys.argv) > 1 else 'build').resolve()
out.mkdir(parents=True, exist_ok=True)
wasm = out / 'foundry.wasm'
zig = os.getenv('ZIG') or shutil.which('zig')
if not zig and (out / 'tools/ziglang/zig').is_file():
    zig = str(out / 'tools/ziglang/zig')
if not zig:
    raise SystemExit('Set ZIG=/path/to/zig (tested with Zig 0.14.1) to build the offline lab')
subprocess.run([zig, 'c++', '-target', 'wasm32-wasi', '-mexec-model=reactor',
                '-std=c++17', '-O3', '-fno-exceptions', '-fno-rtti', '-Wl,--strip-all',
                '-Iinclude', 'src/bell.cpp', 'src/instrument.cpp', 'lab/engine.cpp',
                '-o', wasm], cwd=lab.parent, check=True)
page = (lab / 'index.html').read_text(encoding='utf-8')
for name in ['style.css', 'bell.js', 'app.js']:
    page = page.replace(f'/*{name}*/', (lab / name).read_text(encoding='utf-8'))
page = page.replace('/*worklet*/', json.dumps((lab / 'worklet.js').read_text(encoding='utf-8')))
page = page.replace('/*wasm*/', base64.b64encode(wasm.read_bytes()).decode())
output = out / 'Bellfoundry.html'
output.write_text(page, encoding='utf-8')
print(output)
