# Velocity-Aware Route Selection in AODV for Flying Ad-Hoc Networks

An ns-3 implementation and evaluation of a small extension to the AODV routing protocol. It makes
drone (UAV) networks prefer routes whose links are likely to last, instead of simply the first or
shortest route found.

This repository contains the code, the simulation scenario, the raw results and the analysis needed
to reproduce every table and figure of the study.

> CMP625 – Computer Networks and Open Systems, Hacettepe University · Öner Balçıklı

## Purpose

In a flying ad-hoc network (FANET), UAVs move fast and links break often. AODV does not consider how
the nodes move, so it may choose a route through a UAV that is flying away. When that route breaks,
AODV floods the network with new route requests (RREQs).

The study asks two questions:

1. Does penalizing links with a high relative speed reduce route breaks and routing overhead?
2. If so, does the gain come from the **velocity information**, or only from delaying RREQs?

## Method

**Experiment pipeline**

```mermaid
flowchart LR
    R["<b>Experiment runner</b><br/>modes A, B, C, V<br/>mobility, UAV count, speed<br/>run number (seed)"]
    S["<b>ns-3.49 simulation</b><br/>UAVs in a 3D volume<br/>802.11b ad-hoc, UDP CBR flows<br/>AODV + this extension"]
    D["<b>Raw results</b><br/>one CSV row per run<br/>route lifetimes<br/>delay histograms"]
    P["<b>Analysis</b><br/>paired comparisons<br/>confidence intervals<br/>tables and figures"]
    R --> S --> D --> P

    classDef new fill:#FDEFE3,stroke:#B4530C,color:#14213D
    class S new
```

**Inside each UAV: how a route request (RREQ) is handled**

```mermaid
flowchart TD
    RX["<b>RREQ copy arrives</b><br/>over 802.11b, from a neighbour"]
    M["<b>MobilityModel</b><br/>velocity of this UAV and of the sender<br/>(mode C: of a random UAV instead)"]
    H["<b>Hold the copy</b><br/>delay grows with relative speed, at most 50 ms<br/>alpha = 0: no delay (modes A and B)"]
    Q{"First copy of<br/>this RREQ?"}
    X["Drop"]
    T{"Is this UAV<br/>the destination?"}
    REP["Send the reply (RREP)"]
    FWD["Rebroadcast the RREQ<br/>(mode A: may also reply)"]

    RX --> H
    M -.-> H
    H --> Q
    Q -- no --> X
    Q -- yes --> T
    T -- yes --> REP
    T -- no --> FWD
    FWD --> N["Next UAV repeats these steps;<br/>delays add up along the path"]

    classDef new fill:#FDEFE3,stroke:#B4530C,color:#14213D
    class H new
```

Orange marks what this project adds or modifies.

Each UAV holds a received RREQ copy for a short time before processing it:

```
delay = min( alpha * |v_self - v_sender| / V_max * 10 ms ,  50 ms )
```

AODV keeps only the first copy of each RREQ and drops the rest. The delays add up along a path, so the
copy that arrives first tends to have used a more stable path. The packet format does not change.

Four modes separate the effect of each ingredient:

| Mode | Description | Purpose |
|---|---|---|
| **A** | Standard AODV | Baseline |
| **B** | A + only the destination may answer an RREQ | Effect of this standard AODV flag |
| **C** | B + delay computed from a **random** UAV | Control: effect of delaying alone |
| **V** | B + delay computed from the **sender** | Proposed method |

**V against C is the main comparison.** Both apply similar delays, but only V uses the velocity of the
actual link.

### Simulation setup

| Parameter | Value |
|---|---|
| Simulator | ns-3.49 |
| UAVs | 20, 30, 50 |
| Volume | 1500 × 1500 × 300 m |
| Mobility | 3D Gauss-Markov and 3D Random Waypoint |
| Speed | 10–30 m/s |
| Radio | IEEE 802.11b ad-hoc, 11 Mbps, 500 m range |
| Traffic | 10 UDP flows, 4 packets/s, 512 bytes |
| Duration | 200 s per run (traffic from 20 s to 195 s) |
| Penalty weight | alpha = 4 (primary), 2 (secondary); V_max = 30 m/s |
| Repetitions | 30 per configuration (runs 11–40) |

