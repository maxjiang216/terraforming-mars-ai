"""Summary of train/card_trials.sh: per card and generation, corporations that
finish faster or slower than the unforced search."""
import re
from pathlib import Path

def read(path):
    out = {}
    for line in path.read_text().splitlines():
        m = re.match(r"(.+?)\s+gen\s+(\d+)\s+vp\s+(\d+)", line)
        if m:
            out[m[1]] = (int(m[2]), int(m[3]))
    return out

root = Path("runs/cards")
base = read(root / "base.txt")
print("base:", ", ".join(f"{c} {g}" for c, (g, _) in sorted(base.items())))
rows = []
for path in root.glob("*.[123].txt"):
    card, gen, _ = path.name.rsplit(".", 2)
    got = read(path)
    both = [c for c in base if c in got]
    if not both:
        continue
    faster = [c for c in both if got[c][0] < base[c][0]]
    slower = [c for c in both if got[c][0] > base[c][0]]
    change = sum(got[c][0] - base[c][0] for c in both) / len(both)
    rows.append((change, card, gen, len(both), faster, len(slower), min(g for g, _ in got.values())))
for change, card, gen, n, faster, slower, best in sorted(rows):
    print(f"{change:+.2f} gen  {card:26} in gen {gen}: {len(faster):2} faster {slower:2} slower of {n:2}, best {best}  {', '.join(faster)}")
