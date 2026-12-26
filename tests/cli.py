"""Exercise the real CLI and the tree adapter, with no audio device."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave

exe = Path(sys.argv[1]).resolve()
examples = Path(__file__).resolve().parents[1] / 'examples'


def run(*args, ok=True):
    p = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if (p.returncode == 0) != ok:
        raise RuntimeError(f'{args}: exit {p.returncode}, {p.stderr}')
    return p.stdout


def read(file, frames):
    with wave.open(str(file)) as src:
        assert src.getparams()[:4] == (2, 2, 48000, frames)
        raw = src.readframes(frames)
        assert len(raw) == frames*4
        return raw


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    out = root / 'test.wav'
    tree = root / 'tree.wav'
    recipe = examples / 'vesper.bell'
    assert '64 modes' in run(exe, 'inspect')
    assert '48 modes' in run(exe, 'inspect', '--profile', 'temple')
    limited = root / 'limited.bell'
    limited.write_text('profile=minster\nmodes=10\n')
    assert '10 modes' in run(exe, 'inspect', '--patch', limited)
    assert '2 modes' in run(exe, 'inspect', '--patch', limited, '--modes', '2')
    limited.write_text('# Bellfoundry 1\nprofile=temple\nmodes=64\n')
    assert '48 modes' in run(exe, 'inspect', '--patch', limited)
    assert '128 modes' in run(exe, 'inspect', '--patch', limited, '--modes', '128')
    giant = examples / 'great-bell.bell'
    text = run(exe, 'inspect', '--patch', giant)
    assert '4.000 m' in text and '2048 modes' in text
    for f in ['original', 'rim', 'axial', 'shell', 'local']:
        lines = run(exe, 'inspect', '--patch', giant, '--family', f).splitlines()[3:]
        assert lines and all(line.split()[-1] == f for line in lines)
    assert '66 modes' in run(exe, 'inspect', '--modes', '66')
    run(exe, 'inspect', '--family', 'rim', '--modes', '2', ok=False)
    for k, v in [('modes', '3'), ('modes', '2.5'), ('modes', '0'), ('modes', '2050'),
                 ('family', 'air'), ('damping', '.24'), ('damping', '4.1'),
                 ('velocity', 'nan'), ('angle', '-181'), ('pitch', '100hz'), ('seed', '4294967296'),
                 ('seconds', 'inf'), ('hit', '0:2:'), ('hit', '20'), ('profile', 'bogus'), ('unknown', '1')]:
        run(exe, 'render', out, '--'+k, v, ok=False)
        assert not out.exists()
    run(exe, 'render', out, '--seconds', '.5', '--hit', '.2:1.6:.81:5', '--hit', '.1:2',
        '--space', 'dry', '--patch', recipe)
    audio = read(out, 24000)
    assert not any(audio[:4800*4]) and any(audio[4800*4:4850*4])
    assert all(a == b for a, b in struct.iter_unpack('<hh', audio))
    assert audio[-4:] == bytes(4)
    run(exe, 'render', out, '--seconds', '.5', '--patch', recipe, '--hit', '.1:2', '--hit', '.2:1.6:.81:5')
    wet = read(out, 24000)
    assert wet[:5000*4] == audio[:5000*4]
    assert any(a != b for a, b in struct.iter_unpack('<hh', wet))

    adapter = (sys.executable, examples / 'tree_export.py', out, tree)
    run(*adapter, '--wake')
    preview = read(tree, 72000)
    assert not any(preview[:12000*4])
    left, right = zip(*struct.iter_unpack('<hh', preview[:48000*4]))
    assert max(left) == 164 and not any(right)
    for (a,b), (l,r) in zip(struct.iter_unpack('<hh', wet), struct.iter_unpack('<hh', preview[48000*4:])):
        assert abs(l) <= 520 and r == round((a+b)/2 * 10**(-12/20))
    run(*adapter, ok=False)  # no clobber
    assert read(tree, 72000) == preview
    tree.unlink()
    run(*adapter)
    assert read(tree, 24000) == preview[48000*4:]
