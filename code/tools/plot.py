"""读取 documents/results/ 下的基准 CSV 与二维装箱坐标，绘制报告第 3、4 章使用的四张高清学术图。

输出目录：documents/results/figures/
  - fig1_runtime_scale.png   运行时间随规模 N（10 到 10000）变化及高分辨率宽条带二次分化
  - fig2_packing_visual.png  同一零浪费实例（N=48, OPT=120）下 4 种算法的真实 2D 装箱效果图对比
  - fig3_factors_ratio.png   影响近似比的四大类核心因子（规模、相对宽度、分布/对齐、形状/相关性/方差）
  - fig4_bonus_ablation.png  Bonus 对抗陷阱全景对比与 CAS 内部消融（贴高墙 + 双策略互补）

用法（在仓库根执行）：
    python code/tools/plot.py
"""
import csv
import os
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RES_DIR = os.path.join(ROOT, "documents", "results")
FIG_DIR = os.path.join(RES_DIR, "figures")
VIS_DIR = os.path.join(RES_DIR, "vis")

# 学术风格全局排版参数（沿用课程报告视觉规范）
plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False
plt.rcParams["axes.edgecolor"] = "#333333"
plt.rcParams["axes.linewidth"] = 0.9
plt.rcParams["grid.color"] = "#D8DCE3"
plt.rcParams["grid.linestyle"] = "--"
plt.rcParams["grid.linewidth"] = 0.6

ALGO_STYLE = {
    "nfdh":       {"label": "NFDH",        "color": "#9E9E9E", "marker": "x", "ls": ":"},
    "ffdh":       {"label": "FFDH (SegT)", "color": "#4C72B0", "marker": "s", "ls": "-."},
    "bfdh":       {"label": "BFDH (BST)",  "color": "#55A868", "marker": "d", "ls": "-."},
    "sleator":    {"label": "Sleator",     "color": "#DD8452", "marker": "^", "ls": "--"},
    "skyline_bl": {"label": "Skyline-BL",  "color": "#C44E52", "marker": "v", "ls": "-"},
    "cas":        {"label": "CAS (本文)",  "color": "#1B4F72", "marker": "o", "ls": "-"},
}


