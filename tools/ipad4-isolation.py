"""Validate one complete isolated iPad route. Reject unmatched or corrupted captures."""
from collections import defaultdict
from math import isfinite
from pathlib import Path
from statistics import mean
import sys


def require(ok, message):
    if not ok:
        raise ValueError(message)


def report(text):
    rows = [s.split() for s in text.splitlines() if s.startswith('isolate ')]
    require(len(rows) >= 17 and rows[0][1] == 'start', 'missing start or incomplete log')
    _, _, mode, level = rows[0]
    require(mode in ('A','B','C','D','E') and level in ('BO','BA','BE'), 'bad build')
    require(rows[-1] == ['isolate', 'done', mode, '15'], 'missing route end')
    groups = defaultdict(list)
    names = {}
    seen = set()
    for row in rows[1:-1]:
        _, kind, tag, index, *rest = row
        require(tag == mode and kind in ('snapshot', 'sample', 'finish', 'ticks'), 'unexpected row')
        leg = int(index)
        require(0 <= leg < 15, 'bad leg')
        if kind != 'finish':
            name = rest.pop(0)
            require(names.setdefault(leg,name)==name, 'inconsistent location')
        fields = dict(item.split('=',1) for item in rest)
        def number(key):
            value = float(fields[key])
            require(isfinite(value) and value >= 0, f'bad {key}')
            return value
        require('errors' not in fields or number('errors') == 0, f'GL or capture failure at {leg}')
        key = (kind,)
        if kind == 'ticks':
            require(mode in ('A','E') and number('steps')==240, 'wrong tick coverage')
            require((number('pictures')==0)==(mode=='A'), 'wrong drawing mode')
            require(number('ms')>0, 'missing tick timer')
            groups['tick ms'].append(number('ms'))
            if mode=='E':
                groups['frame ms'].append(number('ms')*240/number('pictures'))
        elif kind == 'snapshot':
            require(number('draws')>0 and number('w')==2048 and number('h')==1536, 'invalid drawable')
            require(number('pixelDiff')==0, f'changed sample pixels at leg {leg}, inspect manually')
            require((number('commands')>0)==(mode=='B'), 'wrong replay path')
        elif kind == 'sample':
            width, present = int(fields['width']), int(fields['present'])
            key = (kind,width,present)
            require(number('frames')==32 and number('draws')>0 and number('ms')>0, 'empty sample')
            if mode=='C':
                require(number('hits')>0, 'no retained packets')
                groups['coverage %'].append(100*number('hits')/(number('hits')+number('misses')))
            groups[f'{width} {"screen" if present else "no-swap"} ms'].append(number('ms'))
        require((leg,key) not in seen, 'duplicate sample')
        seen.add((leg,key))
    expected = {('ticks',)} if mode in ('A','E') else {
        ('snapshot',), ('finish',), ('sample',2048,0), ('sample',2048,1)}
    if mode=='B':
        expected.update(('sample',w,0) for w in (640,1024,1536))
    require(seen=={(i,k) for i in range(15) for k in expected}, 'incorrect route coverage')
    return level, mode, groups


if __name__ == '__main__':
    for filename in sys.argv[1:]:
        level, mode, groups = report(Path(filename).read_text())
        for label, values in groups.items():
            value = mean(values)
            rate = '' if label.endswith('%') else f' {1000/value:.2f} ' + ('Hz' if label=='tick ms' else 'FPS')
            print(level,mode,label,f'{value:.3f}',rate)
