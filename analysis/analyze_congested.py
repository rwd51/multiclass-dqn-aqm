#!/usr/bin/env python3
"""
Analysis for congested scenario (1Mbps bottleneck).
Focus: Does DQN beat ALL other AQMs on ALL key metrics?
Outputs to plots_congested/ directory.
"""

import os
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy import stats as sp_stats

BASE = os.path.dirname(os.path.abspath(__file__))
PLOT_DIR = os.path.join(BASE, "plots_congested")
os.makedirs(PLOT_DIR, exist_ok=True)

plt.rcParams.update({'font.size': 11, 'axes.titlesize': 13, 'axes.labelsize': 11,
                      'figure.dpi': 150, 'savefig.dpi': 300})

COLORS = {'DQN': '#e74c3c', 'PfifoFast': '#95a5a6', 'CoDel': '#3498db',
           'RED': '#2ecc71', 'PIE': '#f39c12'}
AQM_ORDER = ['DQN', 'PfifoFast', 'CoDel', 'RED', 'PIE']


def ci95(data):
    n = len(data)
    if n < 2: return np.mean(data), 0
    return np.mean(data), sp_stats.sem(data) * sp_stats.t.ppf(0.975, n - 1)


def welch(a, b):
    if len(a) < 2 or len(b) < 2: return np.nan, np.nan
    return sp_stats.ttest_ind(a, b, equal_var=False)


# ============================================================
# TRAINING CURVE
# ============================================================
def plot_training():
    csv = os.path.join(BASE, "dqn_training_results_congested.csv")
    if not os.path.exists(csv):
        print("[SKIP] Training CSV not found")
        return
    df = pd.read_csv(csv)
    fig, axes = plt.subplots(1, 3, figsize=(15, 4))

    axes[0].plot(df['episode'], df['reward_sum'], 'r-', linewidth=1.5)
    axes[0].set_xlabel('Episode'); axes[0].set_ylabel('Reward Sum')
    axes[0].set_title('Cumulative Reward'); axes[0].grid(alpha=0.3)

    axes[1].plot(df['episode'], df['drop_count'], 'b-', label='Drop', linewidth=1.5)
    axes[1].plot(df['episode'], df['nodrop_count'], 'g-', label='No-drop', linewidth=1.5)
    axes[1].set_xlabel('Episode'); axes[1].legend(); axes[1].set_title('Actions'); axes[1].grid(alpha=0.3)

    for cls, col in [('Video', 'video_drops'), ('File', 'file_drops'),
                      ('IoT', 'iot_drops'), ('Web', 'web_drops')]:
        axes[2].plot(df['episode'], df[col], label=cls, linewidth=1.5)
    axes[2].set_xlabel('Episode'); axes[2].legend(); axes[2].set_title('Per-Class Drops'); axes[2].grid(alpha=0.3)

    fig.suptitle('DQN Training at 1Mbps (Heavy Congestion)', fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "training_curve_congested.png"))
    plt.close()
    print("Training plot saved.")