def load_csv(name):
    path = os.path.join(RES_DIR, name)
    rows = []
    with open(path, "r", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            r["n"] = int(r["n"])
            r["strip_w"] = int(r["strip_w"])
            r["height"] = int(r["height"])
            r["lb"] = int(r["lb"])
            r["ratio_area"] = float(r["ratio_area"])
            r["ratio_lb"] = float(r["ratio_lb"])
            r["total_ms"] = float(r["total_ms"])
            r["sort_ms"] = float(r["sort_ms"])
            r["solve_ms"] = float(r["solve_ms"])
            r["ops"] = int(r["ops"])
            r["raises"] = int(r["raises"])
            r["fallback"] = int(r["fallback"])
            rows.append(r)
    return rows


def avg_by_key(rows, key_fn, field):
    buckets = defaultdict(list)
    for r in rows:
        buckets[key_fn(r)].append(r[field])
    return {k: sum(v) / len(v) for k, v in buckets.items()}


def plot_fig1_runtime():
    scale_rows = load_csv("scale.csv")
    ea_rows = load_csv("exact_adv.csv")
    hr_rows = [r for r in ea_rows if r["case"].startswith("HR_")]

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.6, 4.4), dpi=300)

    # (a) 常规条带 W=1000，规模 N=10..10000（双对数）
    ns = sorted({r["n"] for r in scale_rows})
    avg_ms = avg_by_key(scale_rows, lambda r: (r["algo"], r["n"]), "total_ms")
    for algo in ["nfdh", "ffdh", "bfdh", "sleator", "skyline_bl", "cas"]:
        st = ALGO_STYLE[algo]
        ys = [max(avg_ms[(algo, n)], 1e-4) for n in ns]
        lw = 2.3 if algo == "cas" else 1.6
        ax1.plot(ns, ys, label=st["label"], color=st["color"], marker=st["marker"],
                 linestyle=st["ls"], linewidth=lw, markersize=5.2)

    ax1.set_xscale("log")
    ax1.set_yscale("log")
    ax1.set_xlabel("输入矩形数 N（W=1000，对数坐标）", fontsize=9.8)
    ax1.set_ylabel("单次平均总耗时 (ms，对数坐标)", fontsize=9.8)
    ax1.set_title("(a) 常规条带（W=1000）耗时随规模变化", fontsize=10.5, fontweight="bold")
    ax1.grid(True, which="major", alpha=0.8)
    ax1.legend(fontsize=8.2, frameon=True, framealpha=0.94, loc="upper left", ncol=2)

    # (b) 高分辨率宽条带 W=50000，暴露 Skyline-BL 的 O(N*S) 二次退化
    hr_ns = sorted({r["n"] for r in hr_rows})
    hr_ms = {(r["algo"], r["n"]): r["total_ms"] for r in hr_rows}
    for algo in ["nfdh", "ffdh", "bfdh", "sleator", "skyline_bl", "cas"]:
        st = ALGO_STYLE[algo]
        ys = [hr_ms[(algo, n)] for n in hr_ns]
        lw = 2.3 if algo in ("cas", "skyline_bl") else 1.5
        ax2.plot([n / 1000.0 for n in hr_ns], ys, label=st["label"], color=st["color"],
                 marker=st["marker"], linestyle=st["ls"], linewidth=lw, markersize=5.5)

    # 标注 N=10000 处 Skyline-BL 与 CAS 的差距（错开坐标避免文本框重叠）
    if ("skyline_bl", 10000) in hr_ms and ("cas", 10000) in hr_ms:
        t_sky = hr_ms[("skyline_bl", 10000)]
        t_cas = hr_ms[("cas", 10000)]
        ax2.annotate(
            f"Skyline-BL: {t_sky:.1f} ms\n({t_sky / max(t_cas, 0.1):.1f}× CAS)",
            xy=(10.0, t_sky), xytext=(4.3, t_sky * 0.88),
            arrowprops=dict(arrowstyle="->", color="#C44E52", lw=1.2),
            fontsize=8.4, color="#8E2428",
            bbox=dict(boxstyle="round,pad=0.26", fc="#FFF5F5", ec="#C44E52", lw=0.8),
        )
        ax2.annotate(
            f"CAS: {t_cas:.1f} ms\nO(N log N) 与 W 无关",
            xy=(10.0, t_cas), xytext=(5.6, t_cas + (t_sky - t_cas) * 0.36),
            arrowprops=dict(arrowstyle="->", color="#1B4F72", lw=1.2),
            fontsize=8.4, color="#143B56",
            bbox=dict(boxstyle="round,pad=0.26", fc="#F0F6FB", ec="#1B4F72", lw=0.8),
        )
        ax2.set_ylim(-1.0, t_sky * 1.12)

    ax2.set_xlabel(r"输入矩形数 $N$（千，$\times 10^3$；$W=50\,000$）", fontsize=9.8)
    ax2.set_ylabel("单次平均总耗时 (ms)", fontsize=9.8)
    ax2.set_title("(b) 高分辨率宽条带下的复杂度分化（O(N*S) vs O(N log N)）", fontsize=10.2, fontweight="bold")
    ax2.grid(True, alpha=0.8)
    ax2.legend(fontsize=8.0, frameon=True, framealpha=0.94, loc="upper left")

    fig.tight_layout(pad=1.3)
    out = os.path.join(FIG_DIR, "fig1_runtime_scale.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def plot_fig2_visual():
    algos = [
        ("nfdh", "NFDH"),
        ("ffdh", "FFDH"),
        ("sleator", "Sleator"),
        ("cas", "CAS (本文)"),
    ]
    layouts = {}
    max_h = 0
    strip_w = 100
    opt_h = 120
    for key, _ in algos:
        path = os.path.join(VIS_DIR, f"layout_{key}.csv")
        rects = []
        with open(path, "r", encoding="utf-8") as f:
            for r in csv.DictReader(f):
                rects.append((int(r["id"]), int(r["x"]), int(r["y"]), int(r["w"]), int(r["h"])))
                strip_w = int(r["strip_w"])
                max_h = max(max_h, int(r["total_h"]))
        layouts[key] = rects

    # 统一柔和色板：相同 id 的矩形在四张图里颜色一致，方便肉眼追踪位置迁移
    cmap = plt.get_cmap("tab20")
    fig, axes = plt.subplots(1, 4, figsize=(11.8, 4.6), dpi=300, sharey=True)
    y_lim = max_h * 1.07

    for ax, (key, title) in zip(axes, algos):
        rects = layouts[key]
        h_tot = max(y + h for _, _, y, _, h in rects)
        # 浅灰背景凸显未利用空隙
        ax.add_patch(Rectangle((0, 0), strip_w, h_tot, facecolor="#F2F3F5", edgecolor="#555555", lw=0.8, zorder=1))
        for rid, x, y, w, h in rects:
            col = cmap(rid % 20)
            ax.add_patch(
                Rectangle((x, y), w, h, facecolor=col, alpha=0.82, edgecolor="#222222", linewidth=0.55, zorder=2)
            )
        ax.axhline(opt_h, color="#C0392B", linestyle="--", linewidth=1.1, zorder=4)
        ax.axhline(h_tot, color="#1B4F72", linestyle="-", linewidth=1.1, zorder=4)
        if key == "sleator":
            ax.axvline(strip_w / 2.0, color="#666666", linestyle=":", linewidth=0.9, zorder=3)
        ax.set_xlim(0, strip_w)
        ax.set_ylim(0, y_lim)
        ax.set_title(f"{title}\nH={h_tot} ({h_tot / opt_h:.3f}×OPT)", fontsize=9.8, fontweight="bold")
        ax.set_xlabel("X (W=100)", fontsize=8.8)
        ax.tick_params(labelsize=8.2)

    axes[0].set_ylabel("打包高度 Y（红虚线为精确 OPT=120）", fontsize=9.5)
    fig.suptitle("同一零浪费纹理实例（N=48, W=100, OPT=120）在四种算法下的实际二维排布", fontsize=11, fontweight="bold", y=1.01)
    fig.tight_layout(pad=1.0)
    out = os.path.join(FIG_DIR, "fig2_packing_visual.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def plot_fig3_factors():
    scale_rows = load_csv("scale.csv")
    dist_rows = load_csv("dist.csv")
    wr_rows = load_csv("width_ratio.csv")
    sc_rows = load_csv("shape_corr.csv")
    ea_rows = load_csv("exact_adv.csv")
    zw_rows = [r for r in ea_rows if r["case"].startswith("ZW_")]

    fig, axes = plt.subplots(2, 2, figsize=(11.8, 8.6), dpi=300)

    # (a) 规模 N 对近似比的影响（scale H/LB + 零浪费精确 H/OPT）
    ax = axes[0, 0]
    ns = sorted({r["n"] for r in scale_rows})
    s_avg = avg_by_key(scale_rows, lambda r: (r["algo"], r["n"]), "ratio_lb")
    for algo in ["nfdh", "ffdh", "sleator", "skyline_bl", "cas"]:
        st = ALGO_STYLE[algo]
        ys = [s_avg[(algo, n)] for n in ns]
        lw = 2.2 if algo == "cas" else 1.5
        ax.plot(ns, ys, label=st["label"], color=st["color"], marker=st["marker"],
                linestyle=st["ls"], linewidth=lw, markersize=5.0)
    zw_ns = sorted({r["n"] for r in zw_rows})
    zw_avg = avg_by_key(zw_rows, lambda r: (r["algo"], r["n"]), "ratio_lb")
    ax.plot(zw_ns, [zw_avg[("cas", n)] for n in zw_ns], label="CAS (零浪费精确OPT)",
            color="#0E6251", marker="*", linestyle="--", linewidth=1.8, markersize=6.8)
    ax.axhline(1.0, color="#666666", linestyle=":", linewidth=0.9)
    ax.set_xscale("log")
    ax.set_ylim(0.97, 1.54)
    ax.set_xlabel("输入矩形数 N（对数坐标）", fontsize=9.4)
    ax.set_ylabel("近似比上界 H / LB（零浪费为精确 H/OPT）", fontsize=9.2)
    ax.set_title("(a) 规模 N 收敛效应（N=10 至 10,000）", fontsize=10.2, fontweight="bold")
    ax.grid(True, alpha=0.8)
    ax.legend(fontsize=7.6, frameon=True, framealpha=0.95, loc="upper right", ncol=2)

    # (b) 相对宽度比 w/W 扫描：1/3 陷阱与 1/2 断崖（对比 H/LB 与 H/LB_area）
    ax = axes[0, 1]
    bands = [
        ("W1_tiny_002_012", ".02-.12"),
        ("W2_narrow_012_025", ".12-.25"),
        ("W3_subthird_025_033", ".25-.33"),
        ("W4_third_trap_034_049", ".34-.49"),
        ("W5_half_cliff_051_065", ".51-.65"),
        ("W6_straddle_035_065", ".35-.65"),
        ("W7_verywide_070_095", ".70-.95"),
    ]
    wr_lb = avg_by_key(wr_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    wr_ar = avg_by_key(wr_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_area")
    xs = np.arange(len(bands))
    for algo in ["nfdh", "ffdh", "sleator", "skyline_bl", "cas"]:
        st = ALGO_STYLE[algo]
        ys = [wr_lb[(algo, b)] for b, _ in bands]
        lw = 2.2 if algo == "cas" else 1.5
        ax.plot(xs, ys, label=st["label"] + " (H/LB)", color=st["color"], marker=st["marker"],
                linestyle=st["ls"], linewidth=lw, markersize=5.2)
    ax.plot(xs, [wr_ar[("cas", b)] for b, _ in bands], label="CAS (纯面积 H/LB_area)",
            color="#7D3C98", marker="P", linestyle=":", linewidth=1.8, markersize=6.0)
    ax.set_xticks(xs)
    ax.set_xticklabels([lbl for _, lbl in bands], fontsize=8.4)
    ax.set_xlabel("矩形相对宽度区间 w / W（N=1000）", fontsize=9.4)
    ax.set_ylabel("高度比值", fontsize=9.4)
    ax.set_title("(b) 相对宽度比：1/3 拼配区与 1/2 宽件断崖", fontsize=10.2, fontweight="bold")
    ax.set_ylim(0.95, 2.52)
    ax.grid(True, alpha=0.8)
    ax.legend(fontsize=7.4, frameon=True, framealpha=0.95, loc="upper left", ncol=2)

    # (c) 7 种典型分布对比（柱状图）
    ax = axes[1, 0]
    dists = [
        ("D1_uniform_small", "均匀\n中小"),
        ("D2_uniform_full", "均匀\n全幅"),
        ("D3_powerlaw_atlas", "幂律\n图集"),
        ("D4_pow2_aligned", "2的幂\nW=1024"),
        ("D5_pow2_misaligned", "2的幂\nW=1000"),
        ("D6_bimodal", "双峰\n混排"),
        ("D7_zero_waste", "零浪费\n精确OPT"),
    ]
    d_avg = avg_by_key(dist_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    bar_algos = ["nfdh", "ffdh", "sleator", "skyline_bl", "cas"]
    x = np.arange(len(dists))
    bw = 0.16
    for idx, algo in enumerate(bar_algos):
        st = ALGO_STYLE[algo]
        vals = [d_avg[(algo, d)] for d, _ in dists]
        ax.bar(x + (idx - 2.0) * bw, vals, bw, label=st["label"], color=st["color"], edgecolor="#222222", linewidth=0.45)
    ax.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax.set_xticks(x)
    ax.set_xticklabels([lbl for _, lbl in dists], fontsize=8.3)
    ax.set_ylim(0.95, 1.72)
    ax.set_ylabel("平均近似比上界 H / LB", fontsize=9.4)
    ax.set_title("(c) 宽高分布与条带宽度对齐效应（N=2000）", fontsize=10.2, fontweight="bold")
    ax.grid(True, axis="y", alpha=0.8)
    ax.legend(fontsize=7.6, frameon=True, framealpha=0.94, loc="upper left", ncol=3)

    # (d) 长宽比、宽高相关性与高度方差三因子对比
    ax = axes[1, 1]
    regimes = [
        ("AR1_wide_short", "宽扁"),
        ("AR2_square", "近方"),
        ("AR3_narrow_tall", "窄高"),
        ("COR1_pos", "正相关"),
        ("COR2_indep", "独立"),
        ("COR3_neg", "负相关"),
        ("HV1_const_h", "等高"),
        ("HV2_mid_var", "中方差"),
        ("HV3_extreme_h", "极端高"),
    ]
    sc_avg = avg_by_key(sc_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    bar_algos2 = ["nfdh", "ffdh", "skyline_bl", "cas"]
    x2 = np.arange(len(regimes))
    bw2 = 0.19
    for idx, algo in enumerate(bar_algos2):
        st = ALGO_STYLE[algo]
        vals = [sc_avg[(algo, g)] for g, _ in regimes]
        ax.bar(x2 + (idx - 1.5) * bw2, vals, bw2, label=st["label"], color=st["color"], edgecolor="#222222", linewidth=0.45)
    ax.axvline(2.5, color="#888888", linestyle="--", linewidth=0.8)
    ax.axvline(5.5, color="#888888", linestyle="--", linewidth=0.8)
    ax.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax.set_xticks(x2)
    ax.set_xticklabels([lbl for _, lbl in regimes], fontsize=8.3)
    ax.set_ylim(0.95, 1.92)
    ax.set_ylabel("平均近似比上界 H / LB", fontsize=9.4)
    ax.set_title("(d) 长宽比 | 宽高相关性 | 高度方差（N=1000）", fontsize=10.2, fontweight="bold")
    ax.grid(True, axis="y", alpha=0.8)
    ax.legend(fontsize=7.8, frameon=True, framealpha=0.94, loc="upper right", ncol=2)

    fig.tight_layout(pad=1.35)
    out = os.path.join(FIG_DIR, "fig3_factors_ratio.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def plot_fig4_bonus_ablation():
    ea_rows = load_csv("exact_adv.csv")
    ab_rows = load_csv("ablation.csv")

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.8, 4.5), dpi=300)

    # (a) 四类构造对抗陷阱上的 6 算法对比（Bonus 对照）
    adv_cases = [
        ("ADV1_triplet_34", "ADV1\n1/3 拼配"),
        ("ADV2_large_hmax", "ADV2\n巨高+h_max"),
        ("ADV3_nfdh_killer", "ADV3\n交替封层"),
        ("ADV4_staircase_mix", "ADV4\n异质阶梯"),
    ]
    adv_map = {(r["algo"], r["case"].replace(".in", "")): r["ratio_lb"] for r in ea_rows if r["case"].startswith("ADV")}
    algos = ["nfdh", "ffdh", "bfdh", "sleator", "skyline_bl", "cas"]
    x = np.arange(len(adv_cases))
    bw = 0.13
    for idx, algo in enumerate(algos):
        st = ALGO_STYLE[algo]
        vals = [adv_map[(algo, c)] for c, _ in adv_cases]
        ax1.bar(x + (idx - 2.5) * bw, vals, bw, label=st["label"], color=st["color"], edgecolor="#222222", linewidth=0.45)

    ax1.axhline(1.7, color="#4C72B0", linestyle="--", linewidth=0.9, alpha=0.8)
    ax1.text(3.38, 1.715, "1.7", fontsize=7.8, color="#4C72B0", ha="right")
    ax1.axhline(2.0, color="#C44E52", linestyle="--", linewidth=0.9, alpha=0.8)
    ax1.text(3.38, 2.015, "2.0", fontsize=7.8, color="#C44E52", ha="right")
    ax1.set_xticks(x)
    ax1.set_xticklabels([lbl for _, lbl in adv_cases], fontsize=8.8)
    ax1.set_ylim(0.92, 2.38)
    ax1.set_ylabel("近似比上界 H / LB（ADV1/2 为精确 H/OPT）", fontsize=9.2)
    ax1.set_title("(a) 对抗与退化陷阱：CAS 与已知条带算法对比", fontsize=10.2, fontweight="bold")
    ax1.grid(True, axis="y", alpha=0.8)
    ax1.legend(fontsize=7.6, frameon=True, framealpha=0.95, loc="upper right", ncol=3)

    # (b) CAS 内部消融：贴高墙对齐 + VF-Wide / VF-Tall 双策略互补
    ab_groups = [
        ("ADV4_staircase_mix", "ADV4\n阶梯"),
        ("D2_uniform_full", "均匀\n全幅"),
        ("D3_powerlaw_atlas", "幂律\n图集"),
        ("D6_bimodal", "双峰\n混排"),
        ("COR3_neg", "负相关"),
        ("AR3_narrow_tall", "窄高"),
        ("HV3_extreme_h", "极端\n高方差"),
        ("D7_zero_waste", "零浪费"),
    ]
    def ab_key(r):
        c = r["case"].replace(".in", "")
        grp = c.rsplit("_s", 1)[0] if "_s" in c and not c.startswith("ADV") else c
        return (r["algo"], grp)

    ab_avg = avg_by_key(ab_rows, ab_key, "ratio_lb")
    ab_styles = [
        ("vf_wide_left", "VF-Wide (左对齐)", "#A6BDD7"),
        ("vf_wide",      "VF-Wide (贴高墙)", "#3690C0"),
        ("vf_tall",      "VF-Tall (贴高墙)", "#E67E22"),
        ("cas",          "CAS (双策略认证)", "#1B4F72"),
    ]
    x2 = np.arange(len(ab_groups))
    bw2 = 0.19
    for idx, (algo, lbl, col) in enumerate(ab_styles):
        vals = [ab_avg[(algo, g)] for g, _ in ab_groups]
        ax2.bar(x2 + (idx - 1.5) * bw2, vals, bw2, label=lbl, color=col, edgecolor="#222222", linewidth=0.45)

    ax2.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax2.set_xticks(x2)
    ax2.set_xticklabels([lbl for _, lbl in ab_groups], fontsize=8.3)
    ax2.set_ylim(0.97, 1.22)
    ax2.set_ylabel("平均近似比上界 H / LB", fontsize=9.4)
    ax2.set_title("(b) CAS 消融：贴高墙对齐与宽/高双策略互补", fontsize=10.2, fontweight="bold")
    ax2.grid(True, axis="y", alpha=0.8)
    ax2.legend(fontsize=7.8, frameon=True, framealpha=0.94, loc="upper right", ncol=2)

    fig.tight_layout(pad=1.3)
    out = os.path.join(FIG_DIR, "fig4_bonus_ablation.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def main():
    os.makedirs(FIG_DIR, exist_ok=True)
    plot_fig1_runtime()
    plot_fig2_visual()
    plot_fig3_factors()
    plot_fig4_bonus_ablation()
    print("全部四张统计图已生成。")


if __name__ == "__main__":
    main()
