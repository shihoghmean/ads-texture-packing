"""生成 ADS Project 6 (Texture Packing) 四大核心基准实验族数据。

所有随机输入使用固定种子 20261130，输出到仓库根的 data/ 目录（不入库、不进提交包），
任意机器运行本脚本均可逐字节复现报告中的全部测试输入。

用法（在仓库根执行）：
    python code/tools/gen_cases.py
"""
import os
import random

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA_DIR = os.path.join(ROOT, "data")


def write_case(subdir, name, strip_w, rects, header_comment=""):
    out_dir = os.path.join(DATA_DIR, subdir)
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, name + ".in")
    assert strip_w > 0 and len(rects) > 0
    for w, h in rects:
        assert 1 <= w <= strip_w and h >= 1, f"invalid rect ({w},{h}) for W={strip_w} in {name}"
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        if header_comment:
            f.write(f"# {header_comment}\n")
        f.write(f"{len(rects)} {strip_w}\n")
        for w, h in rects:
            f.write(f"{w} {h}\n")
    return path


def gen_zero_waste_rects(strip_w, target_h, n, rng):
    """递归断头台切分：从完整 W x target_h 画布切出恰好 n 个矩形，精确已知 OPT = target_h。"""
    pieces = [(strip_w, target_h)]
    while len(pieces) < n:
        k = min(len(pieces), 16)
        best_i = -1
        best_score = -1
        for _ in range(k):
            idx = rng.randrange(len(pieces))
            w, h = pieces[idx]
            if w <= 1 and h <= 1:
                continue
            sc = w * h * rng.randint(500, 1500)
            if sc > best_score:
                best_score = sc
                best_i = idx
        if best_i == -1:
            for idx, (w, h) in enumerate(pieces):
                if w > 1 or h > 1:
                    best_i = idx
                    break
        if best_i == -1:
            break
        w, h = pieces[best_i]
        pieces[best_i] = pieces[-1]
        pieces.pop()

        can_v, can_h = w >= 2, h >= 2
        cut_v = (rng.random() < w / (w + h)) if (can_v and can_h) else can_v
        if cut_v:
            lo = max(1, int(w * 0.2))
            hi = min(w - 1, max(lo, int(w * 0.8)))
            cut = rng.randint(lo, hi)
            pieces.append((cut, h))
            pieces.append((w - cut, h))
        else:
            lo = max(1, int(h * 0.2))
            hi = min(h - 1, max(lo, int(h * 0.8)))
            cut = rng.randint(lo, hi)
            pieces.append((w, cut))
            pieces.append((w, h - cut))

    rng.shuffle(pieces)
    return pieces


def gen_suite_scale(rng):
    """实验族 A：规模扩展（N=10..10000，每档 5 种子，W=1000）+ 跨规模零浪费精确 OPT。"""
    strip_w = 1000
    for n in [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000]:
        for s in range(5):
            rects = [(rng.randint(10, 350), rng.randint(10, 350)) for _ in range(n)]
            write_case("scale", f"S_n{n}_s{s}", strip_w, rects, f"scale N={n} seed={s}")

    for n, target_h in [(10, 400), (50, 800), (200, 1500), (1000, 4000), (5000, 12000), (10000, 20000)]:
        for s in range(3):
            rects = gen_zero_waste_rects(1000, target_h, n, rng)
            write_case("scale", f"ZW_n{n}_s{s}", 1000, rects, f"exact OPT={target_h}")

    # 可视化专用小实例（N=48 零浪费，精确 OPT=120）
    vis_rects = gen_zero_waste_rects(100, 120, 48, rng)
    write_case("scale", "VIS_zerowaste_n48", 100, vis_rects, "exact OPT=120")


