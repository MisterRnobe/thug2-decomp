"""Pack translated gameplay audio at native speed, keeping cutscenes unchanged."""
import argparse
import json
import struct
import wave
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('outputs', type=Path)
parser.add_argument('destination', type=Path)
args = parser.parse_args()
loc = args.outputs / 'Localization'
voices = json.loads((loc / 'voice-subtitles.json').read_text())
pcm = Path(__file__).resolve().parents[1] / 'out/macos-game-data/Data/streams/pcm'
index = (pcm / 'pcm.dat').read_bytes()
takes = args.outputs / 'Kimi-RU/voices'
groups = {}
with (pcm / 'pcm.wad').open('rb') as wad:
    for key, row in voices.items():
        checksum, offset, size = struct.unpack_from('<III', index, 4 + row['id'] * 12)
        if key != f'{checksum:08x}':
            raise ValueError(f'PCM index mismatch: {key}')
        wad.seek(offset)
        clip = wad.read(size)
        if len(clip) != size or clip[:4] != b'BIKi':
            raise ValueError(f'Invalid Bink clip: {key}')
        groups.setdefault((clip, row['ru']), []).append(key)

dest = args.destination
dest.mkdir(parents=True, exist_ok=False)
for keys in groups.values():
    # A missing take can use another key only for identical original audio and translation.
    fallback = next((k for k in keys if (takes / (k + '.wav')).is_file()), None)
    if not fallback:
        raise ValueError(f'Missing voice: {keys}')
    for key in keys:
        path = takes / (key + '.wav')
        with wave.open(str(path if path.is_file() else takes / (fallback + '.wav'))) as wav:
            if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (44100, 1, 2):
                raise ValueError(f'Expected mono 44100 Hz 16-bit PCM: {key}')
            data = wav.readframes(wav.getnframes())
            if not 0 < len(data) == wav.getnframes() * 2 <= 120 * 88200:
                raise ValueError(f'Invalid duration: {key}')
        (dest / (key + '.s16le')).write_bytes(data)
# The story selector builds its captions from several script fragments.
pack = (loc / 'ui-only.pack').read_bytes()
existing = {row.partition(b'\t')[0] for row in pack.splitlines()}
extra = {
    'Story Mode Options': 'Настройки сюжета',
    'Continue Story Mode': 'Продолжить сюжет',
    'Start New Story Mode': 'Начать новый сюжет',
    'Classic Mode Options': 'Настройки классики',
    'Continue Classic Mode': 'Продолжить классику',
    'Start New Classic Mode': 'Начать классику',
    'Rodney Mullen': 'Родни Маллен',
    'Bob Burnquist': 'Боб Бёрнквист',
}
for key, value in extra.items():
    for source, target in [(key, value), (key.upper(), value.upper())]:
        if source.encode() not in existing:
            pack += f'{source}\t{target}\n'.encode('cp1251')
(dest / 'ui.ru.pack').write_bytes(pack)
print(f'Packed {len(voices)} gameplay voices at original speed')
