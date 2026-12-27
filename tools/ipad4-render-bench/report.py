"""Summarize complete repeats of the standalone iPad CPU benchmark."""
from collections import defaultdict
from statistics import median, mean
import sys

metrics = ("commands", "batch", "layout", "neon", "gather")
points = defaultdict(list)
runs = 0
seen = set()
with open(sys.argv[1]) as log:
    for line in log:
        if line.strip() == "PASS":
            if any(sum(city == m for city, _ in seen) != 15 for m in ("BA", "BO", "BE")):
                sys.exit("Incomplete run")
            runs += 1
            seen.clear()
        elif " candidates=" in line:
            city, name, *fields = line.split()
            key = city, name
            if key in seen:
                sys.exit("Repeated view in run")
            seen.add(key)
            points[key].append(dict(field.split("=") for field in fields))
if seen or not runs or len(points) != 45:
    sys.exit("Expected complete runs of 45 views")

print(f"{runs} runs, microseconds per view, paired median change")
for city in ("BA", "BO", "BE", "all"):
    views = [v for (m, _), v in points.items() if m == city or city == "all"]
    print(city, *(f"{k}={mean(int(v[0][k]) for v in views):.1f}"
                  for k in ("candidates", "draws", "saved", "bytes")))
    for k in metrics:
        pairs = [tuple(median(float(r[k].split("/")[i]) for r in v) for i in (0, 1))
                 for v in views]
        delta = [b-a for a, b in pairs]
        print(f"{k:10} {median(a for a,b in pairs):7.2f} -> {median(b for a,b in pairs):7.2f}"
              f" delta {median(delta):+7.2f} faster {sum(d < 0 for d in delta)}/{len(delta)}")
