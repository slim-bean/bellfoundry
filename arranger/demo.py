"""Write a short original two-part MIDI example, without playing it."""
import sys
from pathlib import Path

import mido


def write_demo(path):
    song = mido.MidiFile(type=1, ticks_per_beat=480)
    conductor = song.add_track('Tempo')
    for bpm, delay in [(106, 0), (124, 5760), (88, 4320)]:
        conductor.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(bpm), time=delay))
    for channel, (name, notes) in enumerate([
        ('Glass', [74, 81, 76, 78, 85, 81, 73, 76, 83, 78, 76, 73,
                   71, 78, 74, 76, 81, 78, 69, 76, 73, 80, 83, 76,
                   74, 78, 81, 85, 88, 81, 83, 78, 76, 73, 69, 64,
                   67, 74, 83, 81, 78, 76, 73, 69, 76, 81, 78, 74]),
        ('Bronze', [38, 45, 47, 42, 38, 45, 43, 38]),
    ]):
        track = song.add_track(name)
        for i, note in enumerate(notes):
            delay = 1440 if channel else 240
            velocity = 88 if channel else 65 + (i % 3 == 0)*18 + min(i, 48-i)
            track.append(mido.Message('note_on', channel=channel, note=note, velocity=velocity))
            track.append(mido.Message('note_off', channel=channel, note=note, time=delay))
    with path.open('xb') as f:
        song.save(file=f)


if __name__ == '__main__':
    write_demo(Path(sys.argv[1]))