def gen_suite_dist(rng):
    """实验族 B：固定 N=2000，对比 6 种典型宽高分布（含幂律图集、2 的幂对齐/失配与双峰）。"""
    n = 2000
    pow2 = [16, 16, 16, 32, 32, 32, 64, 64, 128, 128, 256, 512]
    for s in range(5):
        write_case("dist", f"D1_uniform_small_s{s}", 1024, [(rng.randint(16, 256), rng.randint(16, 256)) for _ in range(n)])
        write_case("dist", f"D2_uniform_full_s{s}", 1024, [(rng.randint(16, 1024), rng.randint(16, 1024)) for _ in range(n)])

        r3 = []
        for _ in range(n):
            u = rng.random()
            if u < 0.05:
                r3.append((rng.randint(256, 768), rng.randint(256, 768)))
            elif u < 0.25:
                r3.append((rng.randint(64, 256), rng.randint(64, 256)))
            else:
                r3.append((rng.randint(8, 64), rng.randint(8, 64)))
        rng.shuffle(r3)
        write_case("dist", f"D3_powerlaw_s{s}", 1024, r3)

        r4 = [(rng.choice(pow2), rng.choice(pow2)) for _ in range(n)]
        write_case("dist", f"D4_pow2_1024_s{s}", 1024, r4)
        write_case("dist", f"D5_pow2_1000_s{s}", 1000, r4)

        r6 = [
            (rng.randint(380, 680), rng.randint(200, 420)) if rng.random() < 0.20 else (rng.randint(12, 72), rng.randint(12, 72))
            for _ in range(n)
        ]
        rng.shuffle(r6)
        write_case("dist", f"D6_bimodal_s{s}", 1024, r6)


def gen_suite_width_ratio(rng):
    """实验族 C：相对宽度比 w/W 六档扫描（N=1000, W=1000, h~U[40,200]）。"""
    n, strip_w = 1000, 1000
    bands = [
        ("W1_tiny_002_012", 20, 120),
        ("W2_narrow_012_025", 120, 250),
        ("W3_subthird_025_033", 250, 333),
        ("W4_third_034_049", 340, 490),
        ("W5_half_051_065", 510, 650),
        ("W6_straddle_035_065", 350, 650),
    ]
    for name, wlo, whi in bands:
        for s in range(5):
            rects = [(rng.randint(wlo, whi), rng.randint(40, 200)) for _ in range(n)]
            write_case("width_ratio", f"{name}_s{s}", strip_w, rects)


def gen_suite_shape_corr(rng):
    """实验族 D：长宽比、宽高相关性与高度方差三因子控制实验（N=1000, W=1000）。"""
    n, strip_w = 1000, 1000
    for s in range(5):
        write_case("shape_corr", f"AR1_wide_short_s{s}", strip_w, [(rng.randint(250, 650), rng.randint(15, 45)) for _ in range(n)])
        write_case("shape_corr", f"AR2_square_s{s}", strip_w, [(rng.randint(80, 220), rng.randint(80, 220)) for _ in range(n)])
        write_case("shape_corr", f"AR3_narrow_tall_s{s}", strip_w, [(rng.randint(15, 55), rng.randint(250, 650)) for _ in range(n)])

        c_pos, c_ind, c_neg = [], [], []
        for _ in range(n):
            u = rng.random()
            c_pos.append((max(40, min(480, int(40 + u * 420 + rng.randint(-15, 15)))),
                          max(40, min(480, int(40 + u * 420 + rng.randint(-15, 15))))))
            c_ind.append((rng.randint(40, 480), rng.randint(40, 480)))
            u2 = rng.random()
            c_neg.append((max(40, min(480, int(40 + u2 * 420 + rng.randint(-15, 15)))),
                          max(40, min(480, int(40 + (1.0 - u2) * 420 + rng.randint(-15, 15))))))
        write_case("shape_corr", f"COR1_pos_s{s}", strip_w, c_pos)
        write_case("shape_corr", f"COR2_indep_s{s}", strip_w, c_ind)
        write_case("shape_corr", f"COR3_neg_s{s}", strip_w, c_neg)

        write_case("shape_corr", f"HV1_const_h_s{s}", strip_w, [(rng.randint(50, 400), 100) for _ in range(n)])
        write_case("shape_corr", f"HV2_mid_var_s{s}", strip_w, [(rng.randint(50, 400), rng.randint(40, 160)) for _ in range(n)])
        hv3 = [(rng.randint(50, 400), rng.randint(1200, 2500) if i < 20 else rng.randint(20, 80)) for i in range(n)]
        rng.shuffle(hv3)
        write_case("shape_corr", f"HV3_extreme_h_s{s}", strip_w, hv3)


def main():
    rng = random.Random(20261130)
    gen_suite_scale(rng)
    gen_suite_dist(rng)
    gen_suite_width_ratio(rng)
    gen_suite_shape_corr(rng)
    print(f"已生成四大实验族输入到: {DATA_DIR}")


if __name__ == "__main__":
    main()
