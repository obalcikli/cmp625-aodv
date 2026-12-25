#!/usr/bin/env python3
"""Analysis of the V-AODV v2 experiments, fixed before the main results were opened.

  python3 scripts/analyze_v2.py results/main --runs 11-40 [--speed results/speed_v2]
  python3 scripts/analyze_v2.py results/v2_check_code --runs 1-10 --partial --blind 1   # test

Plan: results/MUTABAKAT.md. Writes analysis.md, primary.csv, secondary.csv (and speed.csv) to
<results dir>/analysis/ (analysis_blind/ with --blind).

Primary family (8 two-sided paired t-tests, Holm): V - C at alpha = 4, speed 10-30 m/s
  NRL  per mobility model and number of nodes (6)
  PDR  per mobility model, each run averaged over the numbers of nodes (2)
Everything else is secondary: 95 % CI and unadjusted p, no claims of significance.

Route lifetime: routes that already existed when the flow started are left out (their age is
unknown). break = event, change of next hop = competing event; end of traffic, expiry and removal
= censoring. One value per run, up to TAU seconds:
  routeRmst   restricted mean time a route is kept (neither broken nor changed), Kaplan-Meier
  breakCif    probability that a route has broken by TAU, Aalen-Johansen
"""
import argparse
import glob
import os
import sys
from pathlib import Path

try:
    import numpy as np
    import pandas as pd
    from scipy import stats
except (ImportError, ValueError):
    # A numpy in ~/.local can be incompatible with the system pandas: retry without ~/.local
    if sys.flags.no_user_site:
        raise
    os.execv(sys.executable, [sys.executable, "-s"] + sys.argv)

TAU = 10.0           # [s], see choose_tau()
ALPHA_PRIMARY = 4
EQUIVALENCE = 5.0    # [%] margin for NRL
LEVEL = 0.05
MAIN_SPEED = "10-30"
NODES = [20, 30, 50]
MOBILITIES = ["gm", "rwp"]

METRICS = {  # column: (label, decimals)
    "nrl": ("NRL", 3),
    "pdr": ("PDR [%]", 2),
    "delayMs": ("Gecikme [ms]", 2),
    "rerr": ("RERR", 1),
    "rreq": ("RREQ", 1),
    "avgHops": ("Hop", 3),
    "discoveries": ("Rota keşfi", 1),
    "latePct": ("Geç RREP [%]", 2),
    "routeRmst": ("Rota ömrü, RMST [s]", 2),
    "breakCif": ("Kopma olasılığı", 3),
    "delayMeanMs": ("Hız gecikmesi [ms]", 3),
}
CELL = ["mobility", "speed", "nNodes"]
RUN_ID = ["nNodes", "mobility", "minSpeed", "maxSpeed", "destOnly", "alpha", "randomControl", "run"]


# ---------------- statistics ----------------

def lifetime_summary(time, event, tau):
    """Return (all-cause RMST, cumulative incidence of event 1 at tau, number at risk at tau).

    event: 0 = censored, 1 = broken, 2 = changed. Censored observations count as at risk for
    events at the same time (usual convention).
    """
    time = np.asarray(time, float)
    event = np.asarray(event)
    surv, rmst, cif, last = 1.0, 0.0, 0.0, 0.0
    for t in np.unique(time[(event > 0) & (time <= tau)]):
        at_risk = (time >= t).sum()
        broken = ((time == t) & (event == 1)).sum()
        ended = ((time == t) & (event > 0)).sum()
        rmst += surv * (t - last)
        cif += surv * broken / at_risk
        surv *= 1 - ended / at_risk
        last = t
    return rmst + surv * (tau - last), cif, int((time >= tau).sum())


def holm(p):
    """Holm-adjusted p-values in the original order."""
    p = np.asarray(p, float)
    order = np.argsort(p)
    adjusted = np.empty(len(p))
    running = 0.0
    for rank, i in enumerate(order):
        running = max(running, min(1.0, p[i] * (len(p) - rank)))
        adjusted[i] = running
    return adjusted


