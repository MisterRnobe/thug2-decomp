"""Combine existing Russian takes, intro captions and UI for the local Mac preview."""
import csv
import json
import re
import runpy
import struct
import subprocess
import wave
from difflib import SequenceMatcher
from pathlib import Path
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
voice = root.parent/'thug2-voice'
pcm = root/'out/macos-game-data/Data/streams/pcm'
dest = root/'out/build/macos-arm64/ru-preview'
api = runpy.run_path(str(root/'tools/ru-pack.py'))
lang = root/'localization/ru'
en = api['read'](root/'out/ru/en.json')
translations = {**api['read'](lang/'ru.json'), **api['read'](lang/'ui.json')}
if (lang/'translation.json').exists():
    translations.update({k:v for k,v in api['read'](lang/'translation.json').items() if v})
rows = api['compile_rows'](en, translations)
takes = {}
asr = {}
for group in ('training_v3','muska_v2'):
    for path in (voice/group).glob('check*.txt'):
        for line in path.read_text().splitlines():
            if '.wav ' in line:
                key, value = line.split(' ', 1)
                asr[key] = value.strip()

def normalized(text):
    return re.sub(r'\W','',text.lower().replace('ё','е'))

def select(i, target, candidates):
    def score(p):
        words = asr.get(str(p.relative_to(voice)), '')
        return SequenceMatcher(None, normalized(words), normalized(target)).ratio()
    takes[i] = (max(sorted(candidates), key=score),target)

for table,pattern in [('lines.tsv','ru_omni_{}_plain_*.wav'),('fixed24_terms.tsv','ru_fixed24_terms{}.wav'),
                      ('muska_v2/final.tsv','muska_v2/ru_{}_*.wav')]:
    for row in csv.reader((voice/table).read_text().splitlines(), delimiter='\t'):
        if row:
            select(int(row[0]),row[-1],voice.glob(pattern.format(row[0])))
for table in ['game.txt','extra_ru.txt']:
    for line in (voice/'training_v3'/table).read_text().splitlines():
        key,target = line.split(' ',1)
        select(int(key),target,voice.glob(f'training_v3/ru_{key}_*.wav'))

index = list(csv.DictReader((voice/'index.tsv').read_text().splitlines(),delimiter='\t'))
dat = (pcm/'pcm.dat').read_bytes()
manifest = []
with TemporaryDirectory(dir=dest.parent) as temp, (pcm/'pcm.wad').open('rb') as wad:
    stage = Path(temp)
    for i,(path,target) in sorted(takes.items()):
        key,offset,size = struct.unpack_from('<III',dat,4+i*12)
        item=index[i]
        if (int(item['id']),int(item['checksum'],16),int(item['offset']),int(item['size'])) != (i,key,offset,size):
            raise ValueError(f'wrong PCM release at {i}')
        wad.seek(offset)
        b=wad.read(size)
        if b[:4]!=b'BIKi' or struct.unpack_from('<I',b,40)[0]!=1 or struct.unpack_from('<HH',b,48)!=(44100,20480):
            raise ValueError(f'unsupported Bink sound {i}')
        frames=struct.unpack_from('<I',b,8)[0]
        offsets=struct.unpack_from(f'<{frames}I',b,56)
        samples=sum(struct.unpack_from('<I',b,(x&~1)+4)[0] for x in offsets if struct.unpack_from('<I',b,x&~1)[0])//2
        with wave.open(str(path),'rb') as w:
            duration=w.getnframes()/w.getframerate()
        speed=max(1,duration/(samples/44100-0.045))
        if speed>1.3: raise ValueError(f'check timing of {path}')
        filters=f'atempo={speed:.6f},' if speed>1 else ''
        filters+=f'aresample=44100,apad=whole_len={samples},atrim=end_sample={samples}'
        data=subprocess.check_output(['ffmpeg','-nostdin','-v','error','-i',str(path),'-af',filters,
                                      '-ac','1','-ar','44100','-f','s16le','-'])
        if len(data)!=samples*2 or not any(data): raise ValueError(path)
        (stage/f'{key:08x}.s16le').write_bytes(data)
        manifest.append(dict(id=i,checksum=f'{key:08x}',source=str(path.relative_to(voice)),
                             text=target,samples=samples,speed=round(speed,4)))
    (stage/'ui.ru.pack').write_bytes(b'THUG2-RU-1\n'+b''.join(k+b'\t'+v+b'\n' for k,v in sorted(rows.items())))
    (stage/'takes.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2))
    dest.mkdir(exist_ok=True)
    for path in stage.iterdir(): path.replace(dest/path.name)
print(f'{len(rows)} captions, {len(manifest)} voice clips in {dest}')
