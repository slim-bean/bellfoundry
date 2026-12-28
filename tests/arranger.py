"""Run with the optional arranger environment and a built CLI."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
import wave
import zipfile

import mido

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'arranger'))
import arrange


class Imports(unittest.TestCase):
    def test_tempo_and_channels(self):
        mid = mido.MidiFile(ticks_per_beat=480)
        tempo = mid.add_track()
        tempo.append(mido.MetaMessage('set_tempo', tempo=1000000, time=480))
        track = mid.add_track()
        for note, velocity, delay, channel in [(12, 45, 0, 0), (36, 88, 0, 1), (42, 45, 0, 9),
                                               (60, 0, 120, 0), (90, 80, 360, 0), (61, 49, 480, 1)]:
            track.append(mido.Message('note_on', note=note, velocity=velocity, time=delay, channel=channel))
        self.assertEqual(arrange.strikes(mid, tracks=[1]),
                         ([(12000,36,88), (36000,78,80), (84000,61,49)], 1))
        self.assertEqual(arrange.strikes(mid, speed=2, transpose=1)[0][-1], (48000,62,49))
        with self.assertRaises(ValueError):
            arrange.strikes(mid, tracks=[0])
        mid.type = 2
        with self.assertRaises(ValueError):
            arrange.strikes(mid)

    def test_formats(self):
        xml = '''<score-partwise version="3.1"><part-list><score-part id="P1"><part-name>Test</part-name>
        </score-part></part-list><part id="P1"><measure number="1"><attributes><divisions>1</divisions>
        <time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
        <note><pitch><step>C</step><octave>4</octave></pitch><duration>2</duration><type>half</type></note>
        <note><pitch><step>G</step><octave>4</octave></pitch><duration>2</duration><type>half</type></note>
        </measure></part></score-partwise>'''
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            (d/'test.musicxml').write_text(xml)
            (d/'test.abc').write_text('X:1\nT:Test\nM:4/4\nL:1/4\nK:C\nC2 G2 |]\n')
            (d/'test.krn').write_text('**kern\n=1\n2c\n2g\n==\n*-\n')
            with zipfile.ZipFile(d/'test.mxl', 'w') as z:
                z.writestr('META-INF/container.xml','<container><rootfiles><rootfile full-path="test.xml"/></rootfiles></container>')
                z.writestr('test.xml', xml)
            for path in d.iterdir():
                with self.subTest(path=path):
                    hits,_ = arrange.strikes(arrange.load(path))
                    self.assertEqual([n for _,n,_ in hits], [60,67])
                    self.assertGreater(hits[1][0], hits[0][0])

    def test_library(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            mid = mido.MidiFile(type=0)
            track = mid.add_track()
            for n in [41,64,75]:
                track.append(mido.Message('note_on', note=n, velocity=96))
                track.append(mido.Message('note_off', note=n, time=240))
            path = d/'<test>.mid'
            mid.save(path)
            args = arrange.argparse.Namespace(speed=1, transpose=0, track=None, space='tower', tail=1, gain=-15)
            for _ in range(2):
                arrange.render(path,d,arrange.HERE.parent/'build'/'bellfoundry',args)
            arrange.index(d)
            self.assertNotIn('<test>', (d/'index.html').read_text())
            cues, = d.glob('*/cues.json')
            with zipfile.ZipFile(cues.parent/'score.zip') as bundle:
                self.assertEqual(set(bundle.namelist()), {'music.score', 'n41.bell', 'n64.bell', 'n75.bell', 'cues.json'})
            self.assertEqual(json.loads(cues.read_text())['cues'], [[250,41,96],[500,64,96],[750,75,96]])
            with wave.open(str(cues.parent/'preview.wav')) as f:
                self.assertEqual(f.getnframes(),84000)
                self.assertFalse(any(f.readframes(12000)))
                self.assertTrue(any(f.readframes(48000)))


if __name__ == '__main__':
    unittest.main()
