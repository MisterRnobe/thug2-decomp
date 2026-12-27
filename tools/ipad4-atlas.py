"""Estimate draw savings on the baked route without changing a single draw."""
from pathlib import Path
import runpy
import sys
from statistics import mean

read = runpy.run_path(str(Path(__file__).with_name("ipad4-bake.py")))["read"]


def route(city):
    path = Path(f'out/ipad4/atlas-{city}-baked.log')
    name, frames = read(path, 'baked')
    baseline, control = read(Path(f'out/ipad4/actual-{city}-count.log'), 'count')
    if name != city or baseline != city:
        raise ValueError(f"{city}: incorrect map")
    samples, pages = {}, (0, 0)
    for line in path.read_text().splitlines():
        if line.startswith("atlas_pages "):
            pages = tuple(map(int, line.split()[1:]))
        if line.startswith("atlas "):
            tick, draws, baked, near, compatible, small, large, contiguous = map(int, line.split()[1:])
            if (tick in samples or not 0 <= compatible <= near <= max(0, baked-1) or
                    not 0 <= baked <= draws or not all(0 <= n <= compatible for n in (small,large,contiguous))):
                raise ValueError(f"{city}: inconsistent counters at {tick}")
            samples[tick] = draws, baked, near, compatible, small, large, contiguous
    if min(pages) <= 0:
        raise ValueError(f"{city}: no atlas layout")
    print(f"{city} pages 1024/2048={pages}, full RGBA8 MiB={pages[0]*4}/{pages[1]*16}")
    # The standard build already gathers every index on the CPU.
    # A zero continuous count is not evidence that ranges are disjoint.
    for f in frames:
        f.atlas = samples[f.tick]
        if f.profile and f.atlas[0] != f.profile['drawStatic'][1]:
            raise ValueError(f"{city}: page draws disagree at {f.tick}")
    return frames, control


def summary(name, frames, control):
    def calls(f):
        return sum(f.profile[k][1] for k in ('drawStatic','drawLayer','drawDirect'))
    before = mean(calls(f) for f in control if f.profile)
    detailed = [f for f in frames if f.profile]
    after = mean(calls(f) for f in detailed)
    print(name, len(frames), "frames", " ".join(
        f"{key}={mean(values):.3f}" for key, values in zip(
            "page baked adjacent compatible 1024 2048 contiguous_EBO".split(),zip(*(f.atlas for f in frames)),strict=True)))
    print(f"  detailed draws: original={before:.3f} baked={after:.3f}",end="")
    for key, i in (("1024",4),("2048",5),("unlimited",3)):
        saved = mean(f.atlas[i] for f in detailed)
        print(f" {key}={after-saved:.3f} (-{saved/after:.2%} vs baked)",end="")
    print()


if __name__ == '__main__':
    all_frames, all_control = [], []
    for city in sys.argv[1:] or ['BE','BA','BO']:
        frames, control = route(city)
        summary(city,frames,control)
        all_frames.extend(frames)
        all_control.extend(control)
    if len(all_frames) > len(frames):
        summary("Overall",all_frames,all_control)