def paired(x, y):
    """Compare two Series indexed by run: mean of x - y, 95 % CI, t-test, Wilcoxon."""
    if not x.index.equals(y.index) or x.index.has_duplicates:
        sys.exit("Runs of a paired comparison do not match")
    d = (x - y).to_numpy(float)
    if np.isnan(d).any():
        sys.exit("Missing values in a paired comparison")
    out = {"n": len(d), "meanX": x.mean(), "meanY": y.mean(), "diff": d.mean()}
    if np.ptp(d) == 0:  # e.g. a metric that is constant
        out.update(low=d.mean(), high=d.mean(), p=1.0 if d[0] == 0 else 0.0, pWilcoxon=np.nan)
    else:
        half = stats.t.ppf(0.975, len(d) - 1) * d.std(ddof=1) / len(d) ** 0.5
        out.update(low=d.mean() - half, high=d.mean() + half,
                   p=stats.ttest_1samp(d, 0).pvalue, pWilcoxon=stats.wilcoxon(d).pvalue)
    base = abs(y.mean())  # percentages relative to the mean of the reference
    for k in ("diff", "low", "high"):
        out[k + "Pct"] = 100 * out[k] / base if base else np.nan
    return out


# ---------------- data ----------------

def add_mode(df):
    df["mode"] = np.select([df.alpha.eq(0) & df.destOnly.eq(0), df.alpha.eq(0) & df.destOnly.eq(1),
                            df.randomControl.eq(1) & df.destOnly.eq(1),
                            df.randomControl.eq(0) & df.destOnly.eq(1)], list("ABCV"), "?")
    if (df["mode"] == "?").any():
        sys.exit("Unknown combination of destOnly, alpha and randomControl")
    return df


def load(directory, runs):
    """Results with one row per run, including the route lifetime summaries."""
    directory = Path(directory)
    df = add_mode(pd.read_csv(directory / "results.csv"))
    df = df[df.run.between(*runs)]
    if df.empty:
        sys.exit(f"{directory}: no runs {runs[0]}-{runs[1]}")
    if df.duplicated(RUN_ID).any():
        sys.exit(f"{directory}: duplicate runs")
    for column, value in [("maxDelayMs", 50), ("vMax", 30), ("simTime", 200), ("traces", 1)]:
        if not (df[column] == value).all():
            sys.exit(f"{directory}: {column} is not {value} in every run")
    same = df.groupby(["nNodes", "mobility", "minSpeed", "maxSpeed", "run"]).flowPairs.nunique()
    if (same != 1).any():
        sys.exit(f"{directory}: modes with different traffic pairs")

    files = glob.glob(str(directory / "raw" / "*.routes"))
    routes = pd.concat((pd.read_csv(f) for f in files), ignore_index=True)
    routes = routes[(routes.leftTruncated == 0)].copy()
    unknown = set(routes.reason) - {"broken", "changed", "expired", "removed", "end"}
    if unknown:
        sys.exit(f"Unknown route end: {unknown}")
    routes["event"] = routes.reason.map({"broken": 1, "changed": 2}).fillna(0).astype(int)
    routes["life"] = routes.end - routes.start
    life = {k: lifetime_summary(g.life, g.event, TAU) for k, g in routes.groupby(RUN_ID)}
    life = pd.DataFrame.from_dict(life, orient="index",
                                  columns=["routeRmst", "breakCif", "atRiskTau"])
    life.index = pd.MultiIndex.from_tuples(life.index, names=RUN_ID)
    df = df.merge(life.reset_index(), on=RUN_ID, how="left", validate="one_to_one")
    if df.routeRmst.isna().any():
        sys.exit(f"{directory}: runs without route records")
    df["latePct"] = 100 * df.lateRrep / df.rrepAtOrigin
    df["speed"] = df.minSpeed.astype(str) + "-" + df.maxSpeed.astype(str)
    return df


def check_complete(df, runs, configs, what):
    """configs: list of (mode, alpha, mobility, speed, nNodes) that must have every run."""
    have = set(zip(df["mode"], df.alpha, df.mobility, df.speed, df.nNodes, df.run))
    want = {c + (r,) for c in configs for r in range(runs[0], runs[1] + 1)}
    if want - have:
        sys.exit(f"{what}: {len(want - have)} of {len(want)} runs missing, e.g. "
                 f"{sorted(want - have)[0]}")
    if have - want:
        sys.exit(f"{what}: unexpected runs, e.g. {sorted(have - want)[0]}")


