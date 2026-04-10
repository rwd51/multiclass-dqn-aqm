#!/usr/bin/env python3
"""
Unified analysis for DQN-AQM experiments:
  1. Multi-seed statistical testing (mean ± 95% CI, Welch's t-test)
  2. Non-stationary traffic comparison
  3. Varied topology comparison
All plots saved to plots_experiments/ directory.
"""

import os
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy import stats as sp_stats

# Paths
BASE = os.path.dirname(os.path.abspath(__file__))
PLOT_DIR = os.path.join(BASE, "plots_experiments")
os.makedirs(PLOT_DIR, exist_ok=True)

# Style
plt.rcParams.update({
    'font.size': 11,
    'axes.titlesize': 13,
    'axes.labelsize': 11,
    'figure.dpi': 150,
    'savefig.dpi': 300,
})

COLORS = {'DQN': '#e74c3c', 'PfifoFast': '#95a5a6', 'CoDel': '#3498db',
           'RED': '#2ecc71', 'PIE': '#f39c12'}
AQM_ORDER = ['DQN', 'PfifoFast', 'CoDel', 'RED', 'PIE']


def ci95(data):
    """Return mean and 95% CI half-width."""
    n = len(data)
    if n < 2:
        return np.mean(data), 0
    m = np.mean(data)
    se = sp_stats.sem(data)
    hw = se * sp_stats.t.ppf(0.975, n - 1)
    return m, hw


def welch_ttest(a, b):
    """Welch's t-test, return (t-stat, p-value)."""
    if len(a) < 2 or len(b) < 2:
        return np.nan, np.nan
    t_stat, p_val = sp_stats.ttest_ind(a, b, equal_var=False)
    return t_stat, p_val


