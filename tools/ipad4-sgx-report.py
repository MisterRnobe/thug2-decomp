"""Join BO.probe blocks with the iPad SGX sampler, passing the game PID as its third argument.
Run ipad4-view-probe.py CITY-gpu.log before this script. Arguments are CITY.sgx files."""
import csv,sys
from pathlib import Path
from statistics import median
for file in map(Path,sys.argv[1:]):
    base=file.with_suffix('')
    log=Path(str(base)+'-gpu.log').read_bytes()
    blocks=list(csv.DictReader(Path(str(base)+'-gpu.csv').open()))
    lines=file.read_text().splitlines()
    cols=lines[0].split()
    assert cols[-1]=='board_s' # game PID supplied in place of compositor
    src=[dict(zip(cols,map(float,s.split()),strict=True)) for s in lines[1:]]
    results=[]
    print(file.name,'block mode n fps GPU Renderer Tiler processCores gpuBusyMs')
    for b in blocks:
        i=int(b['block'])
        lo=log.index(b'probe begin ' if not i else f'probe block {i-1} mode='.encode())
        hi=log.index(f'probe frame {i} '.encode())
        samples=[s for s in src if lo<s['log_bytes']<=hi]
        # Align statistics intervals using the file position. Omit first two samples
        # (transition + warmup), plus intervals with slow sampling or CPU time resets.
        rows=[]
        for a,s in zip(samples[1:],samples[2:]):
            dt=s['seconds']-a['seconds']
            if not (0<dt<.65 and s['read_ms']<50 and a['read_ms']<50):continue
            if s['board_s']<a['board_s'] or a['board_s']<0:continue
            rows.append([s[k] for k in ('gpu','renderer','tiler')]+[(s['board_s']-a['board_s'])/dt])
        if not rows:continue
        gpu,renderer,tiler,cores=[median(v) for v in zip(*rows)]
        fps=float(b['fps'])
        record=dict(block=i,test=b['test'],n=len(rows),fps=round(fps,1),gpu=gpu,renderer=renderer,tiler=tiler,
                    cores=round(cores,2),busy_ms_proxy=round(10*gpu/fps,2))
        results.append(record)
        print(*record.values())
    with file.with_suffix('.counters.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=results[0])
        writer.writeheader()
        writer.writerows(results)
