"""批量运行四大基准实验族并将原始 CSV 写入 documents/results/，同时导出 N=48 可视化坐标。

用法（在仓库根执行）：
    python code/tools/run_bench.py
"""
import csv
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE = os.path.join(ROOT, "build", "packer.exe")
DATA_DIR = os.path.join(ROOT, "data")
RES_DIR = os.path.join(ROOT, "documents", "results")

HEADER = [
    "algo", "case", "n", "strip_w", "height",
    "lb_area", "lb_hmax", "lb_wide", "lb",
    "ratio_area", "ratio_lb", "repeat",
    "sort_ms", "solve_ms", "total_ms",
    "ops", "shelves", "fallback", "chosen",
]


def run_one(case_path, algo_group, repeat):
    cmd = [EXE, "bench", case_path, algo_group, str(repeat), "--csv"]
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        print(f"[ERROR] cmd failed: {' '.join(cmd)}", file=sys.stderr)
        print(proc.stderr, file=sys.stderr)
        sys.exit(1)
    return [line.strip().split(",") for line in proc.stdout.strip().splitlines() if line.strip()]


def run_suite(csv_name, tasks):
    os.makedirs(RES_DIR, exist_ok=True)
    out_path = os.path.join(RES_DIR, csv_name)
    all_rows = []
    for rel_path, algo_group, repeat in tasks:
        all_rows.extend(run_one(os.path.join(DATA_DIR, rel_path), algo_group, repeat))
    with open(out_path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(HEADER)
        w.writerows(all_rows)
    print(f"-> saved {out_path} ({len(all_rows)} rows)")


def export_visual_layouts():
    vis_dir = os.path.join(RES_DIR, "vis")
    os.makedirs(vis_dir, exist_ok=True)
    case_path = os.path.join(DATA_DIR, "scale", "VIS_zerowaste_n48.in")
    for algo in ["nfdh", "ffdh", "sleator", "cas"]:
        out_csv = os.path.join(vis_dir, f"layout_{algo}.csv")
        proc = subprocess.run([EXE, "solve", case_path, algo, "--export", out_csv], capture_output=True, text=True, check=False)
        if proc.returncode != 0:
            print(proc.stderr, file=sys.stderr)
            sys.exit(1)
        print(f"  vis [{algo}]: {proc.stdout.strip()}")


def main():
    if not os.path.exists(EXE):
        print(f"[ERROR] 找不到可执行文件: {EXE}", file=sys.stderr)
        sys.exit(1)

    print("=== Suite A: scale (N=10..10000 + zero-waste exact OPT) ===")
    rep = {10: 8000, 20: 5000, 50: 2500, 100: 1200, 200: 600, 500: 200, 1000: 80, 2000: 40, 5000: 15, 10000: 10}
    scale_tasks = [(f"scale/S_n{n}_s{s}.in", "all", rep[n]) for n in rep for s in range(5)]
    zw_rep = {10: 200, 50: 100, 200: 50, 1000: 15, 5000: 5, 10000: 3}
    scale_tasks += [(f"scale/ZW_n{n}_s{s}.in", "all", zw_rep[n]) for n in zw_rep for s in range(3)]
    run_suite("scale.csv", scale_tasks)

    print("=== Suite B: dist (6 distributions x 5 seeds, N=2000) ===")
    dists = ["D1_uniform_small", "D2_uniform_full", "D3_powerlaw", "D4_pow2_1024", "D5_pow2_1000", "D6_bimodal"]
    run_suite("dist.csv", [(f"dist/{d}_s{s}.in", "all", 5) for d in dists for s in range(5)])

    print("=== Suite C: width_ratio (6 bands x 5 seeds, N=1000) ===")
    wrs = ["W1_tiny_002_012", "W2_narrow_012_025", "W3_subthird_025_033", "W4_third_034_049", "W5_half_051_065", "W6_straddle_035_065"]
    run_suite("width_ratio.csv", [(f"width_ratio/{w}_s{s}.in", "all", 5) for w in wrs for s in range(5)])

    print("=== Suite D: shape_corr (9 regimes x 5 seeds, N=1000) ===")
    scs = ["AR1_wide_short", "AR2_square", "AR3_narrow_tall", "COR1_pos", "COR2_indep", "COR3_neg", "HV1_const_h", "HV2_mid_var", "HV3_extreme_h"]
    run_suite("shape_corr.csv", [(f"shape_corr/{sc}_s{s}.in", "all", 5) for sc in scs for s in range(5)])

    print("=== Exporting 2D visual layouts ===")
    export_visual_layouts()
    print("全部基准实验完成。")


if __name__ == "__main__":
    main()
