#!/usr/bin/env python3
"""Writes viewer/data.js: traced lines, audit verdicts, map and card texts.

Usage: make viewer, then open viewer/index.html.
"""
import glob
import json
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import check_line as check

ROOT = Path(__file__).parent.parent
ACTIONS = set()  # cards with an action, from the engine
KINDS = ("ocean", "greenery", "city", "special")


def trace(path):
    out = subprocess.run([ROOT / "build/trace", path], capture_output=True, text=True, check=True).stdout
    return [json.loads(l) for l in out.splitlines()]


def pack(path):
    records = trace(path)
    head, start, *steps = records
    _, error = check.audit(records)
    unknown = error and "not covered" in error
    row = lambda s, tiles: [s["move"], s["gen"], s["stock"], s["prod"], s["temp"], s["oxygen"],
                            s["oceans"], s["tr"], s["hand"], tiles]
    tiles = [[k, i] for k in ("neutral_city", "neutral_greenery") + KINDS for i in start[k]]
    # Tags and resources on cards, written only where they change.
    extra = lambda s, b: [0 if b and s[k] == b[k] else s[k] for k in ("tags", "counter")]
    out, before = [row(start, tiles) + extra(start, None)], start
    for s in steps:
        more = extra(s, before)
        out.append(row(s, [[k, i] for k in KINDS for i in s[k] if i not in before[k]]) + (more if any(m != 0 for m in more) else []))
        before = s
    ACTIONS.update(head.get("actions", []))
    return dict(corp=head["corp"], cardless=head["cardless"], costs=head["neutral_costs"], setup=head.get("setup"),
                gen=steps[-1]["gen"] - 1, vp=steps[-1]["vp"], file=str(Path(path).relative_to(ROOT)),
                audit="ok" if not error else "unknown" if unknown else "failed",
                note=error or "", steps=out)


def cards():
    found = {}
    for line in (ROOT / "cards/cards.md").read_text().splitlines():
        cells = [c.strip() for c in re.split(r"(?<!\\)\|", line)]
        if len(cells) > 8 and cells[4] in ("EVENT", "AUTOMATED", "ACTIVE") and cells[3].isdigit():
            found[cells[2]] = dict(cost=int(cells[3]), type=cells[4].lower(), tags=cells[5].lower(), text=cells[8])
    return found


def main():
    pool = ThreadPoolExecutor(8)
    # Per corporation, with and without cards: its best game (generation, then VP,
    # then M€ left after the last production) that still replays (games
    # from before an engine fix may not) and passes the audit.
    found = {}
    for pattern in ("cardless/*", "cardless/deadline/*", "beam_*", "alpha_*"):
        for p in glob.glob(str(ROOT / f"lines/{pattern}.txt")):
            text = Path(p).read_text()
            # Two formats: "0: CrediCor" with the result further down, or all on line 1.
            end = re.search(r"generation (\d+), VP (\d+)", text)
            if end:
                corp = text.split("\n")[0].split(": ")[1]
            else:
                end = re.match(r" *\d+ .+? +gen +(\d+) +vp +(\d+)", text)
                corp = end and re.match(r" *\d+ (.+?) +gen ", text)[1]
            if end:
                found.setdefault((corp, pattern.startswith("cardless")), []).append((int(end[1]), -int(end[2]), p))
            else:
                print("no result line:", p)
    def best(games):
        top = None
        for gen, vp, p in sorted(games):
            if top and (gen, -vp) != (top["gen"], top["vp"]):
                break
            polished = ROOT / "lines/polished" / Path(p).name
            for q in [str(polished)] * ("cardless" not in p and polished.exists()) + [p]:
                try:
                    line = pack(q)
                except (subprocess.CalledProcessError, ValueError):
                    continue
                if line["audit"] == "ok" and line["gen"] == gen:
                    if not top or (line["vp"], line["steps"][-1][2][0]) > (top["vp"], top["steps"][-1][2][0]):
                        top = line
                    break
        return top
    lines = [l for l in pool.map(best, found.values()) if l]
    lines.sort(key=lambda l: (l["cardless"], l["gen"], -l["vp"], l["corp"]))
    used = {s[0][1:-1].removesuffix(" (b)").split(": ")[0] for l in lines for s in l["steps"] if s[0].startswith("[")}
    used |= {s[0][4:-1].removesuffix(" (b)") for l in lines for s in l["steps"] if s[0].startswith("use[")}
    texts = cards()
    assert used <= texts.keys(), used - texts.keys()
    for name in ACTIONS & set(texts):
        texts[name]["action"] = 1
    data = dict(lines=lines, cards={k: texts[k] for k in sorted(used)}, map=check.SPACES, coord=check.COORD)
    (ROOT / "viewer/data.js").write_text("const DATA = " + json.dumps(data, ensure_ascii=False, separators=(",", ":"))
                                         .replace("]]],[", "]]],\n[").replace("<", "\\u003c") + ";\n")
    for l in lines:
        at = max((s for s in l["steps"] if s[1] <= 14), key=lambda s: l["steps"].index(s))
        print(f"{'cardless' if l['cardless'] else 'cards':8} gen {l['gen']:2} {l['audit']:7} {l['corp']:32}"
              f" at end of gen 14: {-30 + 2 * at[4]}C O2 {at[5]} oceans {at[6]}  {l['note']}")


main()