def blind(df, seed):
    """Swap the labels C and V in random runs, to test the script without seeing V - C."""
    rng = np.random.default_rng(seed)
    swap = {r for r in sorted(df.run.unique()) if rng.random() < 0.5}
    flip = df.run.isin(swap) & df["mode"].isin(["C", "V"])
    df.loc[flip, "mode"] = df.loc[flip, "mode"].map({"C": "V", "V": "C"})
    return df


def series(df, mode, alpha, metric, mobility, nodes, speed=MAIN_SPEED):
    """Metric by run; for a list of node counts, the mean over them."""
    alpha = 0 if mode in "AB" else alpha
    s = df[(df["mode"] == mode) & (df.alpha == alpha) & (df.mobility == mobility)
           & (df.speed == speed) & df.nNodes.isin(nodes)]
    table = s.pivot(index="run", columns="nNodes", values=metric)
    if list(table.columns) != sorted(nodes) or table.isna().any().any():
        sys.exit(f"Incomplete data: {mode} alpha={alpha} {mobility} {speed} {nodes}")
    return table.mean(axis=1)


# ---------------- analysis ----------------

def verdict(row):
    significant = row["pHolm"] < LEVEL
    if row["metric"] == "nrl":
        inside = max(abs(row["lowPct"]), abs(row["highPct"])) < EQUIVALENCE
        if significant:
            text = "V daha iyi" if row["diff"] < 0 else "V daha kötü"
            return text + (" (anlamlı ama küçük)" if inside else "")
        return "pratikte eşdeğer" if inside else "belirsiz"
    if significant:
        return "V daha iyi" if row["diff"] > 0 else "V daha kötü"
    return "saptanabilir etki yok"


def primary(df):
    rows = []
    for mob in MOBILITIES:
        for n in NODES:
            rows.append(dict(metric="nrl", mobility=mob, nNodes=str(n),
                             **paired(series(df, "V", ALPHA_PRIMARY, "nrl", mob, [n]),
                                      series(df, "C", ALPHA_PRIMARY, "nrl", mob, [n]))))
    for mob in MOBILITIES:
        rows.append(dict(metric="pdr", mobility=mob, nNodes="ort.",
                         **paired(series(df, "V", ALPHA_PRIMARY, "pdr", mob, NODES),
                                  series(df, "C", ALPHA_PRIMARY, "pdr", mob, NODES))))
    out = pd.DataFrame(rows)
    out["pHolm"] = holm(out.p)
    out["result"] = out.apply(verdict, axis=1)
    return out


def secondary(df, alphas):
    comparisons = [("V", "C", a) for a in alphas] + [("C", "B", a) for a in alphas] \
        + [("V", "B", a) for a in alphas] + [("B", "A", 0)] + [("V", "A", a) for a in alphas]
    have_a = set(df[df["mode"] == "A"].mobility)
    rows = []
    for x, y, a in comparisons:
        for mob in MOBILITIES:
            if y == "A" and mob not in have_a:
                continue
            for metric in METRICS:
                if metric == "delayMeanMs" and y != "C":
                    continue  # no velocity delay in A and B
                for nodes in [[n] for n in NODES] + [NODES]:
                    rows.append(dict(comparison=f"{x}-{y}", alpha=a, mobility=mob, metric=metric,
                                     nNodes="ort." if len(nodes) > 1 else str(nodes[0]),
                                     **paired(series(df, x, a, metric, mob, nodes),
                                              series(df, y, a, metric, mob, nodes))))
    return pd.DataFrame(rows)


def dose(df, alphas):
    """Does V - C grow from the smaller to the larger alpha?"""
    if len(alphas) != 2:
        return pd.DataFrame()
    low, high = sorted(alphas)
    rows = []
    for mob in MOBILITIES:
        for metric in ("nrl", "pdr"):
            effect = [series(df, "V", a, metric, mob, NODES) - series(df, "C", a, metric, mob, NODES)
                      for a in (low, high)]
            rows.append(dict(metric=metric, mobility=mob, **paired(effect[1], effect[0])))
    return pd.DataFrame(rows)