# ============================================================
# 1. MULTI-SEED ANALYSIS
# ============================================================
def analyze_multiseed():
    csv_path = os.path.join(BASE, "multiseed_results.csv")
    if not os.path.exists(csv_path):
        print("[SKIP] multiseed_results.csv not found")
        return
    print("\n=== Multi-Seed Statistical Analysis ===")
    df = pd.read_csv(csv_path)

    # Summary table: mean ± 95% CI for each AQM
    metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
               ('mean_delay_s', 'Mean Delay (s)'),
               ('mean_jitter_s', 'Mean Jitter (s)'),
               ('fairness', 'Fairness Index')]

    print(f"\n{'AQM':<12}", end='')
    for _, label in metrics:
        print(f"  {label:>22}", end='')
    print()
    print("-" * 110)

    summary_rows = []
    for aqm in AQM_ORDER:
        sub = df[df['queue_disc'] == aqm]
        if sub.empty:
            continue
        print(f"{aqm:<12}", end='')
        row = {'AQM': aqm}
        for col, label in metrics:
            vals = sub[col].dropna().values
            m, hw = ci95(vals)
            print(f"  {m:>10.3f} ± {hw:>6.3f}   ", end='')
            row[f'{col}_mean'] = m
            row[f'{col}_ci'] = hw
        print()
        summary_rows.append(row)

    # Welch's t-test: DQN vs each baseline
    dqn_data = df[df['queue_disc'] == 'DQN']
    print("\nWelch's t-test (DQN vs baseline):")
    print(f"{'Baseline':<12}  {'Metric':<22}  {'t-stat':>8}  {'p-value':>8}  {'Sig?':>5}")
    print("-" * 70)
    for aqm in ['PfifoFast', 'CoDel', 'RED', 'PIE']:
        baseline = df[df['queue_disc'] == aqm]
        for col, label in metrics:
            a = dqn_data[col].dropna().values
            b = baseline[col].dropna().values
            t, p = welch_ttest(a, b)
            sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
            print(f"{aqm:<12}  {label:<22}  {t:>8.3f}  {p:>8.4f}  {sig:>5}")

    # --- PLOTS ---
    # Bar chart with error bars for each metric
    fig, axes = plt.subplots(2, 2, figsize=(12, 9))
    for ax, (col, label) in zip(axes.flat, metrics):
        means, cis, names = [], [], []
        for aqm in AQM_ORDER:
            sub = df[df['queue_disc'] == aqm]
            vals = sub[col].dropna().values
            m, hw = ci95(vals)
            means.append(m)
            cis.append(hw)
            names.append(aqm)
        bars = ax.bar(names, means, yerr=cis, capsize=5,
                      color=[COLORS[a] for a in names], edgecolor='black', linewidth=0.5)
        ax.set_ylabel(label)
        ax.set_title(label)
        ax.grid(axis='y', alpha=0.3)
    fig.suptitle("Multi-Seed Comparison (mean ± 95% CI)", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "multiseed_bar_ci.png"))
    plt.close()

    # Per-class delay comparison
    class_delay_cols = [('video_delay', 'Video'), ('file_delay', 'File'),
                        ('iot_delay', 'IoT'), ('web_delay', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4), sharey=True)
    for ax, (col, cls_name) in zip(axes, class_delay_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m)
            cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Delay")
        ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Mean Delay (s)")
    fig.suptitle("Per-Class Delay with 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "multiseed_perclass_delay.png"))
    plt.close()

    # Per-class loss comparison
    class_loss_cols = [('video_loss', 'Video'), ('file_loss', 'File'),
                       ('iot_loss', 'IoT'), ('web_loss', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4), sharey=True)
    for ax, (col, cls_name) in zip(axes, class_loss_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m)
            cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Loss")
        ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Packet Loss Rate (%)")
    fig.suptitle("Per-Class Packet Loss with 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "multiseed_perclass_loss.png"))
    plt.close()

    print(f"\nMulti-seed plots saved to {PLOT_DIR}/multiseed_*.png")


# ============================================================
# 2. NON-STATIONARY ANALYSIS
# ============================================================
def analyze_nonstationary():
    csv_path = os.path.join(BASE, "nonstationary_results.csv")
    if not os.path.exists(csv_path):
        print("[SKIP] nonstationary_results.csv not found")
        return
    print("\n=== Non-Stationary Traffic Analysis ===")
    df = pd.read_csv(csv_path)

    # Compare stationary (multiseed) vs nonstationary for DQN
    ms_path = os.path.join(BASE, "multiseed_results.csv")
    has_baseline = os.path.exists(ms_path)

    # Summary
    metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
               ('mean_delay_s', 'Mean Delay (s)'),
               ('fairness', 'Fairness Index')]

    print(f"\n{'AQM':<12}", end='')
    for _, label in metrics:
        print(f"  {label:>22}", end='')
    print()
    print("-" * 90)
    for aqm in AQM_ORDER:
        sub = df[df['queue_disc'] == aqm]
        if sub.empty:
            continue
        print(f"{aqm:<12}", end='')
        for col, _ in metrics:
            vals = sub[col].dropna().values
            m, hw = ci95(vals)
            print(f"  {m:>10.3f} ± {hw:>6.3f}   ", end='')
        print()

    # Bar chart
    fig, axes = plt.subplots(1, 3, figsize=(14, 5))
    for ax, (col, label) in zip(axes, metrics):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m)
            cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=5,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_ylabel(label)
        ax.set_title(label)
        ax.grid(axis='y', alpha=0.3)
    fig.suptitle("Non-Stationary Traffic (60s, phase changes)", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "nonstationary_bar.png"))
    plt.close()

    # If we have both stationary and non-stationary, show DQN's relative change
    if has_baseline:
        df_ms = pd.read_csv(ms_path)
        fig, axes = plt.subplots(1, 3, figsize=(14, 5))
        compare_metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
                           ('mean_delay_s', 'Delay (s)'),
                           ('fairness', 'Fairness')]
        for ax, (col, label) in zip(axes, compare_metrics):
            stat_means, nonstat_means, stat_cis, nonstat_cis = [], [], [], []
            for aqm in AQM_ORDER:
                sv = df_ms[df_ms['queue_disc'] == aqm][col].dropna().values
                nv = df[df['queue_disc'] == aqm][col].dropna().values
                sm, shw = ci95(sv)
                nm, nhw = ci95(nv)
                stat_means.append(sm)
                nonstat_means.append(nm)
                stat_cis.append(shw)
                nonstat_cis.append(nhw)
            x = np.arange(len(AQM_ORDER))
            w = 0.35
            ax.bar(x - w/2, stat_means, w, yerr=stat_cis, capsize=4,
                   label='Stationary', color='#3498db', alpha=0.8, edgecolor='black', linewidth=0.5)
            ax.bar(x + w/2, nonstat_means, w, yerr=nonstat_cis, capsize=4,
                   label='Non-stationary', color='#e74c3c', alpha=0.8, edgecolor='black', linewidth=0.5)
            ax.set_xticks(x)
            ax.set_xticklabels(AQM_ORDER)
            ax.set_ylabel(label)
            ax.set_title(label)
            ax.legend()
            ax.grid(axis='y', alpha=0.3)
        fig.suptitle("Stationary vs Non-Stationary Traffic", fontsize=14, fontweight='bold')
        plt.tight_layout()
        plt.savefig(os.path.join(PLOT_DIR, "stationary_vs_nonstationary.png"))
        plt.close()

    print(f"Non-stationary plots saved to {PLOT_DIR}/nonstationary_*.png")


