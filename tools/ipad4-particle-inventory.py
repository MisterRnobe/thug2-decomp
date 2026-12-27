"""Index static level QB emitter definitions. Never execute game scripts."""
import argparse
from collections import Counter
import csv
from pathlib import Path
import struct
import re
import zlib

NAME = 0x16
FIELDS = 'type texture blendmode emitrate lifetime startRadius midRadius endRadius startAlpha midAlpha endAlpha alphaCutoff max emitScript suspendDistance'.lower().split()


def tokens(data, names):
    # Payload sizes follow engine/script/qb.cpp step_over_token.
    i = 0
    while i < len(data):
        start = i
        op = data[i]
        i += 1
        value = None
        if not op:
            break
        if op == 0x2b:
            key, = struct.unpack_from('<I', data, i)
            end = data.index(0, i+4)
            names[key] = data[i+4:end].decode('latin1')
            i = end+1
            continue
        if op in (2, NAME, 0x17, 0x18, 0x1a, 0x2e, 0x43, 0x44, 0x46, 0x4a):
            fmt = {0x17:'<i', 0x1a:'<f'}.get(op, '<I')
            value, = struct.unpack_from(fmt, data, i)
            i += 4
        elif op in (0x1b,0x1c,0x2f,0x37,0x40,0x41):
            n, = struct.unpack_from('<I', data, i)
            i += 4 + n*(1 if op in (0x1b,0x1c) else 6)
        elif op in (0x47,0x48,0x49):
            i += 2
        elif op in (0x1e,0x1f):
            i += 12 if op == 0x1e else 8
        elif op > 0x4a or op in (0x10,0x19,0x1d,0x2a,0x31):
            raise ValueError(f'unknown token {op:x} at {start}')
        if i > len(data):
            raise ValueError(f'truncated token at {start}')
        if op not in (1,2):
            yield op, value, start


def script_limits(stream, names):
    # Literal settings in the same QB file. Branches may select different
    # values at runtime, so report maxima rather than an invented average.
    commands = {'setlife':{'max':'life_max'}, 'emitrate':{'rate':'rate_max'},
                'setparticlesize':{'sw':'start_width_max','ew':'end_width_max'},
                'setcolor':{'sa':'start_alpha_max','ea':'end_alpha_max'}}
    result = {}
    current = None
    for i, (op, value, _) in enumerate(stream):
        if op == 0x23 and i+1<len(stream):
            current = result.setdefault(names.get(stream[i+1][1]), {})
        elif op == 0x24:
            current = None
        elif current is not None and op == NAME:
            fields = commands.get(names.get(value, '').lower())
            if not fields:
                continue
            j = i+1
            while j+2<len(stream) and stream[j][0]==NAME and stream[j+1][0]==7:
                field = fields.get(names.get(stream[j][1], '').lower())
                kind, arg, _ = stream[j+2]
                if field and kind in (0x17,0x1a):
                    current[field] = max(current.get(field,arg),arg)
                j += 3
    return result


def definitions(path, names):
    # Keep direct fields separate from nested structures. Resolve names after
    # decoding the trailing checksum table.
    stream = list(tokens(path.read_bytes(), names))
    scripts = script_limits(stream,names) if "particle_data" in path.stem.lower() else {}
    stack = []
    def name(key):
        return names.get(key, f'0x{key:08x}')
    for i, (op, value, offset) in enumerate(stream):
        if op == 3:
            label = name(stream[i-2][1]) if i>=2 and stream[i-2][0]==NAME and stream[i-1][0]==7 else ''
            stack.append((label, offset, {}))
        elif op == 4:
            label, start, fields = stack.pop()
            if str(fields.get('class')).lower() != 'particleobject' and not label.lower().endswith('_particle_params'):
                continue
            yield dict(level=path.parent.name, file=path.name, offset=start,
                       name=label or fields.get('name',''), source='preset' if label else 'node',
                       local_space=int(fields.get('local_space',False)),
                       **{k:fields.get(k,'') for k in FIELDS},
                       **{k:scripts.get(fields.get('emitscript'),{}).get(k,'') for k in
                          ('life_max','rate_max','start_width_max','end_width_max','start_alpha_max','end_alpha_max')})
        elif (stack and op==NAME and value==0xb7b7240d and stream[i-1][0]!=7
              and (i+1==len(stream) or stream[i+1][0]!=7)):
            stack[-1][2]['local_space']=True
        elif stack and op==NAME and i+2<len(stream) and stream[i+1][0]==7:
            kind, arg, _ = stream[i+2]
            if kind in (NAME,0x17,0x18,0x1a):
                stack[-1][2][name(value).lower()] = name(arg) if kind==NAME else arg
    if stack:
        raise ValueError('unfinished structure')