def speed_analysis(main, extra):
    rows = []
    for speed, df in [("10-10", extra), ("10-20", extra), (MAIN_SPEED, main)]:
        for metric in ("nrl", "pdr", "rerr", "delayMs", "routeRmst"):
            for nodes in [[n] for n in NODES] + [NODES]:
                rows.append(dict(speed=speed, metric=metric,
                                 nNodes="ort." if len(nodes) > 1 else str(nodes[0]),
                                 **paired(series(df, "V", ALPHA_PRIMARY, metric, "gm", nodes, speed),
                                          series(df, "C", ALPHA_PRIMARY, metric, "gm", nodes, speed))))
    return pd.DataFrame(rows)


# ---------------- report ----------------

def fmt_p(p):
    return "<0,001" if p < 0.001 else f"{p:.3f}".replace(".", ",")


def fmt(value, digits, sign=False):
    return f"{value:{'+' if sign else ''}.{digits}f}".replace(".", ",")


def table(rows, header):
    lines = ["| " + " | ".join(header) + " |", "|" + "---|" * len(header)]
    return "\n".join(lines + ["| " + " | ".join(map(str, r)) + " |" for r in rows]) + "\n"


def effect_cells(r, digits):
    return [fmt(r.meanX, digits), fmt(r.meanY, digits), fmt(r["diff"], digits, True),
            f"[{fmt(r.low, digits, True)}; {fmt(r.high, digits, True)}]", fmt(r.diffPct, 1, True)]


def report(args, df, prim, sec, dos, spd):
    out = ["# V-AODV v2 analizi\n"]
    if args.blind is not None:
        out.append("**DENEME: C ve V etiketleri rastgele karıştırıldı. V - C, V - B ve C - B "
                   "sonuçları anlamsızdır.**\n")
    out.append(f"Veri: `{args.directory}`, run {args.runs[0]}-{args.runs[1]}. Analiz: "
               "`scripts/analyze_v2.py`, plan: `MUTABAKAT.md`.\n")
    out.append("## Birincil sonuç: V - C, α=4\n")
    out.append("Eşleştirilmiş iki yönlü t-testi; 8 teste Holm düzeltmesi. Güven aralıkları %95, "
               "düzeltmesizdir. PDR, her run için düğüm sayılarının ortalamasıdır.\n")
    out.append(table([[METRICS[r.metric][0], r.mobility, r.nNodes]
                      + effect_cells(r, METRICS[r.metric][1])
                      + [f"[{fmt(r.lowPct, 1, True)}; {fmt(r.highPct, 1, True)}]", fmt_p(r.p),
                         fmt_p(r.pHolm), fmt_p(r.pWilcoxon), r.result]
                      for _, r in prim.iterrows()],
                     ["Metrik", "Hareket", "Düğüm", "V", "C", "V-C", "%95 GA", "%", "% GA", "p",
                      "p (Holm)", "p (Wilcoxon)", "Sonuç"]))
    out.append(f"NRL için eşdeğerlik sınırı ±%{EQUIVALENCE:g}. Yüzdeler C'nin ortalamasına göredir.\n")
    if not dos.empty:
        out.append("## İkincil: V - C farkı α=2'den α=4'e değişiyor mu?\n")
        out.append(table([[METRICS[r.metric][0], r.mobility] + effect_cells(r, 3)[:4] + [fmt_p(r.p)]
                          for _, r in dos.iterrows()],
                         ["Metrik", "Hareket", "V-C, α=4", "V-C, α=2", "Fark", "%95 GA", "p"]))
    if spd is not None:
        out.append("## İkincil: hız (Gauss-Markov, V - C, α=4, vMax=30)\n")
        out.append("Hızla birlikte hem ortalama hız hem hız çeşitliliği değişir.\n")
        out.append(table([[METRICS[r.metric][0], r.speed, r.nNodes]
                          + effect_cells(r, METRICS[r.metric][1]) + [fmt_p(r.p)]
                          for _, r in spd.iterrows()],
                         ["Metrik", "Hız [m/s]", "Düğüm", "V", "C", "V-C", "%95 GA", "%", "p"]))
    out.append("## İkincil karşılaştırmalar\n")
    out.append("p değerleri düzeltilmemiştir; anlamlılık iddiası için kullanılmaz. A: AODV, "
               "B: AODV + D bayrağı, C: B + rastgele kontrol, V: B + hız cezası. Yüzdeler ikinci "
               f"moda göredir. Rota ömrü τ={TAU:g} s ile sınırlıdır.\n")
    for (comparison, a, mob), g in sec.groupby(["comparison", "alpha", "mobility"], sort=False):
        x, y = comparison.split("-")
        out.append(f"### {x} - {y}" + (f", α={a}" if a else "") + f", {mob}\n")
        out.append(table([[METRICS[r.metric][0], r.nNodes] + effect_cells(r, METRICS[r.metric][1])
                          + [fmt_p(r.p)] for _, r in g.iterrows()],
                         ["Metrik", "Düğüm", x, y, "Fark", "%95 GA", "%", "p"]))
    low = df[df.atRiskTau < 5]
    out.append("## Kontroller\n")
    out.append(f"- Koşu: {len(df)}. τ anında 5'ten az rota kalan koşu: {len(low)}.\n")
    return "\n".join(out)