# ============================================================
# 3. VARIED TOPOLOGY ANALYSIS
# ============================================================
def analyze_varied_topology():
    csv_path = os.path.join(BASE, "varied_topology_results.csv")
    if not os.path.exists(csv_path):
        print("[SKIP] varied_topology_results.csv not found")
        return
    print("\n=== Varied Topology Analysis ===")
    df = pd.read_csv(csv_path)
    topos = df['topology'].unique()

    metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
               ('mean_delay_s', 'Delay (s)'),
               ('fairness', 'Fairness')]

    # Summary per topology
    for topo in topos:
        sub = df[df['topology'] == topo]
        print(f"\n--- {topo} ---")
        print(f"  {'AQM':<12}", end='')
        for _, label in metrics:
            print(f"  {label:>20}", end='')
        print()
        for aqm in AQM_ORDER:
            asub = sub[sub['queue_disc'] == aqm]
            if asub.empty:
                continue
            print(f"  {aqm:<12}", end='')
            for col, _ in metrics:
                vals = asub[col].dropna().values
                m, hw = ci95(vals)
                print(f"  {m:>8.2f}±{hw:>5.2f}     ", end='')
            print()

    # Grouped bar chart: DQN vs best baseline per topology
    fig, axes = plt.subplots(1, 3, figsize=(15, 5))
    for ax, (col, label) in zip(axes, metrics):
        # For each topology, show all AQMs
        x = np.arange(len(topos))
        width = 0.15
        for j, aqm in enumerate(AQM_ORDER):
            means = []
            cis_list = []
            for topo in topos:
                vals = df[(df['topology'] == topo) & (df['queue_disc'] == aqm)][col].dropna().values
                m, hw = ci95(vals)
                means.append(m)
                cis_list.append(hw)
            ax.bar(x + j * width, means, width, yerr=cis_list, capsize=3,
                   label=aqm if ax == axes[0] else "", color=COLORS[aqm],
                   edgecolor='black', linewidth=0.3)
        ax.set_xticks(x + width * 2)
        ax.set_xticklabels(topos, rotation=30, ha='right')
        ax.set_ylabel(label)
        ax.set_title(label)
        ax.grid(axis='y', alpha=0.3)
    axes[0].legend(loc='upper left', fontsize=9)
    fig.suptitle("AQM Performance Across Topologies", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "varied_topology_grouped.png"))
    plt.close()

    # Heatmap: DQN advantage (DQN metric / best-baseline metric) per topology
    fig, axes = plt.subplots(1, 3, figsize=(15, 4))
    for ax, (col, label) in zip(axes, metrics):
        data_matrix = []
        for topo in topos:
            row = []
            for aqm in AQM_ORDER:
                vals = df[(df['topology'] == topo) & (df['queue_disc'] == aqm)][col].dropna().values
                row.append(np.mean(vals) if len(vals) > 0 else np.nan)
            data_matrix.append(row)
        data_matrix = np.array(data_matrix)
        im = ax.imshow(data_matrix, cmap='RdYlGn' if col == 'fairness' else 'RdYlGn_r',
                        aspect='auto')
        ax.set_xticks(range(len(AQM_ORDER)))
        ax.set_xticklabels(AQM_ORDER, rotation=45, ha='right')
        ax.set_yticks(range(len(topos)))
        ax.set_yticklabels(topos)
        ax.set_title(label)
        # Annotate cells
        for i in range(len(topos)):
            for j in range(len(AQM_ORDER)):
                val = data_matrix[i, j]
                if not np.isnan(val):
                    ax.text(j, i, f"{val:.1f}", ha='center', va='center', fontsize=8)
        plt.colorbar(im, ax=ax, shrink=0.8)
    fig.suptitle("AQM Performance Heatmap Across Topologies", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "varied_topology_heatmap.png"))
    plt.close()

    print(f"Varied topology plots saved to {PLOT_DIR}/varied_topology_*.png")


# ============================================================
# 4. QoS-WEIGHTED COMPOSITE SCORE (Path A)
# ============================================================
def compute_qos_score(row):
    """
    Compute a QoS-weighted composite score for a single simulation run.
    Each class is evaluated on what matters MOST for that traffic type:
      - Video: delay-sensitive (lower delay = better)
      - File:  loss-sensitive  (lower loss = better)
      - IoT:   needs minimum throughput guarantee (higher throughput = better)
      - Web:   balanced (delay + loss + throughput)

    Score is 0-100 scale. Higher = better QoS.
    """
    score = 0.0

    # --- Video: delay-focused (weight 0.30) ---
    # Ideal: <50ms delay. Score drops linearly to 0 at 2s.
    vid_delay = row.get('video_delay', row.get('mean_delay_s', 0.5))
    vid_score = max(0, 1.0 - vid_delay / 2.0)
    score += 0.30 * vid_score

    # --- File: loss-focused (weight 0.25) ---
    # Ideal: 0% loss. Score drops linearly to 0 at 50% loss.
    file_loss = row.get('file_loss', 0) / 100.0 if row.get('file_loss', 0) > 1 else row.get('file_loss', 0)
    file_score = max(0, 1.0 - file_loss / 0.50)
    score += 0.25 * file_score

    # --- IoT: throughput-focused (weight 0.25) ---
    # Ideal: all IoT packets delivered. Use IoT throughput if available, else total.
    iot_thr = row.get('iot_throughput_kbps', row.get('total_throughput_kbps', 5000) * 0.3)
    # Normalize: 2000 Kbps is excellent for IoT aggregate
    iot_score = min(1.0, iot_thr / 2000.0)
    score += 0.25 * iot_score

    # --- Web: balanced (weight 0.20) ---
    # Combine delay + loss equally
    web_delay = row.get('web_delay', row.get('mean_delay_s', 0.5))
    web_loss = row.get('web_loss', 0) / 100.0 if row.get('web_loss', 0) > 1 else row.get('web_loss', 0)
    web_delay_score = max(0, 1.0 - web_delay / 2.0)
    web_loss_score = max(0, 1.0 - web_loss / 0.50)
    web_score = 0.5 * web_delay_score + 0.5 * web_loss_score
    score += 0.20 * web_score

    return score * 100  # 0-100 scale


