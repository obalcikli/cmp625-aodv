#!/usr/bin/env bash
# CMP625 - Velocity-Aware AODV: one-shot setup for WSL (Ubuntu 22.04 / 24.04)
#
#   cd /mnt/d/Dersler/Cmp625/Project
#   bash setup_wsl.sh
#
# What it does:
#   1. installs the build tools (g++, cmake, ninja, python3, pandas, matplotlib)
#   2. downloads ns-3.49 into ./ns-3.49  (override with NS3_DIR=/some/path)
#   3. applies patches/velocity-aware-aodv.patch to the AODV module
#   4. copies the FANET scenario into ns-3's scratch/ folder
#   5. configures (optimized, only the needed modules) and builds
#
# Tip: building under /mnt/d is slower than in the Linux file system. For a faster build:
#   NS3_DIR=~/ns-3.49 bash setup_wsl.sh
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
NS3_VERSION="ns-3.49"
NS3_DIR="${NS3_DIR:-$PROJECT_DIR/$NS3_VERSION}"
PATCH="$PROJECT_DIR/patches/velocity-aware-aodv.patch"

echo "== [1/5] Installing packages (sudo password may be asked) =="
sudo apt-get update
sudo apt-get install -y g++ cmake ninja-build python3 git \
    python3-pandas python3-matplotlib python3-scipy

echo "== [2/5] Getting $NS3_VERSION into $NS3_DIR =="
if [ ! -d "$NS3_DIR/.git" ]; then
    git clone --depth 1 --branch "$NS3_VERSION" https://gitlab.com/nsnam/ns-3-dev.git "$NS3_DIR" ||
        git clone --depth 1 --branch "$NS3_VERSION" https://github.com/nsnam/ns-3-dev-git.git "$NS3_DIR"
else
    echo "   already present, skipping download"
fi
cd "$NS3_DIR"

echo "== [3/5] Applying velocity-aware AODV patch =="
if git apply --check "$PATCH" 2>/dev/null; then
    git apply "$PATCH"
    echo "   patch applied"
elif git apply --reverse --check "$PATCH" 2>/dev/null; then
    echo "   patch already applied"
else
    echo "ERROR: patch does not apply cleanly (was AODV modified by hand?)." >&2
    echo "       Check with: cd $NS3_DIR && git status" >&2
    exit 1
fi

echo "== [4/5] Installing scenario into scratch/ =="
mkdir -p scratch/fanet-vaodv
cp "$PROJECT_DIR/scenario/fanet-vaodv.cc" scratch/fanet-vaodv/

echo "== [5/5] Configuring and building (first build takes a while) =="
./ns3 configure --build-profile=optimized --disable-python \
    --enable-modules="aodv;wifi;mobility;flow-monitor;applications;internet"
./ns3 build fanet-vaodv

if [ "$NS3_DIR" != "$PROJECT_DIR/$NS3_VERSION" ]; then
    echo "$NS3_DIR" > "$PROJECT_DIR/.ns3dir"
fi

echo
echo "Done. Quick test:"
echo "  cd $NS3_DIR && ./ns3 run \"fanet-vaodv --nNodes=30 --alpha=1 --simTime=60\""
echo "Experiments:"
echo "  cd $PROJECT_DIR && bash scripts/run_experiments.sh"
