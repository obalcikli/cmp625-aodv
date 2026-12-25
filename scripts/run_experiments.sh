#!/usr/bin/env bash
# Runs the V-AODV v2 comparison in parallel (plan: results/MUTABAKAT.md).
#
#   QUICK=1 bash scripts/run_experiments.sh                    # short sanity run
#   ALPHAS="2 4" FIRST_RUN=11 RUNS=30 TAG=main bash scripts/run_experiments.sh   # main experiment
#
# Modes:  A = AODV                 (destOnly=0, alpha=0)
#         B = AODV + D flag        (destOnly=1, alpha=0)
#         C = B + random control   (destOnly=1, alpha from ALPHAS, randomControl=1)
#         V = B + velocity penalty (destOnly=1, alpha from ALPHAS)
#
# Environment variables (defaults in parentheses):
#   MODES ("A B C V"), MOBILITIES ("gm rwp")  every combination is run, unless
#   CASES                 lists the mode:mobility pairs, e.g. "A:gm B:gm B:rwp"
#   NODES ("20 30 50"), SPEEDS ("10-30"; min-max pairs), ALPHAS ("4"; modes C and V only)
#   FIRST_RUN (1), RUNS (10)                  runs FIRST_RUN .. FIRST_RUN+RUNS-1
#   VMAX (30)             V_max for normalization; "speed" = maximum speed of each pair (as v1)
#   MAXDELAY (50) [ms], SIMTIME (200) [s], EXTRA_ARGS, JOBS (number of cores),
#   JOB_TIMEOUT (3600) [s], TAG (date and time)
#
# Output: results/<TAG>/results.csv (one row per simulation) and raw/ with the per-run files:
#   .csv result, .log screen output, .routes lifetime of source routes, .delays delay histogram
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -z "${NS3_DIR:-}" ]; then
    if [ -f "$PROJECT_DIR/.ns3dir" ]; then NS3_DIR="$(cat "$PROJECT_DIR/.ns3dir")"; else NS3_DIR="$PROJECT_DIR/ns-3.49"; fi
fi

if [ "${QUICK:-0}" = "1" ]; then
    NODES="${NODES:-20}"; MOBILITIES="${MOBILITIES:-gm}"; RUNS="${RUNS:-2}"; SIMTIME="${SIMTIME:-60}"
fi
MODES="${MODES:-A B C V}"
MOBILITIES="${MOBILITIES:-gm rwp}"
NODES="${NODES:-20 30 50}"
SPEEDS="${SPEEDS:-10-30}"
ALPHAS="${ALPHAS:-4}"
FIRST_RUN="${FIRST_RUN:-1}"
RUNS="${RUNS:-10}"
VMAX="${VMAX:-30}"
MAXDELAY="${MAXDELAY:-50}"
SIMTIME="${SIMTIME:-200}"
EXTRA_ARGS="${EXTRA_ARGS:-}"
JOBS="${JOBS:-$(nproc)}"
JOB_TIMEOUT="${JOB_TIMEOUT:-3600}"   # a run exceeding it is killed and reported
TAG="${TAG:-$(date +%Y%m%d-%H%M%S)}"
if [ -z "${CASES:-}" ]; then
    CASES=""
    for mob in $MOBILITIES; do for m in $MODES; do CASES="$CASES $m:$mob"; done; done
fi

BIN="$(find "$NS3_DIR/build/scratch" -type f -name '*fanet-vaodv*' -perm -u+x 2>/dev/null | head -1)"
if [ -z "$BIN" ]; then
    echo "fanet-vaodv binary not found under $NS3_DIR/build. Run setup_wsl.sh first." >&2
    exit 1
fi
if ! cmp -s "$PROJECT_DIR/scenario/fanet-vaodv.cc" "$NS3_DIR/scratch/fanet-vaodv/fanet-vaodv.cc"; then
    echo "scenario/fanet-vaodv.cc differs from the copy built in $NS3_DIR. Run setup_wsl.sh first." >&2
    exit 1
fi

OUT="$PROJECT_DIR/results/$TAG"
if [ -d "$OUT/raw" ] && [ -n "$(ls -A "$OUT/raw")" ]; then
    echo "$OUT already contains results; choose another TAG." >&2
    exit 1
fi
mkdir -p "$OUT/raw"
JOBFILE="$OUT/jobs.txt"
: > "$JOBFILE"
# Large networks take longest: start them first so that all cores stay busy until the end
for n in $(tr ' ' '\n' <<< "$NODES" | sort -rn); do
  for c in $CASES; do
    mode="${c%%:*}"; mob="${c#*:}"
    case "$mode" in
        A) args="--destOnly=0"; alphas=0 ;;
        B) args="--destOnly=1"; alphas=0 ;;
        C) args="--destOnly=1 --randomControl=1"; alphas="$ALPHAS" ;;
        V) args="--destOnly=1"; alphas="$ALPHAS" ;;
        *) echo "Unknown mode '$mode' (use A, B, C or V)" >&2; exit 1 ;;
    esac
    case "$mob" in gm|rwp) ;; *) echo "Unknown mobility '$mob' (use gm or rwp)" >&2; exit 1 ;; esac
    for sp in $SPEEDS; do
      smin="${sp%-*}"; smax="${sp#*-}"
      if [ "$VMAX" = "speed" ]; then vmax="$smax"; else vmax="$VMAX"; fi
      for a in $alphas; do
        for r in $(seq "$FIRST_RUN" $((FIRST_RUN + RUNS - 1))); do
          f="$OUT/raw/${mode}_${mob}_n${n}_s${smin}-${smax}_a${a}_r${r}"
          echo "timeout $JOB_TIMEOUT $BIN $args --alpha=$a --nNodes=$n --mobility=$mob --minSpeed=$smin --maxSpeed=$smax --vMax=$vmax --maxDelayMs=$MAXDELAY --run=$r --simTime=$SIMTIME $EXTRA_ARGS --out=$f.csv --routeLog=$f.routes --delayLog=$f.delays > $f.log 2>&1" >> "$JOBFILE"
        done
      done
    done
  done
done

TOTAL=$(wc -l < "$JOBFILE")
echo "Running $TOTAL simulations with $JOBS parallel jobs -> $OUT"
xargs -P "$JOBS" -I{} bash -c '{} || echo "FAILED: {}" >&2' < "$JOBFILE"

# Merge per-run CSV files (single header)
first=1
for f in "$OUT"/raw/*.csv; do
    if [ $first -eq 1 ]; then cat "$f"; first=0; else tail -n +2 "$f"; fi
done > "$OUT/results.csv"
DONE=$(($(wc -l < "$OUT/results.csv") - 1))
echo "Merged $DONE rows into $OUT/results.csv"
if [ "$DONE" -ne "$TOTAL" ]; then
    echo "ERROR: $((TOTAL - DONE)) of $TOTAL simulations are missing (see FAILED above and raw/*.log)" >&2
    exit 1
fi