def analyze_qos_score():
    """Compute and compare QoS-weighted composite scores across all experiments."""
    print("\n=== QoS-Weighted Composite Score Analysis (Path A) ===")
    print("Score weights: Video(delay)=30%, File(loss)=25%, IoT(throughput)=25%, Web(balanced)=20%\n")

    datasets = [
        ("multiseed_results.csv", "Multi-Seed (3Mbps)"),
        ("nonstationary_results.csv", "Non-Stationary (60s)"),
        ("congested_comparison_results.csv", "Congested (1Mbps)"),
    ]

    all_scores = {}  # {dataset_label: {aqm: [scores]}}

    for csv_name, label in datasets:
        csv_path = os.path.join(BASE, csv_name)
        if not os.path.exists(csv_path):
            print(f"  [SKIP] {csv_name} not found")
            continue

        df = pd.read_csv(csv_path)
        df['qos_score'] = df.apply(compute_qos_score, axis=1)
        all_scores[label] = {}

        print(f"\n--- {label} ---")
        print(f"  {'AQM':<12}  {'QoS Score':>12}  {'95% CI':>10}  {'vs DQN':>10}")
        print("  " + "-" * 50)

        dqn_scores = df[df['queue_disc'] == 'DQN']['qos_score'].dropna().values

        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm]['qos_score'].dropna().values
            if len(vals) == 0:
                continue
            all_scores[label][aqm] = vals
            m, hw = ci95(vals)
            # Compare to DQN
            if aqm != 'DQN' and len(dqn_scores) >= 2 and len(vals) >= 2:
                _, p = welch_ttest(dqn_scores, vals)
                diff = np.mean(dqn_scores) - m
                sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
                print(f"  {aqm:<12}  {m:>10.1f}  ±{hw:>7.1f}  {diff:>+8.1f} {sig}")
            else:
                print(f"  {aqm:<12}  {m:>10.1f}  ±{hw:>7.1f}       ---")

    # --- QoS Score comparison plot ---
    if not all_scores:
        return

    n_datasets = len(all_scores)
    fig, axes = plt.subplots(1, n_datasets, figsize=(5 * n_datasets, 5), squeeze=False)
    axes = axes.flat

    for ax, (label, aqm_scores) in zip(axes, all_scores.items()):
        means, cis, names = [], [], []
        for aqm in AQM_ORDER:
            if aqm in aqm_scores:
                m, hw = ci95(aqm_scores[aqm])
                means.append(m)
                cis.append(hw)
                names.append(aqm)
        bars = ax.bar(names, means, yerr=cis, capsize=5,
                      color=[COLORS[a] for a in names], edgecolor='black', linewidth=0.5)
        ax.set_ylabel("QoS Score (0-100)")
        ax.set_title(label)
        ax.set_ylim(0, 100)
        ax.grid(axis='y', alpha=0.3)
        # Add value labels on bars
        for bar, m in zip(bars, means):
            ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 1,
                    f'{m:.1f}', ha='center', va='bottom', fontsize=9, fontweight='bold')

    fig.suptitle("QoS-Weighted Composite Score\n(Video=delay, File=loss, IoT=throughput, Web=balanced)",
                 fontsize=13, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "qos_composite_score.png"))
    plt.close()
    print(f"\nQoS score plot saved to {PLOT_DIR}/qos_composite_score.png")


# ============================================================
# MAIN
# ============================================================
if __name__ == "__main__":
    print("=" * 60)
    print("  DQN-AQM Experiment Analysis Suite")
    print("=" * 60)
    analyze_multiseed()
    analyze_nonstationary()
    analyze_varied_topology()
    analyze_qos_score()
    print(f"\nAll plots saved to: {PLOT_DIR}/")
    print("Done!")