def scan(root, out):
    paths = sorted(p for p in root.rglob('*') if p.suffix.lower()=='.qb')
    rows, names = [], {}
    for path in paths:
        try:
            rows.extend(definitions(path, names))
        except (ValueError, IndexError, struct.error) as error:
            raise ValueError(f'{path}: {error}') from error
    if not rows:
        raise ValueError('no level particle definitions')
    out.mkdir(exist_ok=True, parents=True)
    with (out/'emitters.csv').open('w',newline='') as f:
        writer = csv.DictWriter(f, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)
    with (out/'levels.csv').open('w',newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['level','files','definitions','nodes','presets','textures'])
        for level,n in sorted(Counter(p.parent.name for p in paths).items()):
            group = [r for r in rows if r['level']==level]
            nodes = sum(r['source']=='node' for r in group)
            writer.writerow([level,n,len(group),nodes,len(group)-nodes,len({r['texture'].lower() for r in group if r['texture']})])
    with (out/'textures.csv').open('w',newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['texture','definitions','levels','types'])
        for texture, total in Counter(r['texture'].lower() for r in rows if r['texture']).most_common():
            group = [r for r in rows if r['texture'].lower()==texture]
            writer.writerow([texture,total,' '.join(sorted({r['level'] for r in group})),
                             ' '.join(sorted({r['type'].lower() for r in group}))])
    print(len(paths), 'QB files,', len(rows),'definitions')
    for key in ('source','type','blendmode','texture'):
        counts = Counter(str(r[key]).lower() for r in rows)
        missing = counts.pop('',0)
        print(key,len(counts),'missing',missing,counts.most_common(14))


def check_groups(out, atlas):
    """Check static eligibility. Runtime grouping also requires overlap and compatible materials."""
    with atlas.open() as f:
        line = next((line for line in f if line.startswith('static constexpr uint32_t groupKeys[]{')), '')
    keys = [int(x,16) for x in re.findall(r'0x([0-9a-f]{8})u',line)]
    if not keys or len(keys)!=len(set(keys)) or 0 in keys:
        raise ValueError('Missing or ambiguous particle clip table')
    kinds = {'newflat','flat','shaded','ribbon','flatribbontail'}
    with (out/'emitters.csv').open() as f:
        rows = list(csv.DictReader(f))
    textures = {r['texture'].lower() for r in rows if r['texture']}
    missing = {t for t in textures if zlib.crc32(t.encode())^0xffffffff not in keys}
    unknown = {r['type'].lower() for r in rows}-kinds
    if missing or unknown:
        raise ValueError(f'Unmapped textures {sorted(missing)}, unsupported families {sorted(unknown)}')
    print(f'{len(rows)} definitions, {len(textures)} named textures in {len(keys)} clips, '
          f'{sum(not r["texture"] for r in rows)} without a texture')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=Path('out/macos-game-data/Data/levels'))
    parser.add_argument('--out',type=Path,default=Path('out/ipad4/inventory'))
    parser.add_argument('--atlas',type=Path,help='Check the generated effect_atlas.inc against the inventory')
    args = parser.parse_args()
    scan(args.root,args.out)
    if args.atlas:
        check_groups(args.out,args.atlas)
