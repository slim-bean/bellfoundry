#!/usr/bin/env python3
"""Send a Bellfoundry WAV on stdin to an existing SSH + ALSA endpoint."""
import argparse
import shlex
import subprocess
import sys
import wave

from tree_export import RATE, blocks, validate


def stream(src, args):
    validate(src)
    if not args.host or args.host.startswith('-') or not args.device:
        raise ValueError('expected an SSH destination and a nonempty device')
    if not 80 <= args.buffer_ms <= 1000:
        raise ValueError('buffer must be 80..1000 ms')
    # A single remote command, no PTY, no listener, no files on the player.
    # Ask ALSA to accumulate a full buffer before starting, then let its clock
    # and the pipes supply backpressure. This is not a low-latency pad path.
    player = ['aplay', '-q', '-D', args.device, '-t', 'raw', '-f', 'S16_LE',
              '-c', '2', '-r', str(RATE), '-B', str(args.buffer_ms * 1000),
              '-F', str(args.buffer_ms * 100), '-R', '0']
    ssh = ['ssh', '-T', '-o', 'BatchMode=yes', '-o', 'StrictHostKeyChecking=yes',
           '-o', 'ConnectTimeout=5', '-o', 'ServerAliveInterval=5',
           '-o', 'ServerAliveCountMax=2', '--', args.host, 'exec ' + shlex.join(player)]
    with subprocess.Popen(ssh, stdin=subprocess.PIPE) as child:
        try:
            for data in blocks(src, args.wake):
                child.stdin.write(data)
            child.stdin.close()
        except BaseException:
            child.terminate()
            raise
        if child.wait():
            raise RuntimeError(f'SSH or aplay failed (exit {child.returncode})')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('host', help='known SSH destination, e.g. user@host')
    parser.add_argument('--device', default='null', help='remote ALSA device (default: null, silent)')
    parser.add_argument('--buffer-ms', type=int, default=250, help='requested ALSA buffer, 80..1000 ms')
    parser.add_argument('--wake', action='store_true', help='prepend a one-second subwoofer wake lead-in')
    args = parser.parse_args()
    try:
        with wave.open(sys.stdin.buffer, 'rb') as src:
            stream(src, args)
    except (EOFError, OSError, RuntimeError, ValueError, wave.Error) as exc:
        parser.error(str(exc) or 'incomplete WAV header')


if __name__ == '__main__':
    main()
