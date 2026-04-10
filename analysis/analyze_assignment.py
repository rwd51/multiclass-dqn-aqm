"""
Assignment Results Analysis
WiFi 802.11 Mobile + WPAN 802.15.4 Static
4 sweeps each: nNodes, nFlows, pktPerSec, speed/coverage
"""

import os
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import matplotlib.ticker as ticker

RESULTS_DIR = os.path.join(os.path.dirname(__file__), "results_assignment")
PLOTS_DIR   = os.path.join(os.path.dirname(__file__), "plots_assignment")
os.makedirs(PLOTS_DIR, exist_ok=True)

AQM_ORDER  = ["DQN", "PfifoFast", "CoDel", "RED", "PIE"]
AQM_COLORS = {"DQN": "#e41a1c", "PfifoFast": "#377eb8",
               "CoDel": "#4daf4a", "RED": "#ff7f00", "PIE": "#984ea3"}
AQM_MARKERS = {"DQN": "o", "PfifoFast": "s", "CoDel": "^", "RED": "D", "PIE": "v"}

# ── helpers ─────────────────────────────────────────────────────────────────

def load(filename):
    path = os.path.join(RESULTS_DIR, filename)
    df = pd.read_csv(path)
    df.columns = df.columns.str.strip()
    # Some fields may be empty when pdr=0; fill with 0
    df = df.fillna(0)
    return df

def mean_std(df, x_col, y_col):
    """Return (xvals, means, stds) aggregated over seeds."""
    grp = df.groupby([x_col, "aqm"])[y_col]
    mu  = grp.mean().reset_index()
    sd  = grp.std().reset_index()
    return mu, sd

def line_plot(ax, df, x_col, y_col, title, xlabel, ylabel, log_y=False):
    xvals = sorted(df[x_col].unique())
    for aqm in AQM_ORDER:
        sub = df[df["aqm"] == aqm].groupby(x_col)[y_col]
        mu  = sub.mean()
        sd  = sub.std()
        ax.errorbar(mu.index, mu.values, yerr=sd.values,
                    label=aqm, color=AQM_COLORS[aqm],
                    marker=AQM_MARKERS[aqm], linewidth=1.8,
                    markersize=6, capsize=4)
    ax.set_title(title, fontsize=11, fontweight='bold')
    ax.set_xlabel(xlabel, fontsize=9)
    ax.set_ylabel(ylabel, fontsize=9)
    ax.set_xticks(xvals)
    if log_y:
        ax.set_yscale('log')
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=8)

def save_fig(fig, name):
    path = os.path.join(PLOTS_DIR, name)
    fig.savefig(path, dpi=150, bbox_inches='tight')
    plt.close(fig)
    print(f"  Saved: {name}")

# ── per-topology 4-panel sweep figure ───────────────────────────────────────

def make_sweep_figure(prefix, sweep_configs, title_prefix):
    """
    sweep_configs: list of (filename, x_col, xlabel) for the 4 sweeps
    Creates a 4×3 grid: rows=sweep params, cols=throughput/delay/pdr
    """
    fig, axes = plt.subplots(4, 3, figsize=(15, 18))
    fig.suptitle(f"{title_prefix} — Parameter Sweep Results", fontsize=13, fontweight='bold', y=1.01)

    metrics = [
        ("throughput_kbps", "Throughput (Kbps)", False),
        ("mean_delay_s",    "Mean Delay (s)",    False),
        ("pdr",             "PDR",               False),
    ]

    for row, (filename, x_col, xlabel) in enumerate(sweep_configs):
        df = load(filename)
        for col, (y_col, ylabel, logy) in enumerate(metrics):
            ax = axes[row][col]
            sweep_name = xlabel.replace(" ", "\n")
            line_plot(ax, df, x_col, y_col,
                      title=f"Vary {xlabel}: {ylabel}",
                      xlabel=xlabel, ylabel=ylabel, log_y=logy)

    plt.tight_layout()
    save_fig(fig, f"{prefix}_sweep_overview.png")

# ── PDR-loss separate figure ─────────────────────────────────────────────────

def make_loss_figure(prefix, sweep_configs, title_prefix):
    fig, axes = plt.subplots(2, 2, figsize=(12, 9))
    fig.suptitle(f"{title_prefix} — Packet Drop Ratio", fontsize=12, fontweight='bold')
    axes = axes.flatten()
    for i, (filename, x_col, xlabel) in enumerate(sweep_configs):
        df = load(filename)
        ax = axes[i]
        line_plot(ax, df, x_col, "pdr_loss",
                  title=f"Vary {xlabel}", xlabel=xlabel, ylabel="PDR Loss", log_y=False)
    plt.tight_layout()
    save_fig(fig, f"{prefix}_pdr_loss.png")

