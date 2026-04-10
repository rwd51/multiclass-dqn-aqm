# Multi-Class Traffic-Aware DQN-AQM in ns-3.42

A Deep Q-Network (DQN) based Active Queue Management (AQM) system that learns **class-selective packet dropping** for heterogeneous wireless network traffic. Implemented and evaluated in [ns-3.42](https://www.nsnam.org/) using [tiny-dnn v1.0.0a3](https://github.com/tiny-dnn/tiny-dnn).

> **Extends:** Kim (2019) single-class DQN-AQM → multi-class with Double DQN, action masking, and byte-weighted rewards.

---

## Key Results

### WiFi 802.11n Mobile — 8× delay reduction over PfifoFast, ties PIE

![WiFi sweep overview](images/wifi_mobile_sweep_overview.png)

![DQN vs PfifoFast improvement](images/wifi_mobile_dqn_vs_pfifo_improvement.png)

### WPAN 802.15.4 Static — 29–40% delay reduction

![WPAN sweep overview](images/wpan_static_sweep_overview.png)

### v5 Multi-Seed Validation (10 seeds, 3 Mbps, 30s)

![v5 bar chart with CI](images/v5_multiseed_bar_ci.png)

**DQN achieves the lowest delay across all 4 traffic classes simultaneously:**

![Per-class delay breakdown](images/v5_perclass_delay.png)

### QoS Composite Score — DQN ties PIE/RED

![QoS composite score](images/v5_qos_composite_score.png)

| AQM | Throughput (Kbps) | Delay (s) | Jitter (s) | QoS Score |
|-----|:-----------------:|:---------:|:----------:|:---------:|
| **DQN** | 3503 | **0.177** | **0.0023** | **63.8** |
| PfifoFast | 3660 | 1.626 | 0.0058 | 28.6 |
| CoDel | 3726 | 1.126 | 0.0112 | 51.5 |
| RED | 3554 | 0.200 | 0.0025 | 63.6 |
| PIE | 3492 | 0.193 | 0.0027 | **64.8** |

### v4 → v5 Improvement (byte-weighted rewards + absolute masking)

![v4 vs v5 comparison](images/v4_vs_v5_comparison.png)

---

## Architecture

### Traffic Classes (classified by destination port)

| Class | Port Range | Protocol | Characteristics |
|-------|-----------|----------|-----------------|
| Video | 20000–20999 | UDP | High rate, delay-sensitive |
| File  | 30000–30999 | TCP | Bulk transfer, loss-sensitive |
| IoT   | 10000–10999 | TCP/UDP | Small periodic, most volume |
| Web   | 40000–40999 | TCP | Bursty ON/OFF, balanced QoS |

### DQN Design

```
State (18-dim):  queue_occupancy(1) + per-class delay(4) + arrival_share(4)
                 + loss_rate(4) + queue_share(4) + drop_concentration(1)

Actions (5):     drop_video | drop_file | drop_iot | drop_web | no_drop

Network:         18 → FC+ReLU(128) → FC+ReLU(128) → FC+Softmax(5)
```

**Double DQN:** Main net selects action, target net evaluates Q-value — reduces overestimation bias that caused degenerate single-class dropping.

**Action Masking:** If any class exceeds 50% of total dropped bytes, its action is hard-blocked (Q = −10⁹). Prevents class starvation regardless of reward signal.

**Byte-weighted reward (7 components):**

```
R = 0.20·delay + 0.15·loss + 0.10·throughput + 0.10·fairness
  + 0.20·diversity + 0.10·efficiency + 0.15·congestion_penalty
```

All loss/throughput/diversity terms are byte-weighted — dropping a 1200B Video UDP packet counts proportionally more than a 100B IoT packet.

---

## Reward Design Evolution (7 iterations)

| Version | Change | Agent Exploit |
|---------|--------|---------------|
| v1 | Equal 1/4 diversity | Dropped File only (TCP retransmit = "free") |
| v2 | Strong global diversity | Stopped dropping entirely |
| v3 | + Congestion penalty | Back to File-only |
| v4 | Action-specific diversity | Converged to IoT+File |
| v5 | Volume-weighted diversity | IoT-only by episode 40 |
| v6 | Relative masking (1.3×) + Double DQN | Mask too permissive (1.3×70% = 91%) |
| **v5 final** | **Byte-weighted + absolute 50% mask** | **Stable diverse dropping** |

> **Lesson:** Fairness constraints must be hard masks, not soft reward penalties. Soft penalties are always circumvented given sufficient training.

---

## Repository Structure

```
dqn-aqm-ns3/
├── src/
│   ├── dqn-queue-disc.cc        # DQN queue disc module (v5: byte-weighted + absolute masking)
│   └── dqn-queue-disc.h         # Header: 18-dim state, 5 actions, Double DQN
├── scratch/
│   ├── wifi_mobile_topology.cc  # WiFi 802.11n mobile topology with RandomWaypoint
│   ├── wpan_static_topology.cc  # WPAN 802.15.4 static IoT topology (CSMA emulation)
│   └── iot_topology.cc          # Original multi-class IoT topology (4 traffic classes)
├── scripts/
│   ├── run_wifi_mobile_sweep.sh # 4-parameter sweep for WiFi topology
│   ├── run_wpan_static_sweep.sh # 4-parameter sweep for WPAN topology
│   ├── run_v5_comparison.sh     # 10-seed v5 AQM comparison (3 Mbps)
│   └── run_multiseed.sh         # 10-seed statistical validation
├── analysis/
│   ├── analyze_assignment.py    # WiFi + WPAN sweep analysis → plots
│   ├── analyze_v5.py            # v5 byte-weighted analysis + QoS score
│   ├── analyze_experiments.py   # Multi-seed / non-stationary / varied topology
│   └── analyze_congested.py     # 1 Mbps heavy congestion analysis + radar chart
├── results/
│   ├── wifi_mobile_vary_*.csv   # WiFi sweep results (nodes/flows/pps/speed)
│   ├── wpan_static_vary_*.csv   # WPAN sweep results (nodes/flows/pps/coverage)
│   ├── v5_comparison_results.csv
│   └── multiseed_results.csv
├── report/
│   └── main.tex                 # Full LaTeX project report
└── images/                      # Key result plots
```

---

## Setup & Usage

### Prerequisites

```bash
# ns-3.42
cd ~/Desktop/ns-3.42
./ns3 configure --build-profile=optimized
./ns3 build

# tiny-dnn v1.0.0a3 (header-only, placed at ~/tiny-dnn)
cd ~/tiny-dnn && git checkout v1.0.0a3

# Python analysis environment
cd analysis/
python3 -m venv venv
./venv/bin/pip install matplotlib numpy pandas scipy
```

### Install DQN Module

```bash
# Copy source files into ns-3.42
cp src/dqn-queue-disc.cc src/dqn-queue-disc.h \
   ~/Desktop/ns-3.42/src/traffic-control/model/

cp scratch/wifi_mobile_topology.cc scratch/wpan_static_topology.cc \
   scratch/iot_topology.cc \
   ~/Desktop/ns-3.42/scratch/

cd ~/Desktop/ns-3.42 && ./ns3 build
```

### Run Experiments

```bash
# WiFi 802.11n mobile — 4 parameter sweeps × 5 AQMs × 3 seeds
bash scripts/run_wifi_mobile_sweep.sh

# WPAN 802.15.4 static — 4 parameter sweeps × 5 AQMs × 3 seeds
bash scripts/run_wpan_static_sweep.sh

# v5 multi-seed comparison (10 seeds, 3 Mbps)
bash scripts/run_v5_comparison.sh

# Statistical validation (10 seeds)
bash scripts/run_multiseed.sh
```

### Generate Plots

```bash
# WiFi + WPAN sweep plots
./venv/bin/python analysis/analyze_assignment.py

# v5 QoS score + v4-vs-v5
./venv/bin/python analysis/analyze_v5.py

# Multi-seed / non-stationary / varied topology
./venv/bin/python analysis/analyze_experiments.py
```

---

## Topologies

### WiFi 802.11n Mobile
- **AP** fixed at origin + **n mobile STAs** (RandomWaypoint, 5–25 m/s)
- **Bottleneck**: 2 Mbps P2P AP→server (10 ms delay) — DQN-AQM installed here
- **Energy**: `WifiRadioEnergyModel` on all STAs (~26 J/node/30s at 802.11n)
- Parameter sweeps: nNodes (20–100), nFlows (10–50), pktPerSec (100–500), speed (5–25 m/s)

### WPAN 802.15.4 Static
- **n static sensor nodes** + gateway (PAN coordinator) → server
- **Medium**: CSMA at 250 Kbps (IEEE 802.15.4 standard rate)
- **Bottleneck**: 150 Kbps P2P gateway→server
- **Energy**: Analytical CC2420 model ($P_{Tx}$=52.2 mW, $P_{Rx}$=56.4 mW, $P_{idle}$=1.28 mW)
- Parameter sweeps: nNodes, nFlows, pktPerSec (10–50), coverage multiplier (1–5)

---

## Implementation Notes

- **tiny-dnn API (v1.0.0a3):** `layers::fc<activation::relu>(in, out)` template syntax
- **CMakeLists.txt:** Do NOT add `${libinternet}` — circular dependency
- **Model files** saved as `dqnMCMainEstimator1520` / `dqnMCTargetEstimator1520` in ns-3.42 root (no data rate in name → enables cross-bandwidth generalization)
- **Build profile:** `--build-profile=optimized` required to disable NS_ASSERT conflicts
- **macOS fix:** Virtual destructor needed in `tiny_dnn/util/weight_init.h` for Clang compatibility

---

## Citation

If you use this work, please cite:

```
Ruwad Naswan, "Multi-Class Traffic-Aware Deep Reinforcement Learning
for Active Queue Management," NS-3 Simulation Project, 2026.
```

Based on:
> M. Kim, "Deep reinforcement learning based active queue management for IoT networks," *Journal of Network and Systems Management*, 2019.

> H. van den Hasselt, A. Guez, D. Silver, "Deep reinforcement learning with double Q-learning," *AAAI*, 2016.
