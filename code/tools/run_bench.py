"""批量运行全部五大基准实验族与消融实验，并将原始 CSV 写入 documents/results/。

每个实验族单独产出一个 CSV 文件，便于画图脚本与报告表格直接按原始数据核对；
同时导出可视化案例（VIS_zerowaste_n48.in）在四个代表算法上的真实 2D 装箱坐标。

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
    "ops", "raises", "fallback", "chosen",
]


def run_one(case_path, algo_group, repeat):
    cmd = [EXE, "bench", case_path, algo_group, str(repeat), "--csv"]
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        print(f"[ERROR] cmd failed: {' '.join(cmd)}", file=sys.stderr)
        print(proc.stderr, file=sys.stderr)
        sys.exit(1)
    rows = []
    for line in proc.stdout.strip().splitlines():
        if not line.strip():
            continue
        rows.append(line.strip().split(","))
    return rows


def run_suite(csv_name, tasks):
    os.makedirs(RES_DIR, exist_ok=True)
    out_path = os.path.join(RES_DIR, csv_name)
    all_rows = []
    for rel_path, algo_group, repeat in tasks:
        full_path = os.path.join(DATA_DIR, rel_path)
        rows = run_one(full_path, algo_group, repeat)
        all_rows.extend(rows)
    with open(out_path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(HEADER)
        w.writerows(all_rows)
    print(f"-> saved {out_path} ({len(all_rows)} rows)")


def export_visual_layouts():
    vis_dir = os.path.join(RES_DIR, "vis")
    os.makedirs(vis_dir, exist_ok=True)
    case_path = os.path.join(DATA_DIR, "exact_adv", "VIS_zerowaste_n48.in")
    for algo in ["nfdh", "ffdh", "sleator", "cas"]:
        out_csv = os.path.join(vis_dir, f"layout_{algo}.csv")
        cmd = [EXE, "solve", case_path, algo, "--export", out_csv]
        proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
        if proc.returncode != 0:
            print(f"[ERROR] export failed: {' '.join(cmd)}", file=sys.stderr)
            print(proc.stderr, file=sys.stderr)
            sys.exit(1)
        print(f"  vis [{algo}]: {proc.stdout.strip()}")


def main():
    if not os.path.exists(EXE):
        print(f"[ERROR] 找不到可执行文件: {EXE}，请先构建项目", file=sys.stderr)
        sys.exit(1)

    print("=== Suite A: scale (N=10..10000, 5 seeds each) ===")
    scale_tasks = []
    # 小规模拉高 repeat 以压低 Windows 1 ms clock() 滴答截断误差
    rep_fast = {10: 8000, 20: 5000, 50: 2500, 100: 1200, 200: 600, 500: 200, 1000: 80, 2000: 40, 5000: 15, 10000: 10}
    rep_sky = {10: 5000, 20: 3000, 50: 1200, 100: 500, 200: 200, 500: 60, 1000: 25, 2000: 12, 5000: 5, 10000: 3}
    for n in [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000]:
        for s in range(5):
            scale_tasks.append((f"scale/S_n{n}_s{s}.in", "fast", rep_fast[n]))
            scale_tasks.append((f"scale/S_n{n}_s{s}.in", "skyline_bl", rep_sky[n]))
    run_suite("scale.csv", scale_tasks)

    print("=== Suite B: dist (7 distributions x 5 seeds, N=2000) ===")
    dist_names = [
        "D1_uniform_small", "D2_uniform_full", "D3_powerlaw_atlas",
        "D4_pow2_aligned", "D5_pow2_misaligned", "D6_bimodal", "D7_zero_waste",
    ]
    dist_tasks = []
    for d in dist_names:
        for s in range(5):
            dist_tasks.append((f"dist/{d}_s{s}.in", "fast", 5))
            dist_tasks.append((f"dist/{d}_s{s}.in", "skyline_bl", 2))
    run_suite("dist.csv", dist_tasks)

    print("=== Suite C: width_ratio (7 bands x 5 seeds, N=1000) ===")
    wr_names = [
        "W1_tiny_002_012", "W2_narrow_012_025", "W3_subthird_025_033",
        "W4_third_trap_034_049", "W5_half_cliff_051_065",
        "W6_straddle_035_065", "W7_verywide_070_095",
    ]
    wr_tasks = []
    for w in wr_names:
        for s in range(5):
            wr_tasks.append((f"width_ratio/{w}_s{s}.in", "main", 5))
    run_suite("width_ratio.csv", wr_tasks)

    print("=== Suite D: shape_corr (9 regimes x 5 seeds, N=1000) ===")
    sc_names = [
        "AR1_wide_short", "AR2_square", "AR3_narrow_tall",
        "COR1_pos", "COR2_indep", "COR3_neg",
        "HV1_const_h", "HV2_mid_var", "HV3_extreme_h",
    ]
    sc_tasks = []
    for sc in sc_names:
        for s in range(5):
            sc_tasks.append((f"shape_corr/{sc}_s{s}.in", "main", 5))
    run_suite("shape_corr.csv", sc_tasks)

    print("=== Suite E: exact_adv (zero-waste scale + 4 adversarial traps) ===")
    ea_tasks = []
    for n in [10, 50, 200, 1000, 5000, 10000]:
        rf = 100 if n <= 200 else (15 if n <= 1000 else 3)
        rs = 50 if n <= 200 else (5 if n <= 1000 else 1)
        for s in range(3):
            ea_tasks.append((f"exact_adv/ZW_n{n}_s{s}.in", "fast", rf))
            ea_tasks.append((f"exact_adv/ZW_n{n}_s{s}.in", "skyline_bl", rs))
    for adv in ["ADV1_triplet_34", "ADV2_large_hmax", "ADV3_nfdh_killer", "ADV4_staircase_mix"]:
        ea_tasks.append((f"exact_adv/{adv}.in", "all", 10))
    for n in [500, 1000, 2000, 5000, 10000]:
        rf = 40 if n <= 1000 else (15 if n <= 2000 else 5)
        rs = 10 if n <= 1000 else (3 if n <= 2000 else 1)
        ea_tasks.append((f"exact_adv/HR_n{n}.in", "fast", rf))
        ea_tasks.append((f"exact_adv/HR_n{n}.in", "skyline_bl", rs))
    run_suite("exact_adv.csv", ea_tasks)

    print("=== Suite F: ablation (VF-Wide-Left vs VF-Wide vs VF-Tall vs CAS) ===")
    ab_tasks = []
    for d in dist_names:
        for s in range(5):
            ab_tasks.append((f"dist/{d}_s{s}.in", "ablation", 3))
    for sc in sc_names:
        for s in range(5):
            ab_tasks.append((f"shape_corr/{sc}_s{s}.in", "ablation", 3))
    for adv in ["ADV1_triplet_34", "ADV2_large_hmax", "ADV3_nfdh_killer", "ADV4_staircase_mix"]:
        ab_tasks.append((f"exact_adv/{adv}.in", "ablation", 5))
    run_suite("ablation.csv", ab_tasks)

    print("=== Exporting 2D visual layouts ===")
    export_visual_layouts()

    print("全部基准实验与布局导出完成。")


if __name__ == "__main__":
    main()