# ── jitter figure ─────────────────────────────────────────────────────────────

def make_jitter_figure(prefix, sweep_configs, title_prefix):
    fig, axes = plt.subplots(2, 2, figsize=(12, 9))
    fig.suptitle(f"{title_prefix} — Mean Jitter", fontsize=12, fontweight='bold')
    axes = axes.flatten()
    for i, (filename, x_col, xlabel) in enumerate(sweep_configs):
        df = load(filename)
        ax = axes[i]
        line_plot(ax, df, x_col, "mean_jitter_s",
                  title=f"Vary {xlabel}", xlabel=xlabel, ylabel="Mean Jitter (s)", log_y=False)
    plt.tight_layout()
    save_fig(fig, f"{prefix}_jitter.png")

# ── DQN vs best baseline comparison ─────────────────────────────────────────

def make_dqn_vs_best(prefix, sweep_configs, title_prefix):
    """Bar chart: DQN delay improvement over PfifoFast (%) for each sweep."""
    fig, axes = plt.subplots(1, 4, figsize=(16, 5))
    fig.suptitle(f"{title_prefix} — DQN Delay Improvement vs PfifoFast (%)",
                 fontsize=12, fontweight='bold')

    for i, (filename, x_col, xlabel) in enumerate(sweep_configs):
        df = load(filename)
        ax = axes[i]
        xvals = sorted(df[x_col].unique())
        improvements = []
        for xv in xvals:
            sub = df[df[x_col] == xv]
            dqn_d   = sub[sub["aqm"] == "DQN"]["mean_delay_s"].mean()
            pfifo_d = sub[sub["aqm"] == "PfifoFast"]["mean_delay_s"].mean()
            if pfifo_d > 0:
                improvements.append((pfifo_d - dqn_d) / pfifo_d * 100)
            else:
                improvements.append(0)
        bars = ax.bar([str(x) for x in xvals], improvements,
                      color=[AQM_COLORS["DQN"] if v >= 0 else "#999999" for v in improvements],
                      edgecolor='black', linewidth=0.5)
        ax.axhline(0, color='black', linewidth=0.8, linestyle='--')
        ax.set_title(f"Vary {xlabel}", fontsize=10)
        ax.set_xlabel(xlabel, fontsize=9)
        ax.set_ylabel("Delay reduction (%)" if i == 0 else "", fontsize=9)
        ax.tick_params(axis='x', rotation=30)
        ax.grid(True, axis='y', alpha=0.3)
        for bar, val in zip(bars, improvements):
            ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.5,
                    f"{val:.0f}%", ha='center', va='bottom', fontsize=7)

    plt.tight_layout()
    save_fig(fig, f"{prefix}_dqn_vs_pfifo_improvement.png")

# ── summary table ─────────────────────────────────────────────────────────────

def print_summary_table(topology_name, sweep_configs):
    print(f"\n{'='*70}")
    print(f"{topology_name} — AQM Comparison Summary (mean across all seeds)")
    print(f"{'='*70}")
    for filename, x_col, xlabel in sweep_configs:
        df = load(filename)
        print(f"\n  Sweep: {xlabel}")
        print(f"  {'AQM':<12} {'Tput(Kbps)':>12} {'Delay(s)':>10} {'PDR':>8} {'PDR_Loss':>10}")
        for aqm in AQM_ORDER:
            sub = df[df["aqm"] == aqm]
            print(f"  {aqm:<12} {sub['throughput_kbps'].mean():>12.1f} "
                  f"{sub['mean_delay_s'].mean():>10.4f} "
                  f"{sub['pdr'].mean():>8.4f} "
                  f"{sub['pdr_loss'].mean():>10.4f}")

# ── QoS composite score (same as v5 report) ──────────────────────────────────

def compute_qos(df):
    """Composite: 40% throughput + 40% delay (inverted) + 20% PDR. Normalized per sweep."""
    results = {}
    for aqm in AQM_ORDER:
        sub = df[df["aqm"] == aqm]
        results[aqm] = {
            "throughput": sub["throughput_kbps"].mean(),
            "delay":      sub["mean_delay_s"].mean(),
            "pdr":        sub["pdr"].mean(),
        }
    # Normalize
    tp_max    = max(v["throughput"] for v in results.values())
    delay_min = min(v["delay"]      for v in results.values()) + 1e-9
    delay_max = max(v["delay"]      for v in results.values()) + 1e-9

    scores = {}
    for aqm, v in results.items():
        tp_norm    = v["throughput"] / tp_max if tp_max > 0 else 0
        delay_norm = 1 - (v["delay"] - delay_min) / (delay_max - delay_min + 1e-9)
        scores[aqm] = 40 * tp_norm + 40 * delay_norm + 20 * v["pdr"]
    return scores