Modes are compared pairwise: the same run number gives the same UAV movement and traffic in every mode.
The value alpha = 4 was chosen from preliminary runs 1–10, which are not part of the reported results.

## Results

<!-- TODO: fill in after the final analysis. Do not publish with this section empty. -->

_To be completed after the final analysis:_

- _Main result (V against C) with 95% confidence intervals_
- _Table: PDR, normalized routing load, RERR, delay, hop count and route lifetime for A, B, C and V_
- _Figure: routing load and delivery ratio by mode and number of UAVs_
- _Effect of speed_

## Getting started

Tested on Ubuntu 24.04 under WSL2 (Windows). Native Ubuntu 24.04 should work the same way.

### 1. Prepare Ubuntu

**Windows:** open PowerShell as administrator, run the command below, and restart if asked. Then open
"Ubuntu 24.04" from the Start menu and create a user.

```powershell
wsl --install -d Ubuntu-24.04
```

**Ubuntu:** nothing to do.

### 2. Get the code and build

Run the remaining commands in the Ubuntu terminal. Clone into your Linux home directory; building
under `/mnt/c` or `/mnt/d` is much slower.

```bash
sudo apt update && sudo apt install -y git
git clone <REPOSITORY-URL> ~/vaodv-fanet
cd ~/vaodv-fanet
bash setup.sh
```

`setup.sh` installs the build tools, creates a separate Python environment, downloads ns-3.49 (fixed
commit `418210e8914e`), applies the patch and builds the scenario. It asks for your password once.
The first build takes about 10–30 minutes.

### 3. Verify the installation

```bash
bash scripts/verify.sh
```

This runs a few short simulations and compares them with stored reference values. It should end with
`PASS`.

### 4. Reproduce the study

| Goal | Command | Time (8 parallel jobs) |
|---|---|---|
| Tables and figures from the included results | `bash scripts/make_figures.sh` | minutes |
| Main experiment, 1080 runs | `bash scripts/run_main.sh` | <!-- TODO: measure --> _to be measured_ |
| Speed experiment, 540 runs | `bash scripts/run_speed.sh` | _to be measured_ |

Do not let the computer sleep during the experiments.

### Run a single simulation

```bash
cd ns-3.49
./ns3 run "fanet-vaodv --nNodes=30 --destOnly=1 --alpha=4 --run=11"                     # mode V
./ns3 run "fanet-vaodv --nNodes=30 --destOnly=1 --alpha=4 --randomControl=1 --run=11"   # mode C
./ns3 run "fanet-vaodv --help"                                                          # all options
```

## Repository structure

```
patches/     AODV changes, as a patch against ns-3.49
scenario/    Simulation scenario (fanet-vaodv.cc)
scripts/     Setup check, experiments and analysis
results/     Raw results of the reported experiments
figures/     Figures of the reported results
```

**Where to look in the code:** the patch changes `src/aodv/model/aodv-routing-protocol.cc`. The delay is
computed in `GetVelocityDelay` and applied in `RecvAodv`, before the duplicate check. The remaining
changes only take measurements, except for one bug fix: in ns-3.49, a full AODV queue could make a
simulation loop forever.

## Limitations

- UAVs read each other's velocity directly from the simulator. A real system would have to exchange it,
  for example in HELLO messages, and that cost is not measured here.
- UAVs move independently. Formation flight is not modelled.
- The radio model is a fixed 500 m range without fading.

## License and citation

Released under GPL-2.0, like ns-3.

<!-- TODO: add citation once the paper is available -->

## References

1. C. Perkins, E. Belding-Royer, S. Das, *Ad hoc On-Demand Distance Vector (AODV) Routing*, RFC 3561, 2003.
2. [ns-3 network simulator](https://www.nsnam.org)
