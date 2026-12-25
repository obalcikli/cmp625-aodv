#!/usr/bin/env python3
"""Acceptance checks of V-AODV v2 (results/V2_ARAYUZ.md, section 4). Standard library only.

  python3 scripts/check_v2.py results/v2_check_code/results.csv
      A and B against the old alpha=0 results (all 27 old columns, compared as text)
  python3 scripts/check_v2.py results/v2_check_code/results.csv results/v2_check_cowork/results.csv
      additionally all runs of the two implementations against each other

Exit status 0 only if everything expected is present and identical.
"""
import csv
import sys
from pathlib import Path

RESULTS = Path(__file__).resolve().parent.parent / "results"
KEY = ["nNodes", "mobility", "minSpeed", "maxSpeed", "destOnly", "alpha", "randomControl", "run"]
MUST = ["txPackets", "rxPackets", "rreq", "rrep", "rerr", "delayMs"]
ALSO = ["avgHops", "rreqAttempts", "discoveries", "lateRrep", "delayCount", "delayMeanMs", "delaySdMs"]


def load(path):
    rows = {}
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            row.setdefault("randomControl", "0")  # v1 files
            key = tuple(row[k] for k in KEY)
            if key in rows:
                sys.exit(f"{path}: duplicate run {key}")
            rows[key] = row
    return rows


def mode(key):
    k = dict(zip(KEY, key))
    if k["alpha"] == "0":
        return "A" if k["destOnly"] == "0" else "B"
    return "C" if k["randomControl"] == "1" else "V"


def compare(name, new, ref, keys, columns):
    """Print the number of runs in which each column is identical; return True if all are."""
    missing = [k for k in keys if k not in ref]
    both = [k for k in keys if k in ref]
    bad = {}
    for k in both:
        for c in columns:
            if new[k].get(c) != ref[k].get(c):
                bad.setdefault(c, []).append(k)
    same = len(both) - len({k for ks in bad.values() for k in ks})
    print(f"{name}: {same}/{len(keys)} runs identical in {len(columns)} columns"
          + (f"; {len(missing)} without reference" if missing else ""))
    for c, ks in bad.items():
        k = ks[0]
        print(f"   {c}: {len(ks)} differ, e.g. {k}: {new[k].get(c)} / {ref[k].get(c)}")
    return bool(keys) and not missing and not bad


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    new = load(sys.argv[1])
    print(f"{sys.argv[1]}: {len(new)} runs")
    ok = len(new) == 210

    old_columns = None
    for m, mob, tag in [("A", "gm", "standard"), ("B", "gm", "destonly"), ("B", "rwp", "rwp")]:
        old = load(RESULTS / tag / "results.csv")
        old_columns = [c for c in next(iter(old.values())) if c != "randomControl"]
        keys = [k for k in new if mode(k) == m and k[1] == mob]
        ok &= compare(f"{m} {mob} vs old {tag}", new, old, keys, old_columns)

    if len(sys.argv) == 3:
        other = load(sys.argv[2])
        print(f"{sys.argv[2]}: {len(other)} runs")
        ok &= new.keys() == other.keys()
        for m in "ABCV":
            keys = [k for k in new if mode(k) == m]
            ok &= compare(f"{m} required columns", new, other, keys, MUST)
            compare(f"{m} new measurements (information)", new, other, keys, ALSO)
    print("PASS" if ok else "FAIL")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