def make_qos_heatmap(prefix, sweep_configs, title_prefix):
    fig, axes = plt.subplots(1, 4, figsize=(16, 5))
    fig.suptitle(f"{title_prefix} — QoS Composite Score (40% Tput + 40% Delay + 20% PDR)",
                 fontsize=11, fontweight='bold')

    all_scores_data = []  # for colormap normalization
    cached = []
    for filename, x_col, xlabel in sweep_configs:
        df = load(filename)
        xvals = sorted(df[x_col].unique())
        sweep_scores = {}
        for xv in xvals:
            sub = df[df[x_col] == xv]
            scores = compute_qos(sub)
            sweep_scores[xv] = scores
            all_scores_data.extend(scores.values())
        cached.append((sweep_scores, xvals, xlabel))

    vmin, vmax = min(all_scores_data), max(all_scores_data)

    for i, (sweep_scores, xvals, xlabel) in enumerate(cached):
        ax = axes[i]
        mat = np.array([[sweep_scores[xv][aqm] for xv in xvals] for aqm in AQM_ORDER])
        im  = ax.imshow(mat, aspect='auto', cmap='RdYlGn', vmin=vmin, vmax=vmax)
        ax.set_xticks(range(len(xvals)))
        ax.set_xticklabels([str(x) for x in xvals], rotation=30, fontsize=8)
        ax.set_yticks(range(len(AQM_ORDER)))
        ax.set_yticklabels(AQM_ORDER if i == 0 else [], fontsize=9)
        ax.set_title(f"Vary {xlabel}", fontsize=10)
        ax.set_xlabel(xlabel, fontsize=9)
        for r in range(len(AQM_ORDER)):
            for c in range(len(xvals)):
                ax.text(c, r, f"{mat[r,c]:.1f}", ha='center', va='center',
                        fontsize=8, color='black')

    plt.colorbar(im, ax=axes[-1], shrink=0.8, label="QoS Score")
    plt.tight_layout()
    save_fig(fig, f"{prefix}_qos_heatmap.png")

# ── main ─────────────────────────────────────────────────────────────────────

WIFI_SWEEPS = [
    ("wifi_mobile_vary_nodes.csv", "sweep_val", "nNodes"),
    ("wifi_mobile_vary_flows.csv", "sweep_val", "nFlows"),
    ("wifi_mobile_vary_pps.csv",   "sweep_val", "pktPerSec"),
    ("wifi_mobile_vary_speed.csv", "sweep_val", "nodeSpeed"),
]

WPAN_SWEEPS = [
    ("wpan_static_vary_nodes.csv",    "sweep_val", "nNodes"),
    ("wpan_static_vary_flows.csv",    "sweep_val", "nFlows"),
    ("wpan_static_vary_pps.csv",      "sweep_val", "pktPerSec"),
    ("wpan_static_vary_coverage.csv", "sweep_val", "txRangeMult"),
]

print("Generating WiFi Mobile plots...")
make_sweep_figure("wifi_mobile", WIFI_SWEEPS,  "WiFi 802.11n Mobile")
make_loss_figure ("wifi_mobile", WIFI_SWEEPS,  "WiFi 802.11n Mobile")
make_jitter_figure("wifi_mobile", WIFI_SWEEPS, "WiFi 802.11n Mobile")
make_dqn_vs_best ("wifi_mobile", WIFI_SWEEPS,  "WiFi 802.11n Mobile")
make_qos_heatmap ("wifi_mobile", WIFI_SWEEPS,  "WiFi 802.11n Mobile")

print("Generating WPAN Static plots...")
make_sweep_figure("wpan_static", WPAN_SWEEPS,  "WPAN 802.15.4 Static")
make_loss_figure ("wpan_static", WPAN_SWEEPS,  "WPAN 802.15.4 Static")
make_jitter_figure("wpan_static", WPAN_SWEEPS, "WPAN 802.15.4 Static")
make_dqn_vs_best ("wpan_static", WPAN_SWEEPS,  "WPAN 802.15.4 Static")
make_qos_heatmap ("wpan_static", WPAN_SWEEPS,  "WPAN 802.15.4 Static")

print_summary_table("WiFi Mobile",  WIFI_SWEEPS)
print_summary_table("WPAN Static",  WPAN_SWEEPS)

print(f"\nAll plots saved to: {PLOTS_DIR}")
