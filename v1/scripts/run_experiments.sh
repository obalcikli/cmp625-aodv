#!/usr/bin/env bash
# Runs the standard-AODV vs velocity-aware-AODV comparison in parallel.
#
#   bash scripts/run_experiments.sh            # full sweep (see defaults below)
#   QUICK=1 bash scripts/run_experiments.sh    # short sanity run (~minutes)
#
# Every parameter can be overridden from the environment, e.g.
#   NODES="30" ALPHAS="0 1 2" RUNS=5 bash scripts/run_experiments.sh
#
# Output: results/<tag>/results.csv (one row per simulation) + raw/ per-run files.
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ -z "${NS3_DIR:-}" ]; then
    if [ -f "$PROJECT_DIR/.ns3dir" ]; then NS3_DIR="$(cat "$PROJECT_DIR/.ns3dir")"; else NS3_DIR="$PROJECT_DIR/ns-3.49"; fi
fi

if [ "${QUICK:-0}" = "1" ]; then
    NODES="${NODES:-30}"; ALPHAS="${ALPHAS:-0 1}"; SPEEDS="${SPEEDS:-10-30}"
    RUNS="${RUNS:-2}"; SIMTIME="${SIMTIME:-60}"
else
    NODES="${NODES:-20 30 50}"         # number of UAVs
    ALPHAS="${ALPHAS:-0 0.5 1 2 4}"    # 0 = standard AODV (baseline)
    SPEEDS="${SPEEDS:-10-30}"          # min-max speed pairs, e.g. "10-10 10-20 10-30"
    RUNS="${RUNS:-10}"                 # independent runs (RngRun) per configuration
    SIMTIME="${SIMTIME:-200}"
fi
MOBILITY="${MOBILITY:-gm}"             # gm | rwp
EXTRA_ARGS="${EXTRA_ARGS:-}"           # any other fanet-vaodv option, e.g. "--destOnly=1"
JOBS="${JOBS:-$(nproc)}"
JOB_TIMEOUT="${JOB_TIMEOUT:-3600}"   # seconds; a run exceeding it is killed and reported
TAG="${TAG:-$(date +%Y%m%d-%H%M%S)}"

BIN="$(find "$NS3_DIR/build/scratch" -type f -name '*fanet-vaodv*' -perm -u+x 2>/dev/null | head -1)"
if [ -z "$BIN" ]; then
    echo "fanet-vaodv binary not found under $NS3_DIR/build. Run setup_wsl.sh first." >&2
    exit 1
fi

OUT="$PROJECT_DIR/results/$TAG"
mkdir -p "$OUT/raw"
JOBFILE="$OUT/jobs.txt"
: > "$JOBFILE"
for n in $NODES; do
  for sp in $SPEEDS; do
    smin="${sp%-*}"; smax="${sp#*-}"
    for a in $ALPHAS; do
      for r in $(seq 1 "$RUNS"); do
        name="n${n}_s${smin}-${smax}_a${a}_r${r}"
        echo "timeout $JOB_TIMEOUT $BIN --nNodes=$n --minSpeed=$smin --maxSpeed=$smax --vMax=$smax --alpha=$a --run=$r --simTime=$SIMTIME --mobility=$MOBILITY $EXTRA_ARGS --out=$OUT/raw/$name.csv > $OUT/raw/$name.log 2>&1" >> "$JOBFILE"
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
echo "Merged $(($(wc -l < "$OUT/results.csv") - 1)) rows into $OUT/results.csv"
echo "Analyze with: python3 scripts/analyze.py $OUT/results.csv"
