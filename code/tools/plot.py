"""读取 documents/results/ 下的四份基准 CSV 与二维布局坐标，绘制报告使用的三张高清统计图。

输出目录：documents/results/figures/
  - fig1_scale.png    运行时间随输入规模 N（10--10000）变化与近似比收敛曲线
  - fig2_factors.png  影响近似比的三类核心因子（相对宽度、宽高分布/对齐、长宽比/相关性/高度方差）
  - fig3_visual.png   同一零浪费实例（N=48, OPT=120）在四种算法下的实际二维排布对比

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

plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False
plt.rcParams["axes.edgecolor"] = "#333333"
plt.rcParams["axes.linewidth"] = 0.9
plt.rcParams["grid.color"] = "#D8DCE3"
plt.rcParams["grid.linestyle"] = "--"
plt.rcParams["grid.linewidth"] = 0.6

ALGO_STYLE = {
    "nfdh":    {"label": "NFDH",       "color": "#9E9E9E", "marker": "x", "ls": ":"},
    "ffdh":    {"label": "FFDH",       "color": "#4C72B0", "marker": "s", "ls": "-."},
    "bfdh":    {"label": "BFDH",       "color": "#55A868", "marker": "d", "ls": "-."},
    "sleator": {"label": "Sleator",    "color": "#DD8452", "marker": "^", "ls": "--"},
    "cas":     {"label": "CAS (本文)", "color": "#1B4F72", "marker": "o", "ls": "-"},
}


def load_csv(name):
    rows = []
    with open(os.path.join(RES_DIR, name), "r", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            r["n"] = int(r["n"])
            r["ratio_area"] = float(r["ratio_area"])
            r["ratio_lb"] = float(r["ratio_lb"])
            r["total_ms"] = float(r["total_ms"])
            rows.append(r)
    return rows


def avg_by(rows, key_fn, field):
    b = defaultdict(list)
    for r in rows:
        b[key_fn(r)].append(r[field])
    return {k: sum(v) / len(v) for k, v in b.items()}


def plot_fig1_scale():
    rows = load_csv("scale.csv")
    s_rows = [r for r in rows if r["case"].startswith("S_")]
    zw_rows = [r for r in rows if r["case"].startswith("ZW_")]

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11.4, 4.3), dpi=300)

    # (a) 运行时间 vs 输入规模 N（双对数）
    ns = sorted({r["n"] for r in s_rows})
    ms_avg = avg_by(s_rows, lambda r: (r["algo"], r["n"]), "total_ms")
    for algo in ["nfdh", "ffdh", "bfdh", "sleator", "cas"]:
        st = ALGO_STYLE[algo]
        ys = [max(ms_avg[(algo, n)], 1e-4) for n in ns]
        ax1.plot(ns, ys, label=st["label"], color=st["color"], marker=st["marker"],
                 linestyle=st["ls"], linewidth=2.2 if algo == "cas" else 1.6, markersize=5.2)
    ax1.set_xscale("log")
    ax1.set_yscale("log")
    ax1.set_xlabel("输入矩形数 N（W=1000，对数坐标）", fontsize=9.8)
    ax1.set_ylabel("单次平均耗时 (ms，对数坐标)", fontsize=9.8)
    ax1.set_title("(a) 运行时间随输入规模 N 的变化", fontsize=10.5, fontweight="bold")
    ax1.grid(True, which="major", alpha=0.8)
    ax1.legend(fontsize=8.4, frameon=True, framealpha=0.95, loc="upper left")

    # (b) 近似比随规模 N 收敛（含零浪费精确 OPT）
    rl_avg = avg_by(s_rows, lambda r: (r["algo"], r["n"]), "ratio_lb")
    for algo in ["nfdh", "ffdh", "sleator", "cas"]:
        st = ALGO_STYLE[algo]
        ax2.plot(ns, [rl_avg[(algo, n)] for n in ns], label=st["label"], color=st["color"],
                 marker=st["marker"], linestyle=st["ls"], linewidth=2.2 if algo == "cas" else 1.5, markersize=5.2)
    zw_ns = sorted({r["n"] for r in zw_rows})
    zw_avg = avg_by(zw_rows, lambda r: (r["algo"], r["n"]), "ratio_lb")
    ax2.plot(zw_ns, [zw_avg[("cas", n)] for n in zw_ns], label="CAS (零浪费精确OPT)",
             color="#0E6251", marker="*", linestyle="--", linewidth=1.8, markersize=6.8)
    ax2.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax2.set_xscale("log")
    ax2.set_ylim(0.97, 1.52)
    ax2.set_xlabel("输入矩形数 N（对数坐标）", fontsize=9.8)
    ax2.set_ylabel("近似比上界 H / LB（零浪费为精确 H/OPT）", fontsize=9.4)
    ax2.set_title("(b) 近似比随规模 N 的收敛趋势", fontsize=10.5, fontweight="bold")
    ax2.grid(True, alpha=0.8)
    ax2.legend(fontsize=7.8, frameon=True, framealpha=0.95, loc="upper right", ncol=2)

    fig.tight_layout(pad=1.3)
    out = os.path.join(FIG_DIR, "fig1_scale.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def plot_fig2_factors():
    wr_rows = load_csv("width_ratio.csv")
    dist_rows = load_csv("dist.csv")
    sc_rows = load_csv("shape_corr.csv")

    fig, axes = plt.subplots(1, 3, figsize=(13.2, 4.3), dpi=300)

    # (a) 相对宽度比 w/W
    ax = axes[0]
    bands = [
        ("W1_tiny_002_012", ".02-.12"),
        ("W2_narrow_012_025", ".12-.25"),
        ("W3_subthird_025_033", ".25-.33"),
        ("W4_third_034_049", ".34-.49"),
        ("W5_half_051_065", ".51-.65"),
        ("W6_straddle_035_065", ".35-.65"),
    ]
    wr_lb = avg_by(wr_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    wr_ar = avg_by(wr_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_area")
    xs = np.arange(len(bands))
    for algo in ["nfdh", "ffdh", "sleator", "cas"]:
        st = ALGO_STYLE[algo]
        ax.plot(xs, [wr_lb[(algo, b)] for b, _ in bands], label=st["label"], color=st["color"],
                marker=st["marker"], linestyle=st["ls"], linewidth=2.1 if algo == "cas" else 1.5, markersize=5.0)
    ax.plot(xs, [wr_ar[("cas", b)] for b, _ in bands], label="CAS (纯面积比)",
            color="#7D3C98", marker="P", linestyle=":", linewidth=1.7, markersize=5.5)
    ax.set_xticks(xs)
    ax.set_xticklabels([lbl for _, lbl in bands], fontsize=8.0)
    ax.set_ylim(0.95, 1.98)
    ax.set_xlabel("相对宽度区间 w / W", fontsize=9.2)
    ax.set_ylabel("高度比值", fontsize=9.2)
    ax.set_title("(a) 相对宽度与 1/3、1/2 临界", fontsize=10.0, fontweight="bold")
    ax.grid(True, alpha=0.8)
    ax.legend(fontsize=7.3, frameon=True, framealpha=0.95, loc="upper left", ncol=2)

    # (b) 宽高分布与 W 对齐
    ax = axes[1]
    dists = [
        ("D1_uniform_small", "均匀\n中小"),
        ("D2_uniform_full", "均匀\n全幅"),
        ("D3_powerlaw", "幂律\n重尾"),
        ("D4_pow2_1024", "2的幂\n1024"),
        ("D5_pow2_1000", "2的幂\n1000"),
        ("D6_bimodal", "双峰"),
    ]
    d_avg = avg_by(dist_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    x = np.arange(len(dists))
    bw = 0.19
    for idx, algo in enumerate(["nfdh", "ffdh", "sleator", "cas"]):
        st = ALGO_STYLE[algo]
        ax.bar(x + (idx - 1.5) * bw, [d_avg[(algo, d)] for d, _ in dists], bw,
               label=st["label"], color=st["color"], edgecolor="#222222", linewidth=0.45)
    ax.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax.set_xticks(x)
    ax.set_xticklabels([lbl for _, lbl in dists], fontsize=8.0)
    ax.set_ylim(0.95, 1.76)
    ax.set_ylabel("平均 H / LB", fontsize=9.2)
    ax.set_title("(b) 宽高分布与条带宽度对齐", fontsize=10.0, fontweight="bold")
    ax.grid(True, axis="y", alpha=0.8)
    ax.legend(fontsize=7.4, frameon=True, framealpha=0.95, loc="upper left", ncol=2)

    # (c) 长宽比、相关性与高度方差
    ax = axes[2]
    regimes = [
        ("AR1_wide_short", "宽扁"),
        ("AR3_narrow_tall", "窄高"),
        ("COR1_pos", "正相"),
        ("COR3_neg", "负相"),
        ("HV1_const_h", "等高"),
        ("HV3_extreme_h", "极高"),
    ]
    sc_avg = avg_by(sc_rows, lambda r: (r["algo"], r["case"].rsplit("_s", 1)[0]), "ratio_lb")
    x2 = np.arange(len(regimes))
    for idx, algo in enumerate(["nfdh", "ffdh", "sleator", "cas"]):
        st = ALGO_STYLE[algo]
        ax.bar(x2 + (idx - 1.5) * bw, [sc_avg[(algo, g)] for g, _ in regimes], bw,
               label=st["label"], color=st["color"], edgecolor="#222222", linewidth=0.45)
    ax.axvline(1.5, color="#888888", linestyle="--", linewidth=0.8)
    ax.axvline(3.5, color="#888888", linestyle="--", linewidth=0.8)
    ax.axhline(1.0, color="#666666", linestyle=":", linewidth=0.8)
    ax.set_xticks(x2)
    ax.set_xticklabels([lbl for _, lbl in regimes], fontsize=8.2)
    ax.set_ylim(0.95, 1.72)
    ax.set_ylabel("平均 H / LB", fontsize=9.2)
    ax.set_title("(c) 长宽比 | 相关性 | 高度方差", fontsize=10.0, fontweight="bold")
    ax.grid(True, axis="y", alpha=0.8)
    ax.legend(fontsize=7.4, frameon=True, framealpha=0.95, loc="upper right", ncol=2)

    fig.tight_layout(pad=1.15)
    out = os.path.join(FIG_DIR, "fig2_factors.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def plot_fig3_visual():
    algos = [("nfdh", "NFDH"), ("ffdh", "FFDH"), ("sleator", "Sleator"), ("cas", "CAS (本文)")]
    layouts = {}
    max_h, strip_w, opt_h = 0, 100, 120
    for key, _ in algos:
        rects = []
        with open(os.path.join(VIS_DIR, f"layout_{key}.csv"), "r", encoding="utf-8") as f:
            for r in csv.DictReader(f):
                rects.append((int(r["id"]), int(r["x"]), int(r["y"]), int(r["w"]), int(r["h"])))
                strip_w = int(r["strip_w"])
                max_h = max(max_h, int(r["total_h"]))
        layouts[key] = rects

    cmap = plt.get_cmap("tab20")
    fig, axes = plt.subplots(1, 4, figsize=(11.6, 4.3), dpi=300, sharey=True)
    for ax, (key, title) in zip(axes, algos):
        rects = layouts[key]
        h_tot = max(y + h for _, _, y, _, h in rects)
        ax.add_patch(Rectangle((0, 0), strip_w, h_tot, facecolor="#F2F3F5", edgecolor="#555555", lw=0.8, zorder=1))
        for rid, x, y, w, h in rects:
            ax.add_patch(Rectangle((x, y), w, h, facecolor=cmap(rid % 20), alpha=0.82, edgecolor="#222222", linewidth=0.55, zorder=2))
        ax.axhline(opt_h, color="#C0392B", linestyle="--", linewidth=1.1, zorder=4)
        ax.axhline(h_tot, color="#1B4F72", linestyle="-", linewidth=1.1, zorder=4)
        if key == "sleator":
            ax.axvline(strip_w / 2.0, color="#666666", linestyle=":", linewidth=0.9, zorder=3)
        ax.set_xlim(0, strip_w)
        ax.set_ylim(0, max_h * 1.07)
        ax.set_title(f"{title}\nH={h_tot} ({h_tot / opt_h:.3f}×OPT)", fontsize=9.6, fontweight="bold")
        ax.set_xlabel("X (W=100)", fontsize=8.6)
        ax.tick_params(labelsize=8.0)

    axes[0].set_ylabel("打包高度 Y（红虚线为精确 OPT=120）", fontsize=9.3)
    fig.tight_layout(pad=0.95)
    out = os.path.join(FIG_DIR, "fig3_visual.png")
    fig.savefig(out, dpi=300, bbox_inches="tight")
    plt.close(fig)
    print(f"-> saved {out}")


def main():
    os.makedirs(FIG_DIR, exist_ok=True)
    plot_fig1_scale()
    plot_fig2_factors()
    plot_fig3_visual()
    print("全部三张统计图已生成。")


if __name__ == "__main__":
    main()
