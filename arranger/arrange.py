#!/usr/bin/env python3
"""Turn local notation into Bellfoundry scores, stereo previews and cue sheets."""
import argparse
import base64
import hashlib
import io
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import wave
import zipfile
from xml.etree import ElementTree

import mido

HERE = Path(__file__).resolve().parent
FORMATS = {'.abc': 'abc', '.krn': 'humdrum', '.musicxml': 'musicxml',
           '.xml': 'musicxml', '.mxl': 'musicxml'}
MIDI = {'.mid', '.midi'}
RATE = 48000


def unpack(path):
    # Read just the designated MusicXML member, never extract an archive.
    with zipfile.ZipFile(path) as z:
        def member(name):
            if z.getinfo(name).file_size > 32 * 1024**2:
                raise ValueError('oversized MusicXML member')
            return z.read(name)
        container = ElementTree.fromstring(member('META-INF/container.xml'))
        root = container.find('.//{*}rootfile')
        if root is None:
            raise ValueError('missing MusicXML rootfile')
        return member(root.attrib['full-path'])


def load(path):
    ext = path.suffix.lower()
    if ext in MIDI:
        return mido.MidiFile(filename=str(path))
    if ext not in FORMATS:
        raise ValueError('unsupported score format')
    import verovio
    data = unpack(path) if ext == '.mxl' else path.read_bytes()
    toolkit = verovio.toolkit()
    if not toolkit.setInputFrom(FORMATS[ext]) or not toolkit.loadData(data.decode('utf-8-sig')):
        raise ValueError('Verovio could not read this score')
    return mido.MidiFile(file=io.BytesIO(base64.b64decode(toolkit.renderToMIDI())))


def strikes(mid, speed=1., transpose=0, tracks=None):
    if mid.type == 2 or mid.ticks_per_beat <= 0:
        raise ValueError('expected synchronous MIDI with ticks per beat')
    # Retain tempo messages from all tracks, including the conductor when soloing.
    if tracks and any(i < 0 or i >= len(mid.tracks) for i in tracks):
        raise ValueError('invalid track number; check --list')
    timeline = []
    skipped = 0
    for index, track in enumerate(mid.tracks):
        tick = 0
        for msg in track:
            tick += msg.time
            if msg.type == 'set_tempo':
                timeline.append((tick, msg))
            elif msg.type == 'note_on' and msg.velocity and (not tracks or index in tracks):
                if msg.channel == 9:
                    skipped += 1
                else:
                    timeline.append((tick, msg))
    hits = {}
    seconds, last, tempo = 0., 0, 500000
    for tick, msg in sorted(timeline, key=lambda e: e[0]):
        seconds += mido.tick2second(tick-last, mid.ticks_per_beat, tempo) / speed
        last = tick
        if msg.type == 'set_tempo':
            tempo = msg.tempo
            continue
        pitch = msg.note + transpose
        while pitch < 30:
            pitch += 12
        while pitch > 86:
            pitch -= 12
        key = (round((seconds + .25) * RATE), pitch)
        hits[key] = max(hits.get(key, 0), msg.velocity)
    if not hits:
        raise ValueError('no pitched notes in selected tracks (MIDI channel 10 is percussion)')
    return [(frame, pitch, vel) for (frame, pitch), vel in sorted(hits.items())], skipped


