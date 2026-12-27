"""Export the QB UI inventory and build a standalone Russian caption pack."""
import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

root = Path(__file__).resolve().parents[1]
work = root / 'out/ru'
tokens = re.compile(r'\\(?:[cbmsukt][a-zA-Z0-9]|.)|%%[a-zA-Z0-9_]+|%[a-zA-Z]')
punctuation = str.maketrans({'—':'-', '–':'-', '«':'"', '»':'"', '“':'"', '”':'"',
                             '…':'...', '’':"'", '\xa0':' ', '№':'No.', '®':'(R)'})


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate key {key}')
        result[key] = value
    return result


def read(path):
    data = json.loads(path.read_text(encoding='utf-8-sig'), object_pairs_hook=unique)
    if not isinstance(data, dict):
        raise ValueError(f'{path}: expected JSON object')
    return data


def write(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2)+'\n', encoding='utf8')


def catalog():
    return {k:v for k,v in read(work/'en.json').items() if not k.startswith('cutscene_subtitles.')}


def export(dest):
    en = catalog()
    sources, fr, de = [read(work/(name+'.json')) for name in ('sources','fr','de')]
    grouped = defaultdict(list)
    for k, v in en.items():
        grouped[v].append(k)
    dest.mkdir(exist_ok=True, parents=True)
    write(dest/'ui.en.json', en)
    write(dest/'ui.blank.json', dict.fromkeys(en, ''))
    write(dest/'ui.context.json', {
        k: dict(en=v, files=sources.get(k, []), fr=fr.get(k), de=de.get(k),
                controls=tokens.findall(v), shared_with=[i for i in grouped[v] if i != k])
        for k,v in en.items()})
    print(f'{len(en)} candidates, {len(grouped)} distinct strings, {len(en)-len(grouped)} shared entries')


def padding(s):
    return s[:len(s)-len(s.lstrip())], s[len(s.rstrip()):]


def encode(source, target):
    if not isinstance(target, str) or not target.strip():
        raise ValueError('expected nonempty string')
    if padding(source) != padding(target):
        raise ValueError('leading or trailing whitespace changed')
    if tokens.findall(source) != tokens.findall(target):
        raise ValueError(f'preserve {tokens.findall(source)} in order')
    text = target.translate(punctuation)
    if re.search(r'[^\x20-\x7eА-Яа-яЁё]', text) or re.search(r'[\x00-\x1f]', source):
        raise ValueError('unsupported character or raw newline')
    if text.count('\\') != source.count('\\') or text.count('%') != source.count('%'):
        raise ValueError('unexpected escape or percent sign')
    if len(text) > 1003 or any(len(w) >= 95 for w in text.split()):
        raise ValueError('caption or word exceeds UI buffer')
    return text.encode('cp1251')


def compile_rows(en, data):
    rows, owners, errors = {}, {}, []
    for key, value in data.items():
        if key not in en:
            errors.append(f'{key}: unknown or reserved key')
            continue
        if value == '':
            continue
        try:
            src = en[key].encode('latin1')
            dst = encode(en[key], value)
            if src in rows and rows[src] != dst:
                raise ValueError(f'conflicts with {owners[src]} for the same English caption')
            rows[src], owners[src] = dst, key
        except ValueError as ex:
            errors.append(f'{key}: {ex}')
    if errors:
        raise ValueError('\n'.join(errors))
    return rows


def build(path, output):
    rows = compile_rows(catalog(), read(path))
    data = b'THUG2-RU-1\n' + b''.join(k+b'\t'+v+b'\n' for k,v in sorted(rows.items()))
    if len(data) > 4194304:
        raise ValueError('pack exceeds 4 MiB')
    temp = output.with_name(output.name+'.tmp')
    temp.write_bytes(data)
    temp.replace(output)
    print(f'{len(rows)} captions, {len(data)} bytes -> {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    args = parser.add_subparsers(dest='action', required=True)
    args.add_parser('export').add_argument('--dest', type=Path, default=work/'handoff')
    pack = args.add_parser('build')
    pack.add_argument('translation', type=Path)
    pack.add_argument('--output', type=Path, default=work/'ui.ru.pack')
    a = parser.parse_args()
    try:
        if a.action == 'export':
            export(a.dest)
        else:
            build(a.translation, a.output)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