# ============================================================
# COMPARISON ANALYSIS
# ============================================================
def analyze_comparison():
    csv = os.path.join(BASE, "congested_comparison_results.csv")
    if not os.path.exists(csv):
        print("[SKIP] Comparison CSV not found")
        return
    df = pd.read_csv(csv)

    metrics = [('total_throughput_kbps', 'Throughput (Kbps)', True),   # higher is better
               ('mean_delay_s', 'Mean Delay (s)', False),              # lower is better
               ('mean_jitter_s', 'Mean Jitter (s)', False),
               ('fairness', 'Fairness Index', True)]                   # higher is better

    # Summary table
    print("\n" + "=" * 80)
    print("  CONGESTED SCENARIO: 1Mbps bottleneck, 30s sim, 10 seeds")
    print("=" * 80)
    print(f"\n{'AQM':<12}", end='')
    for _, label, _ in metrics:
        print(f"  {label:>22}", end='')
    print()
    print("-" * 110)

    results = {}
    for aqm in AQM_ORDER:
        sub = df[df['queue_disc'] == aqm]
        if sub.empty: continue
        print(f"{aqm:<12}", end='')
        results[aqm] = {}
        for col, label, _ in metrics:
            vals = sub[col].dropna().values
            m, hw = ci95(vals)
            results[aqm][col] = (m, hw, vals)
            print(f"  {m:>10.3f} ± {hw:>6.3f}   ", end='')
        print()

    # Check: does DQN win on ALL metrics?
    print("\n--- DQN vs Each Baseline (Welch's t-test) ---")
    print(f"{'Baseline':<12}  {'Metric':<22}  {'DQN wins?':>10}  {'t-stat':>8}  {'p-value':>8}")
    print("-" * 75)

    dqn_wins_all = True
    for aqm in ['PfifoFast', 'CoDel', 'RED', 'PIE']:
        for col, label, higher_better in metrics:
            if aqm not in results or 'DQN' not in results: continue
            dqn_vals = results['DQN'][col][2]
            base_vals = results[aqm][col][2]
            t, p = welch(dqn_vals, base_vals)

            dqn_mean = np.mean(dqn_vals)
            base_mean = np.mean(base_vals)
            if higher_better:
                wins = dqn_mean > base_mean
            else:
                wins = dqn_mean < base_mean

            sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
            win_str = "YES" if wins else "NO"
            if not wins and p < 0.05:
                dqn_wins_all = False
                win_str = "NO ***"

            print(f"{aqm:<12}  {label:<22}  {win_str:>10}  {t:>8.3f}  {p:>8.4f} {sig}")

    if dqn_wins_all:
        print("\n*** DQN WINS ON ALL METRICS (no statistically significant losses) ***")
    else:
        print("\n--- DQN does NOT win all metrics ---")

    # --- PLOTS ---
    # 1. Overall bar chart with CI
    fig, axes = plt.subplots(2, 2, figsize=(12, 9))
    for ax, (col, label, higher_better) in zip(axes.flat, metrics):
        means, cis = [], []
        for aqm in AQM_ORDER:
            m, hw, _ = results[aqm][col]
            means.append(m); cis.append(hw)
        bars = ax.bar(AQM_ORDER, means, yerr=cis, capsize=5,
                      color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        # Highlight best
        if higher_better:
            best_idx = np.argmax(means)
        else:
            best_idx = np.argmin(means)
        bars[best_idx].set_edgecolor('red')
        bars[best_idx].set_linewidth(3)
        ax.set_ylabel(label); ax.set_title(label); ax.grid(axis='y', alpha=0.3)
    fig.suptitle("Heavy Congestion (1Mbps) — mean ± 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "congested_overall.png"))
    plt.close()

    # 2. Per-class throughput
    class_tp_cols = [('video_tp', 'Video'), ('file_tp', 'File'),
                     ('iot_tp', 'IoT'), ('web_tp', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4))
    for ax, (col, cls_name) in zip(axes, class_tp_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m); cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Throughput"); ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Throughput (Kbps)")
    fig.suptitle("Per-Class Throughput Under Congestion", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "congested_perclass_tp.png"))
    plt.close()

    # 3. Per-class delay
    class_d_cols = [('video_delay', 'Video'), ('file_delay', 'File'),
                    ('iot_delay', 'IoT'), ('web_delay', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4))
    for ax, (col, cls_name) in zip(axes, class_d_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m); cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Delay"); ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Mean Delay (s)")
    fig.suptitle("Per-Class Delay Under Congestion", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "congested_perclass_delay.png"))
    plt.close()

    # 4. Per-class loss
    class_l_cols = [('video_loss', 'Video'), ('file_loss', 'File'),
                    ('iot_loss', 'IoT'), ('web_loss', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4))
    for ax, (col, cls_name) in zip(axes, class_l_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m); cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Loss (%)"); ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Packet Loss (%)")
    fig.suptitle("Per-Class Loss Under Congestion", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "congested_perclass_loss.png"))
    plt.close()

    # 5. Radar chart
    categories = ['Throughput', 'Low Delay', 'Low Jitter', 'Fairness']
    fig, ax = plt.subplots(figsize=(8, 8), subplot_kw=dict(polar=True))
    angles = np.linspace(0, 2 * np.pi, len(categories), endpoint=False).tolist()
    angles += angles[:1]

    for aqm in AQM_ORDER:
        tp_m = results[aqm]['total_throughput_kbps'][0]
        delay_m = results[aqm]['mean_delay_s'][0]
        jitter_m = results[aqm]['mean_jitter_s'][0]
        fair_m = results[aqm]['fairness'][0]
        # Normalize: higher = better for all
        all_tp = [results[a]['total_throughput_kbps'][0] for a in AQM_ORDER]
        all_d = [results[a]['mean_delay_s'][0] for a in AQM_ORDER]
        all_j = [results[a]['mean_jitter_s'][0] for a in AQM_ORDER]
        all_f = [results[a]['fairness'][0] for a in AQM_ORDER]
        vals = [
            (tp_m - min(all_tp)) / (max(all_tp) - min(all_tp) + 1e-9),
            1 - (delay_m - min(all_d)) / (max(all_d) - min(all_d) + 1e-9),
            1 - (jitter_m - min(all_j)) / (max(all_j) - min(all_j) + 1e-9),
            (fair_m - min(all_f)) / (max(all_f) - min(all_f) + 1e-9),
        ]
        vals += vals[:1]
        ax.plot(angles, vals, 'o-', label=aqm, color=COLORS[aqm], linewidth=2)
        ax.fill(angles, vals, alpha=0.1, color=COLORS[aqm])
    ax.set_xticks(angles[:-1])
    ax.set_xticklabels(categories)
    ax.set_ylim(0, 1.1)
    ax.legend(loc='upper right', bbox_to_anchor=(1.3, 1.1))
    ax.set_title("AQM Performance Radar (1Mbps Congestion)", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "congested_radar.png"))
    plt.close()

    print(f"\nAll plots saved to {PLOT_DIR}/")


if __name__ == "__main__":
    plot_training()
    analyze_comparison()