def write_score(folder, hits):
    # Dense repeated figures get shorter sustain. Reuse each physical shell.
    times = {}
    for frame, pitch, _ in hits:
        times.setdefault(pitch, []).append(frame)
    lines = []
    for n, attacks in sorted(times.items()):
        bass = n < 48
        gaps = sorted((b-a)/RATE for a, b in zip(attacks, attacks[1:]))
        interval = gaps[len(gaps)//3] if gaps else 2
        decay = min(.9 if bass else 1.36, (.5 if bass else .3) + interval*.58)
        settings = dict(profile='minster' if bass else 'carillon', mallet='steel' if bass else 'wood',
                        alloy='bronze', seed=1849 if bass else 2013, modes=2048,
                        split=1.12 if bass else .95, damping=.43 if bass else .44,
                        height=.93 if bass else .98, angle=2 if bass else 3, decay=f'{decay:.5f}')
        recipe = f'n{n}.bell'
        (folder / recipe).write_text('# Bellfoundry 2\n' + ''.join(f'{k}={v}\n' for k,v in settings.items()))
        lines.append(f'bell n{n} {440 * 2**((n-69)/12):.8f} {recipe}')
    for frame, n, v in hits:
        velocity = (.38 + 2.94 * v / 127) * (.87 if n < 48 else 1)
        lines.append(f'hit n{n} {frame/RATE:.9f}:{velocity:.5f}')
    (folder / 'music.score').write_text('\n'.join(lines) + '\n')


def render(path, library, engine, args):
    options = [args.speed, args.transpose, args.track, args.space, args.tail, args.gain]
    digest = hashlib.sha256(path.read_bytes())
    digest.update(json.dumps([path.name, options], ensure_ascii=False).encode())
    dest = library / digest.hexdigest()[:20]
    if dest.exists():
        print('Already imported:', path.name)
        return
    mid = load(path)
    hits, skipped = strikes(mid, args.speed, args.transpose, args.track)
    duration = math.ceil(hits[-1][0] * 1000 / RATE) + args.tail * 1000
    if duration > 600000:
        raise ValueError('over 600 seconds including tail; split the piece or increase --speed')
    print(f'{path.name}: {len(hits)} strikes, {len(set(n for _, n, _ in hits))} bells, '
          f'{duration/1000:.2f}s, {skipped} percussion hits omitted', flush=True)
    with tempfile.TemporaryDirectory(dir=library) as tmp:
        folder = Path(tmp) / 'entry'
        folder.mkdir()
        write_score(folder, hits)
        wav = folder / 'preview.wav'
        subprocess.run([engine, 'render', wav, '--score', folder / 'music.score',
                        '--space', args.space, '--gain', str(args.gain), '--seconds', str(duration/1000)], check=True)
        with wave.open(str(wav)) as audio:
            if audio.getparams()[:4] != (2, 2, RATE, duration*48):
                raise ValueError('unexpected audio format or duration')
        entry = dict(title=path.name, duration_ms=duration, space=args.space, speed=args.speed,
                     transpose=args.transpose, tracks=args.track, gain=args.gain, skipped_drums=skipped,
                     cues=[[round(f/48), n, v] for f,n,v in hits])
        (folder / 'cues.json').write_text(json.dumps(entry, separators=(',', ':')), encoding='utf-8')
        with zipfile.ZipFile(folder/'score.zip', 'w', compression=zipfile.ZIP_DEFLATED) as archive:
            for file in sorted(folder.iterdir()):
                if file.suffix in ('.score', '.bell', '.json'):
                    archive.write(file, file.name)
        folder.rename(dest)


def index(library):
    items = []
    for file in sorted(library.glob('*/cues.json'), key=lambda p: p.stat().st_mtime, reverse=True):
        if len(file.parent.name) != 20 or not all(c in '0123456789abcdef' for c in file.parent.name):
            continue
        item = json.loads(file.read_text(encoding='utf-8'))
        item['audio'] = file.parent.name + '/preview.wav'
        item['bundle'] = (file.parent/'score.zip').exists()
        items.append(item)
    template = (HERE / 'library.html').read_text(encoding='utf-8')
    data = json.dumps(items, separators=(',', ':')).replace('<', r'\u003c')
    (library / 'index.html').write_text(template.replace('/*LIBRARY*/', data), encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='one local score or a folder (nonrecursive)')
    parser.add_argument('--library', type=Path, default=Path.home()/'Music'/'Bellfoundry'/'Library')
    parser.add_argument('--engine', type=Path, default=HERE.parent/'build'/'bellfoundry')
    parser.add_argument('--list', action='store_true', help='list track numbers without rendering')
    parser.add_argument('--track', type=int, action='append', help='include this zero-based track (repeatable)')
    parser.add_argument('--transpose', type=int, default=0, choices=range(-48,49), metavar='SEMITONES')
    parser.add_argument('--speed', type=float, default=1.)
    parser.add_argument('--space', choices=['dry','tower','cathedral'], default='tower')
    parser.add_argument('--tail', type=int, default=8, choices=range(1,61), metavar='SECONDS')
    parser.add_argument('--gain', type=float, default=-15., help='ensemble gain in dB (-60 to 0)')
    args = parser.parse_args()
    if not .25 <= args.speed <= 4 or not -60 <= args.gain <= 0:
        parser.error('expected speed 0.25–4 and gain -60–0')
    paths = [args.source]
    if args.source.is_dir():
        paths = sorted(p for p in args.source.iterdir() if p.is_file() and p.suffix.lower() in MIDI | FORMATS.keys())
    if not args.list:
        args.library.mkdir(parents=True, exist_ok=True)
    failed = False
    for path in paths:
        try:
            if args.list:
                print(path.name)
                for i, track in enumerate(load(path).tracks):
                    count = sum(1 for m in track if m.type == 'note_on' and m.velocity)
                    print(f'  {i}: {track.name!r} ({count} attacks)')
            else:
                render(path, args.library, args.engine.resolve(), args)
        except Exception as exc:
            print(f'{path.name}: {exc}', file=sys.stderr)
            failed = True
    if not args.list:
        index(args.library)
        print('Open:', args.library/'index.html')
    return int(failed)


if __name__ == '__main__':
    sys.exit(main())
