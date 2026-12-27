from pathlib import Path
import csv,json,sys
d=Path(sys.argv[1])
def load(name):return list(csv.DictReader((d/name).open()))
summary=load('summary.csv');pairs=load('pairs.csv');checks=load('checks.csv')
repeat=d.parent/'retest/run/repeats.csv'
repeats=list(csv.DictReader(repeat.open())) if repeat.exists() else []
template=Path(__file__).with_name('view.html').read_text()
(d/'index.html').write_text(template.replace('/*DATA*/',json.dumps([summary,pairs,checks,repeats],ensure_ascii=False).replace('<','\\u003c')))
