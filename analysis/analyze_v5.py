#!/usr/bin/env python3
"""
v5 Byte-Weighted DQN-AQM Analysis:
  1. Multi-seed statistical testing (mean ± 95% CI, Welch's t-test)
  2. Per-class delay and loss comparison
  3. QoS-weighted composite score
  4. v4 vs v5 DQN comparison (if v4 data available)
All plots saved to plots_v5/ directory.
"""

import os
import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from scipy import stats as sp_stats

# Paths
BASE = os.path.dirname(os.path.abspath(__file__))
PLOT_DIR = os.path.join(BASE, "plots_v5")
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


def compute_qos_score(row):
    """
    QoS-weighted composite score (0-100). Each class evaluated on what matters:
      Video: delay (30%), File: loss (25%), IoT: throughput (25%), Web: balanced (20%)
    """
    score = 0.0

    # Video: delay-focused
    vid_delay = row.get('video_delay', row.get('mean_delay_s', 0.5))
    vid_score = max(0, 1.0 - vid_delay / 2.0)
    score += 0.30 * vid_score

    # File: loss-focused
    file_loss = row.get('file_loss', 0)
    if file_loss > 1:
        file_loss = file_loss / 100.0
    file_score = max(0, 1.0 - file_loss / 0.50)
    score += 0.25 * file_score

    # IoT: throughput-focused
    iot_thr = row.get('iot_tp', row.get('total_throughput_kbps', 5000) * 0.3)
    iot_score = min(1.0, iot_thr / 2000.0)
    score += 0.25 * iot_score

    # Web: balanced (delay + loss)
    web_delay = row.get('web_delay', row.get('mean_delay_s', 0.5))
    web_loss = row.get('web_loss', 0)
    if web_loss > 1:
        web_loss = web_loss / 100.0
    web_delay_score = max(0, 1.0 - web_delay / 2.0)
    web_loss_score = max(0, 1.0 - web_loss / 0.50)
    web_score = 0.5 * web_delay_score + 0.5 * web_loss_score
    score += 0.20 * web_score

    return score * 100


