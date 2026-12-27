"""Compare the existing warm-up RGB samples. Moving objects and HUD can differ."""
from pathlib import Path
import argparse


def read(path):
    magic, dims, maximum, data = path.read_bytes().split(b'\n', 3)
    w, h = map(int, dims.split())
    if (magic, maximum) != (b'P6', b'255') or (w, h) != (682, 512) or len(data)!=w*h*3:
        raise ValueError(f'Unexpected Retina capture {path}')
    if max(data)-min(data)<32:
        raise ValueError(f'Blank capture {path}')
    return data


def compare(city):
    a,b = [read(Path(f'out/ipad4/{mode}-{city}-profile/warmup.ppm')) for mode in ('posbase','pos16')]
    errors = [abs(x-y) for x,y in zip(a,b)]
    peak = [max(errors[i:i+3]) for i in range(0,len(errors),3)]
    print(f'{city} RGB-MAE={sum(errors)/len(errors):.4f} identical={peak.count(0)/len(peak):.3%} '
          f'peak>16={sum(x>16 for x in peak)/len(peak):.3%}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cities', nargs='*', default=['BE','BA','BO'])
    for city in parser.parse_args().cities:
        if city not in ('BE','BA','BO'):
            parser.error('expected BE, BA or BO')
        compare(city)
