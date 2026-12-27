"""Summary of train/sci.sh against the unforced base of the same width."""
from pathlib import Path
import re
import sys
read = lambda p: {m[1]: (int(m[2]), int(m[3])) for m in re.finditer(r"(?m)^(.+?)\s+gen\s+(\d+)\s+vp\s+(\d+)", p.read_text())}
root = Path(sys.argv[1] if len(sys.argv) > 1 else "runs/sci")
base = read(root / "base.txt")
print("base:", ", ".join(f"{c} {g}" for c, (g, _) in sorted(base.items())))
for p in sorted(root.glob("w[0-9]*_*.txt")):
    r = read(p)
    both = [c for c in base if c in r]
    if not both:
        print(f"{p.stem}: no corporation finished"); continue
    fast = [f"{c} {r[c][0]}" for c in both if r[c][0] < base[c][0]]
    slow = sum(r[c][0] > base[c][0] for c in both)
    print(f"{sum(r[c][0] - base[c][0] for c in both) / len(both):+.2f} gen  {p.stem[6:]:16} {len(fast):2} faster {slow:2} slower of {len(both):2} finished  {', '.join(fast)}")
