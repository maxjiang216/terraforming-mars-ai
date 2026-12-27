"""Grows a package of cards: adds the one card that complements it best, repeats.

Usage: grow.py <name> <corporations, e.g. 0,4,11 or all> <plan of the package>
A candidate is only favoured (--like), so the search decides when to play it, or
not to. Runs are compared on generation, then on the steps missing when the last
generation began, averaged over two policy strengths against noise. A card counts
only if at least half of the games play it: otherwise its gain is chance. The final package is checked at width 4000.
"""
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

name, corps, plan = sys.argv[1:4]
count = 12 if corps == "all" else corps.count(",") + 1
CANDIDATES = """Advanced Alloys;Earth Catapult;Optimal Aerobraking;Media Group;Earth Office;Space Station;Business Network
Titanium Mine;Fuel Factory;Mining Rights;Robotic Workforce;Media Archives;Viral Enhancers;Hackers;Anti-Gravity Technology
AI Central;Quantum Extractor;Mass Converter;Olympus Conference;Research;Lagrange Observatory;Cartel;Sponsors
Acquired Company;Arctic Algae;Research Outpost;Carbonate Processing;Electro Catapult;Standard Technology""".replace("\n", ";").split(";")

def run(likes, width=1000, tag="", threads=count):
    """Results for both policy strengths, keyed by (corporation, strength)."""
    return {(c, l): x for l in (3, 10) for c, x in search(likes, width, tag, threads, l).items()}

def search(likes, width, tag, threads, strength):
    cmd = ["./build/az_combo", "beam", "--width", str(width), "--weights", "data/w40.bin", "--rank", "policy", "--lambda", str(strength),
           "--late-prior", "0.01", "--threads", str(threads), "--plan", plan, "--tag", f"_grow_{name}{tag}"]
    if corps != "all":
        cmd += ["--corps", corps]
    if likes:
        cmd += ["--like", ",".join(f"{c}:25" for c in likes)]
    out = subprocess.run(cmd, capture_output=True, text=True).stdout
    return {m[1]: (int(m[2]), int(m[3]), int(m[4]), m[0].split("lines/")[1].split()[0])
            for m in re.finditer(r"(?m)^(.+?)\s+gen\s+(\d+)\s+vp\s+(\d+).*left (\d+)$", out)}

def value(r):  # lower is better; a corporation without a game counts as generation 12
    return (sum(g + left / 42 for g, _, left, _ in r.values()) + 12 * (2 * count - len(r))) / (2 * count)

def show(r):  # best generation per corporation
    best = {}
    for (c, _), (g, _, left, _) in r.items():
        best[c] = min(best.get(c, (99, 0)), (g, left))
    return ", ".join(f"{c.split()[0]} {g}/{left}" for c, (g, left) in sorted(best.items()))

def plays(card, r):
    return sum(f"[{card}" in open(f"lines/{x[3]}").read().replace("use[", "(") for x in r.values())
likes, best = [], run([], tag="_0")
print(f"package {plan}\n  alone {value(best):.3f}  {show(best)}", flush=True)
for depth in range(1, 3):
    todo = [c for c in CANDIDATES if c not in likes and c + ":" not in plan]
    with ThreadPoolExecutor(max(1, 12 // count)) as pool:
        results = list(pool.map(lambda c: run(likes + [c], tag=f"_{depth}_" + c.replace(" ", "")), todo))
    ranked = sorted(zip(map(value, results), todo, results), key=lambda x: x[0])
    print(f"adding card {depth} to [{', '.join(likes)}]:")
    for v, c, r in ranked[:8]:
        used = plays(c, r)
        print(f"  {v - value(best):+.3f}  {c:26} played by {used:2} of {len(r):2}  {show(r)}")
    print(f"  worst: {ranked[-1][1]} {ranked[-1][0] - value(best):+.3f}", flush=True)
    real = [x for x in ranked if x[0] < value(best) and 2 * plays(x[1], x[2]) >= len(x[2])]
    if not real:
        break
    likes, best = likes + [real[0][1]], real[0][2]
alone, grown = run([], 4000, "_wide0", 12), run(likes, 4000, "_wide1", 12)
print(f"width 4000: package alone {value(alone):.3f}  {show(alone)}\n            with {', '.join(likes) or 'nothing'} {value(grown):.3f}  {show(grown)}")