# ============================================================
# 1. MULTI-SEED ANALYSIS (v5)
# ============================================================
def analyze_v5():
    csv_path = os.path.join(BASE, "v5_comparison_results.csv")
    if not os.path.exists(csv_path):
        print("[ERROR] v5_comparison_results.csv not found!")
        return
    print("\n=== v5 Byte-Weighted DQN: Statistical Analysis ===")
    df = pd.read_csv(csv_path)

    # Summary table
    metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
               ('mean_delay_s', 'Mean Delay (s)'),
               ('mean_jitter_s', 'Mean Jitter (s)'),
               ('fairness', 'Fairness Index')]

    print(f"\n{'AQM':<12}", end='')
    for _, label in metrics:
        print(f"  {label:>22}", end='')
    print()
    print("-" * 110)

    for aqm in AQM_ORDER:
        sub = df[df['queue_disc'] == aqm]
        if sub.empty:
            continue
        print(f"{aqm:<12}", end='')
        for col, label in metrics:
            vals = sub[col].dropna().values
            m, hw = ci95(vals)
            print(f"  {m:>10.3f} ± {hw:>6.3f}   ", end='')
        print()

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

    # --- Bar chart with error bars ---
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
    fig.suptitle("v5 Byte-Weighted DQN: Multi-Seed Comparison (mean ± 95% CI)",
                 fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v5_multiseed_bar_ci.png"))
    plt.close()

    # --- Per-class delay ---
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
    fig.suptitle("v5 Per-Class Delay with 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v5_perclass_delay.png"))
    plt.close()

    # --- Per-class loss ---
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
    fig.suptitle("v5 Per-Class Packet Loss with 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v5_perclass_loss.png"))
    plt.close()

    # --- Per-class throughput ---
    class_tp_cols = [('video_tp', 'Video'), ('file_tp', 'File'),
                     ('iot_tp', 'IoT'), ('web_tp', 'Web')]
    fig, axes = plt.subplots(1, 4, figsize=(16, 4), sharey=True)
    for ax, (col, cls_name) in zip(axes, class_tp_cols):
        means, cis = [], []
        for aqm in AQM_ORDER:
            vals = df[df['queue_disc'] == aqm][col].dropna().values
            m, hw = ci95(vals)
            means.append(m)
            cis.append(hw)
        ax.bar(AQM_ORDER, means, yerr=cis, capsize=4,
               color=[COLORS[a] for a in AQM_ORDER], edgecolor='black', linewidth=0.5)
        ax.set_title(f"{cls_name} Throughput")
        ax.grid(axis='y', alpha=0.3)
    axes[0].set_ylabel("Throughput (Kbps)")
    fig.suptitle("v5 Per-Class Throughput with 95% CI", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v5_perclass_throughput.png"))
    plt.close()

    print(f"\nv5 plots saved to {PLOT_DIR}/v5_*.png")
    return df


# ============================================================
# 2. QoS COMPOSITE SCORE (v5)
# ============================================================
def analyze_v5_qos(df):
    if df is None:
        return
    print("\n=== v5 QoS-Weighted Composite Score ===")
    print("Weights: Video(delay)=30%, File(loss)=25%, IoT(throughput)=25%, Web(balanced)=20%\n")

    df['qos_score'] = df.apply(compute_qos_score, axis=1)

    dqn_scores = df[df['queue_disc'] == 'DQN']['qos_score'].dropna().values
    print(f"  {'AQM':<12}  {'QoS Score':>12}  {'95% CI':>10}  {'vs DQN':>10}")
    print("  " + "-" * 50)

    for aqm in AQM_ORDER:
        vals = df[df['queue_disc'] == aqm]['qos_score'].dropna().values
        if len(vals) == 0:
            continue
        m, hw = ci95(vals)
        if aqm != 'DQN' and len(dqn_scores) >= 2 and len(vals) >= 2:
            _, p = welch_ttest(dqn_scores, vals)
            diff = np.mean(dqn_scores) - m
            sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
            print(f"  {aqm:<12}  {m:>10.1f}  ±{hw:>7.1f}  {diff:>+8.1f} {sig}")
        else:
            print(f"  {aqm:<12}  {m:>10.1f}  ±{hw:>7.1f}       ---")

    # QoS bar chart
    fig, ax = plt.subplots(figsize=(7, 5))
    means, cis, names = [], [], []
    for aqm in AQM_ORDER:
        vals = df[df['queue_disc'] == aqm]['qos_score'].dropna().values
        if len(vals) == 0:
            continue
        m, hw = ci95(vals)
        means.append(m)
        cis.append(hw)
        names.append(aqm)
    bars = ax.bar(names, means, yerr=cis, capsize=5,
                  color=[COLORS[a] for a in names], edgecolor='black', linewidth=0.5)
    ax.set_ylabel("QoS Score (0-100)")
    ax.set_ylim(0, 100)
    ax.grid(axis='y', alpha=0.3)
    for bar, m in zip(bars, means):
        ax.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 1,
                f'{m:.1f}', ha='center', va='bottom', fontsize=10, fontweight='bold')
    ax.set_title("v5 QoS-Weighted Composite Score\n(Video=delay, File=loss, IoT=throughput, Web=balanced)",
                 fontsize=12, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v5_qos_composite_score.png"))
    plt.close()
    print(f"\nQoS plot saved to {PLOT_DIR}/v5_qos_composite_score.png")
    return df


# ============================================================
# 3. v4 vs v5 COMPARISON
# ============================================================
def compare_v4_v5(df_v5):
    """Compare v4 (multiseed_results.csv) with v5 for DQN only."""
    v4_path = os.path.join(BASE, "multiseed_results.csv")
    if not os.path.exists(v4_path) or df_v5 is None:
        print("\n[SKIP] v4 vs v5 comparison — v4 data not found")
        return

    print("\n=== v4 vs v5 DQN Comparison ===")
    df_v4 = pd.read_csv(v4_path)

    metrics = [('total_throughput_kbps', 'Throughput (Kbps)'),
               ('mean_delay_s', 'Delay (s)'),
               ('mean_jitter_s', 'Jitter (s)'),
               ('fairness', 'Fairness')]

    dqn_v4 = df_v4[df_v4['queue_disc'] == 'DQN']
    dqn_v5 = df_v5[df_v5['queue_disc'] == 'DQN']

    print(f"\n  {'Metric':<22}  {'v4 (packet)':>16}  {'v5 (byte)':>16}  {'Change':>10}  {'p-val':>8}")
    print("  " + "-" * 80)

    v4_means, v5_means, labels = [], [], []
    for col, label in metrics:
        a = dqn_v4[col].dropna().values
        b = dqn_v5[col].dropna().values
        ma, ha = ci95(a)
        mb, hb = ci95(b)
        _, p = welch_ttest(a, b)
        change = ((mb - ma) / ma * 100) if ma != 0 else 0
        sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
        print(f"  {label:<22}  {ma:>8.3f}±{ha:>5.3f}  {mb:>8.3f}±{hb:>5.3f}  {change:>+8.1f}%  {sig:>5}")
        v4_means.append(ma)
        v5_means.append(mb)
        labels.append(label)

    # Per-class comparison
    class_cols = [('video_delay', 'Video Delay'), ('file_delay', 'File Delay'),
                  ('iot_delay', 'IoT Delay'), ('web_delay', 'Web Delay'),
                  ('video_loss', 'Video Loss'), ('file_loss', 'File Loss'),
                  ('iot_loss', 'IoT Loss'), ('web_loss', 'Web Loss')]
    print(f"\n  {'Per-Class':<22}  {'v4':>16}  {'v5':>16}  {'Change':>10}  {'p-val':>8}")
    print("  " + "-" * 80)
    for col, label in class_cols:
        a = dqn_v4[col].dropna().values
        b = dqn_v5[col].dropna().values
        if len(a) == 0 or len(b) == 0:
            continue
        ma, ha = ci95(a)
        mb, hb = ci95(b)
        _, p = welch_ttest(a, b)
        change = ((mb - ma) / (ma + 0.001) * 100)
        sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
        print(f"  {label:<22}  {ma:>8.3f}±{ha:>5.3f}  {mb:>8.3f}±{hb:>5.3f}  {change:>+8.1f}%  {sig:>5}")

    # QoS comparison
    dqn_v4['qos_score'] = dqn_v4.apply(compute_qos_score, axis=1)
    dqn_v5_qos = df_v5[df_v5['queue_disc'] == 'DQN']
    if 'qos_score' not in dqn_v5_qos.columns:
        dqn_v5_qos = dqn_v5_qos.copy()
        dqn_v5_qos['qos_score'] = dqn_v5_qos.apply(compute_qos_score, axis=1)
    a = dqn_v4['qos_score'].dropna().values
    b = dqn_v5_qos['qos_score'].dropna().values
    ma, ha = ci95(a)
    mb, hb = ci95(b)
    _, p = welch_ttest(a, b)
    change = ((mb - ma) / ma * 100) if ma != 0 else 0
    sig = "***" if p < 0.001 else "**" if p < 0.01 else "*" if p < 0.05 else "ns"
    print(f"\n  {'QoS Score':<22}  {ma:>8.1f}±{ha:>5.1f}  {mb:>8.1f}±{hb:>5.1f}  {change:>+8.1f}%  {sig:>5}")

    # v4 vs v5 grouped bar chart
    fig, axes = plt.subplots(2, 2, figsize=(12, 9))
    all_metrics = metrics
    for ax, (col, label) in zip(axes.flat, all_metrics):
        v4_vals, v5_vals = [], []
        v4_cis, v5_cis = [], []
        for aqm in AQM_ORDER:
            a = df_v4[df_v4['queue_disc'] == aqm][col].dropna().values
            b = df_v5[df_v5['queue_disc'] == aqm][col].dropna().values
            ma, ha = ci95(a) if len(a) > 0 else (0, 0)
            mb, hb = ci95(b) if len(b) > 0 else (0, 0)
            v4_vals.append(ma)
            v5_vals.append(mb)
            v4_cis.append(ha)
            v5_cis.append(hb)
        x = np.arange(len(AQM_ORDER))
        w = 0.35
        ax.bar(x - w/2, v4_vals, w, yerr=v4_cis, capsize=4,
               label='v4 (packet)', color='#3498db', alpha=0.8, edgecolor='black', linewidth=0.5)
        ax.bar(x + w/2, v5_vals, w, yerr=v5_cis, capsize=4,
               label='v5 (byte)', color='#e74c3c', alpha=0.8, edgecolor='black', linewidth=0.5)
        ax.set_xticks(x)
        ax.set_xticklabels(AQM_ORDER)
        ax.set_ylabel(label)
        ax.set_title(label)
        ax.legend(fontsize=9)
        ax.grid(axis='y', alpha=0.3)
    fig.suptitle("v4 (Packet-Count) vs v5 (Byte-Weighted) Comparison", fontsize=14, fontweight='bold')
    plt.tight_layout()
    plt.savefig(os.path.join(PLOT_DIR, "v4_vs_v5_comparison.png"))
    plt.close()
    print(f"\nv4 vs v5 plot saved to {PLOT_DIR}/v4_vs_v5_comparison.png")


# ============================================================
# MAIN
# ============================================================
if __name__ == "__main__":
    print("=" * 60)
    print("  v5 Byte-Weighted DQN-AQM Analysis")
    print("=" * 60)
    df = analyze_v5()
    if df is not None:
        df = analyze_v5_qos(df)
        compare_v4_v5(df)
    print(f"\nAll plots saved to: {PLOT_DIR}/")
    print("Done!")