def choose_tau(directory, runs):
    """Largest multiple of 5 s with at least 5 routes at risk in every run (no mode is shown)."""
    routes = pd.concat(pd.read_csv(f) for f in glob.glob(str(Path(directory) / "raw" / "*.routes")))
    routes = routes[routes.run.between(*runs) & (routes.leftTruncated == 0)]
    life = (routes.end - routes.start).groupby([routes[c] for c in RUN_ID])
    for tau in range(5, 65, 5):
        n = life.apply(lambda x, t=tau: (x >= t).sum())
        print(f"tau={tau:>2} s: at risk min={n.min()} 5th percentile={n.quantile(.05):.0f} "
              f"median={n.median():.0f}; runs with < 5: {(n < 5).sum()} of {len(n)}")


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("directory")
    p.add_argument("--runs", required=True, type=lambda s: tuple(int(v) for v in s.split("-")))
    p.add_argument("--speed", help="directory of the speed experiment")
    p.add_argument("--partial", action="store_true",
                   help="accept the reduced design of the acceptance test (alpha=4, A only gm)")
    p.add_argument("--blind", type=int, metavar="SEED", help="randomly swap C and V within runs")
    p.add_argument("--choose-tau", action="store_true", help="only print the routes at risk")
    args = p.parse_args()
    if len(args.runs) != 2:
        p.error("--runs FIRST-LAST")
    if args.choose_tau:
        choose_tau(args.directory, args.runs)
        return

    df = load(args.directory, args.runs)
    alphas = [ALPHA_PRIMARY] if args.partial else [2, ALPHA_PRIMARY]
    configs = [(m, a, mob, MAIN_SPEED, n) for n in NODES for mob in MOBILITIES
               for m, a in [("A", 0), ("B", 0)] + [(m, a) for m in "CV" for a in alphas]
               if not (args.partial and m == "A" and mob == "rwp")]
    check_complete(df, args.runs, configs, args.directory)
    extra = None
    if args.speed:
        extra = load(args.speed, args.runs)
        check_complete(extra, args.runs,
                       [(m, a, "gm", s, n) for n in NODES for s in ("10-10", "10-20")
                        for m, a in (("B", 0), ("C", ALPHA_PRIMARY), ("V", ALPHA_PRIMARY))],
                       args.speed)
    if args.blind is not None:
        df = blind(df, args.blind)
        extra = blind(extra, args.blind) if extra is not None else None

    prim, sec, dos = primary(df), secondary(df, alphas), dose(df, alphas)
    spd = speed_analysis(df, extra) if extra is not None else None
    out = Path(args.directory) / ("analysis" if args.blind is None else "analysis_blind")
    out.mkdir(exist_ok=True)
    prim.to_csv(out / "primary.csv", index=False)
    sec.to_csv(out / "secondary.csv", index=False)
    if spd is not None:
        spd.to_csv(out / "speed.csv", index=False)
    (out / "analysis.md").write_text(report(args, df, prim, sec, dos, spd), encoding="utf-8")
    print(f"{len(df)} runs analyzed -> {out / 'analysis.md'}")


if __name__ == "__main__":
    main()
