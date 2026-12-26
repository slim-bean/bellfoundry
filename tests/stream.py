"""Offline stream tests. Replace SSH entirely; never open a socket or sound device."""
from argparse import Namespace
import io
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
from unittest.mock import patch
import wave

exe = Path(sys.argv[1]).resolve()
examples = Path(__file__).resolve().parents[1] / 'examples'
sys.path.insert(0, str(examples))
import tree_export
import tree_stream


class Pipe(io.BytesIO):
    def close(self):
        self.payload = self.getvalue()
        super().close()


def send(audio, **options):
    args = Namespace(host='user@dummy.invalid', device='null', buffer_ms=250, wake=False)
    vars(args).update(options)
    with wave.open(io.BytesIO(audio), 'rb') as src:
        tree_stream.stream(src, args)


with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp) / 'test.wav'
    cmd = [str(exe), 'render', '-', '--score', str(examples / 'coupling.score'),
           '--seconds', '3.123', '--threads', '2', '--sympathy', '.7']
    data = subprocess.check_output(cmd)
    cmd[2] = str(src)
    subprocess.run(cmd, check=True)
    assert src.read_bytes() == data
    with patch.object(tree_stream.subprocess, 'Popen') as ssh:
        child = ssh.return_value.__enter__.return_value
        child.wait.return_value = 0
        for wake in [False, True]:
            child.stdin = Pipe()
            send(data, wake=wake)
            dst = Path(tmp) / f'preview-{wake}.wav'
            tree_export.export(src, dst, wake)
            with wave.open(str(dst)) as ref:
                assert child.stdin.payload == ref.readframes(ref.getnframes())
            command = ssh.call_args[0][0]
            assert command[0:2] == ['ssh', '-T'] and 'StrictHostKeyChecking=yes' in command
            assert command[-2] == 'user@dummy.invalid'
            assert shlex.split(command[-1]) == ['exec', 'aplay', '-q', '-D', 'null', '-t', 'raw',
                '-f', 'S16_LE', '-c', '2', '-r', '48000', '-B', '250000', '-F', '25000', '-R', '0']
        ssh.reset_mock()
        for options in [dict(host='-oFoo'), dict(device=''), dict(buffer_ms=10), dict(buffer_ms=1200)]:
            try:
                send(data, **options)
                raise AssertionError('invalid option accepted')
            except ValueError:
                pass
        ssh.assert_not_called()
        child.stdin = Pipe()
        try:
            send(data[:-5])
            raise AssertionError('truncated stream accepted')
        except ValueError:
            child.terminate.assert_called_once()
        child.stdin = Pipe()
        child.wait.return_value = 7
        try:
            send(data)
            raise AssertionError('failed player ignored')
        except RuntimeError as exc:
            assert 'SSH or aplay' in str(exc)
