"""Summary of train/late.sh: each run against the base run of the same width."""
import re
from pathlib import Path

def read(p):
    return {m[1]: (int(m[2]), int(m[3])) for m in re.finditer(r"(?m)^(.+?)\s+gen\s+(\d+)\s+vp\s+(\d+)", p.read_text())}

root = Path("runs/late")
base = {"w1000": "w1000_base", "w2000": "w2000_old190", "w4000": "w4000_base"}
for width, name in base.items():
    if not (root / f"{name}.txt").exists():
        continue
    b = read(root / f"{name}.txt")
    print(f"\n{name}: mean gen {sum(g for g, _ in b.values()) / len(b):.2f}; " + ", ".join(f"{c} {g}" for c, (g, _) in sorted(b.items())))
    rows = []
    for p in root.glob(f"{width}_*.txt"):
        r = read(p)
        both = [c for c in b if c in r]
        if p.stem == name or not both:
            continue
        fast = [c for c in both if r[c][0] < b[c][0]]
        slow = [c for c in both if r[c][0] > b[c][0]]
        best = min(r.values(), key=lambda x: (x[0], -x[1]))
        rows.append((sum(r[c][0] - b[c][0] for c in both) / len(both), p.stem, len(fast), len(slow), len(both), best, fast))
    for d, s, f, w, n, best, fast in sorted(rows):
        print(f"{d:+.2f} gen  {s:36} {f:2} faster {w:2} slower of {n:2}, best gen {best[0]} vp {best[1]}  {', '.join(fast)}")
