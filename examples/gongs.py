"""Pack the three desktop gong studies in a local, offline player."""
import base64
from pathlib import Path
import sys
import wave

build = Path(sys.argv[1])
page = Path(__file__).with_name('gongs.html').read_text(encoding='utf-8')
for name in ('temple', 'tam-tam', 'rising'):
    path = build / 'previews' / 'gongs' / (name + '.wav')
    with wave.open(str(path)) as src:
        if src.getparams()[:4] != (2, 2, 48000, 18 * 48000):
            raise ValueError(f'Unexpected format: {path}')
    page = page.replace('@' + name + '@', base64.b64encode(path.read_bytes()).decode('ascii'))
(build / 'GongAudition.html').write_text(page, encoding='utf-8')
