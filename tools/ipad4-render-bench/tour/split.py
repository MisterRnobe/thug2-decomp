"""Prepare remaining whole pairs after an interrupted run."""
from pathlib import Path
import shutil,sys
d=Path(sys.argv[1])
dest=d/'tail/run'
dest.mkdir(exist_ok=True,parents=True)
for path in (d/'run').glob('*.first'):
 city=path.stem
 s=path.with_suffix('.route').read_text().splitlines()
 completed=[int(l.split()[2]) for l in path.read_text(errors='replace').splitlines() if l.startswith('atlas leg ')]
 assert completed==list(range(2,2+len(completed)))
 a=s[:3]+s[3+len(completed)//2*2:]
 if len(completed)%2:a[3],a[4]=a[4],a[3]
 (dest/path.with_suffix('.route').name).write_text('\n'.join(a)+'\n')
 shutil.copy(path.with_suffix('.map'),dest)
