#!/usr/bin/env python3
"""Adapt a 48 kHz stereo render for Evergreen's left-sub/right-speaker DAC.

Creates a separate preview file, never connects to or installs on the tree.
"""
import argparse
import math
from pathlib import Path
import struct
import wave

RATE = 48000
SUB = 10 ** (-36 / 20)
MAIN = 10 ** (-12 / 20)


def wake():
    """Exactly one second of lead-in. Silent right, 200 Hz from 250 to 1000 ms."""
    data = bytearray(RATE * 4)
    for i in range(RATE // 4, RATE):
        t = (i - RATE // 4) / RATE
        edge = min(1, t / .075, (.75-t) / .075)
        gain = 32767 * 10 ** (-46 / 20) * math.sin(math.pi/2 * edge) ** 2
        struct.pack_into('<h', data, i*4, round(gain * math.sin(2*math.pi*200*t)))
    return data


def export(source, output, preroll):
    # Two cascaded 120 Hz one-poles pass the existing hum without inventing
    # a new fundamental. No normalization: harder strikes remain louder.
    alpha = 1 - math.exp(-2*math.pi*120/RATE)
    low = bass = 0.0
    with wave.open(str(source), 'rb') as src:
        if src.getparams()[:3] != (2, 2, RATE):
            raise ValueError('expected a 48 kHz, 16-bit stereo WAV')
        with output.open('xb') as handle, wave.open(handle, 'wb') as dst:
            dst.setparams((2, 2, RATE, 0, 'NONE', ''))
            if preroll:
                dst.writeframesraw(wake())
            while True:
                frames = src.readframes(4096)
                if not frames:
                    break
                data = bytearray()
                for left, right in struct.iter_unpack('<hh', frames):
                    mono = (left + right) / 2
                    low += alpha * (mono - low)
                    bass += alpha * (low - bass)
                    data.extend(struct.pack('<hh', round(SUB*bass), round(MAIN*mono)))
                dst.writeframesraw(data)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path, help='new file; will not overwrite an existing file')
    parser.add_argument('--wake', action='store_true', help='prepend one second for the sleeping subwoofer')
    args = parser.parse_args()
    try:
        export(args.source, args.output, args.wake)
    except (OSError, ValueError, wave.Error) as exc:
        parser.error(str(exc))
