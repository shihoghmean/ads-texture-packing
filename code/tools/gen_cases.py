"""生成 ADS Project 6 (Texture Packing) 五大基准实验族数据与可视化实例。

所有随机输入使用固定种子 20261130，输出到仓库根的 data/ 目录（不入库、不进提交包），
任意机器运行本脚本均可逐字节复现报告第 3、4 章的全部测试输入。

用法（在仓库根执行）：
    python code/tools/gen_cases.py
"""
import math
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
        # 从前 8 个面积较大的候选中加随机扰动抽取待切块，兼顾 O(n log n) 速度与尺寸多样性
        # 用随机抽样 16 个块取面积较大者，可在 N=10000 时极快生成且分布自然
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
            # 退化兜底：顺序找第一块可切块
            for idx, (w, h) in enumerate(pieces):
                if w > 1 or h > 1:
                    best_i = idx
                    break
        if best_i == -1:
            break
        w, h = pieces[best_i]
        pieces[best_i] = pieces[-1]
        pieces.pop()

        can_v = w >= 2
        can_h = h >= 2
        if can_v and can_h:
            # 略倾向切较长边，防止产生过多 1px 极端细丝，同时保留丰富长宽比
            p_vert = w / (w + h)
            cut_v = rng.random() < p_vert
        else:
            cut_v = can_v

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
    """实验族 A：规模扩展（N 从 10 到 10000，每档 5 个独立实例，W=1000，均匀 U[10,350]）。"""
    strip_w = 1000
    sizes = [10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000]
    for n in sizes:
        for s in range(5):
            rects = [(rng.randint(10, 350), rng.randint(10, 350)) for _ in range(n)]
            write_case("scale", f"S_n{n}_s{s}", strip_w, rects, f"scale N={n} seed={s}")


def gen_suite_dist(rng):
    """实验族 B：固定 N=2000，对比 7 种典型宽高分布（含真实图集幂律、2 的幂对齐/失配与零浪费）。"""
    n = 2000
    pow2_choices = [16, 16, 16, 32, 32, 32, 64, 64, 128, 128, 256, 512]
    for s in range(5):
        # D1: 均匀中小矩形
        r1 = [(rng.randint(16, 256), rng.randint(16, 256)) for _ in range(n)]
        write_case("dist", f"D1_uniform_small_s{s}", 1024, r1)

        # D2: 均匀全幅（近半数宽 > W/2）
        r2 = [(rng.randint(16, 1024), rng.randint(16, 1024)) for _ in range(n)]
        write_case("dist", f"D2_uniform_full_s{s}", 1024, r2)

        # D3: 幂律/重尾纹理图集（5% 大图 + 20% 中图 + 75% 小图标）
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
        write_case("dist", f"D3_powerlaw_atlas_s{s}", 1024, r3)

        # D4: 2 的幂次贴图 + 2 的幂次条带宽度 W=1024（对齐）
        r4 = [(rng.choice(pow2_choices), rng.choice(pow2_choices)) for _ in range(n)]
        write_case("dist", f"D4_pow2_aligned_s{s}", 1024, r4)

        # D5: 同款 2 的幂次贴图 + 非 2 的幂次条带宽度 W=1000（失配，隔离 W 对齐因子）
        write_case("dist", f"D5_pow2_misaligned_s{s}", 1000, r4)

        # D6: 双峰分布（20% 大块 + 80% 小碎片）
        r6 = []
        for _ in range(n):
            if rng.random() < 0.20:
                r6.append((rng.randint(380, 680), rng.randint(200, 420)))
            else:
                r6.append((rng.randint(12, 72), rng.randint(12, 72)))
        rng.shuffle(r6)
        write_case("dist", f"D6_bimodal_s{s}", 1024, r6)

        # D7: 递归切分零浪费（精确已知 OPT = 6000）
        r7 = gen_zero_waste_rects(1024, 6000, n, rng)
        write_case("dist", f"D7_zero_waste_s{s}", 1024, r7, "exact OPT=6000")


def gen_suite_width_ratio(rng):
    """实验族 C：相对宽度比 w/W 扫描（N=1000, W=1000, h~U[40,200]），重点观测 1/3 与 1/2 断崖。"""
    n = 1000
    strip_w = 1000
    bands = [
        ("W1_tiny_002_012", 20, 120),
        ("W2_narrow_012_025", 120, 250),
        ("W3_subthird_025_033", 250, 333),
        ("W4_third_trap_034_049", 340, 490),
        ("W5_half_cliff_051_065", 510, 650),
        ("W6_straddle_035_065", 350, 650),
        ("W7_verywide_070_095", 700, 950),
    ]
    for name, wlo, whi in bands:
        for s in range(5):
            rects = [(rng.randint(wlo, whi), rng.randint(40, 200)) for _ in range(n)]
            write_case("width_ratio", f"{name}_s{s}", strip_w, rects)


def gen_suite_shape_corr(rng):
    """实验族 D：长宽比、宽高相关性与高度方差三因子控制实验（N=1000, W=1000）。"""
    n = 1000
    strip_w = 1000
    for s in range(5):
        # 1. 长宽比（3 档）
        ar1 = [(rng.randint(250, 650), rng.randint(15, 45)) for _ in range(n)]
        ar2 = [(rng.randint(80, 220), rng.randint(80, 220)) for _ in range(n)]
        ar3 = [(rng.randint(15, 55), rng.randint(250, 650)) for _ in range(n)]
        write_case("shape_corr", f"AR1_wide_short_s{s}", strip_w, ar1)
        write_case("shape_corr", f"AR2_square_s{s}", strip_w, ar2)
        write_case("shape_corr", f"AR3_narrow_tall_s{s}", strip_w, ar3)

        # 2. 宽高相关性（3 档，固定边缘范围 w,h in [40, 480]）
        c_pos, c_ind, c_neg = [], [], []
        for _ in range(n):
            u = rng.random()
            w_p = int(40 + u * 420 + rng.randint(-15, 15))
            h_p = int(40 + u * 420 + rng.randint(-15, 15))
            c_pos.append((max(40, min(480, w_p)), max(40, min(480, h_p))))

            c_ind.append((rng.randint(40, 480), rng.randint(40, 480)))

            u2 = rng.random()
            w_n = int(40 + u2 * 420 + rng.randint(-15, 15))
            h_n = int(40 + (1.0 - u2) * 420 + rng.randint(-15, 15))
            c_neg.append((max(40, min(480, w_n)), max(40, min(480, h_n))))
        write_case("shape_corr", f"COR1_pos_s{s}", strip_w, c_pos)
        write_case("shape_corr", f"COR2_indep_s{s}", strip_w, c_ind)
        write_case("shape_corr", f"COR3_neg_s{s}", strip_w, c_neg)

        # 3. 高度方差（3 档，固定宽度分布 w ~ U[50, 400]）
        hv1 = [(rng.randint(50, 400), 100) for _ in range(n)]
        hv2 = [(rng.randint(50, 400), rng.randint(40, 160)) for _ in range(n)]
        hv3 = []
        for i in range(n):
            w = rng.randint(50, 400)
            h = rng.randint(1200, 2500) if i < 20 else rng.randint(20, 80)
            hv3.append((w, h))
        rng.shuffle(hv3)
        write_case("shape_corr", f"HV1_const_h_s{s}", strip_w, hv1)
        write_case("shape_corr", f"HV2_mid_var_s{s}", strip_w, hv2)
        write_case("shape_corr", f"HV3_extreme_h_s{s}", strip_w, hv3)


def gen_suite_exact_and_adv(rng):
    """实验族 E：跨规模零浪费精确 OPT（N=10..10000）+ 四类构造对抗陷阱 + 可视化案例。"""
    # 1. 跨规模零浪费精确 OPT（消除 LB 与 OPT 的松弛间隙）
    exact_configs = [
        (10, 400),
        (50, 800),
        (200, 1500),
        (1000, 4000),
        (5000, 12000),
        (10000, 20000),
    ]
    for n, target_h in exact_configs:
        for s in range(3):
            rects = gen_zero_waste_rects(1000, target_h, n, rng)
            write_case("exact_adv", f"ZW_n{n}_s{s}", 1000, rects, f"exact OPT={target_h}")

    # 2. 四类对抗与退化陷阱
    # ADV1: 34+33+33 经典 1/3 拼配陷阱（精确 OPT = 10000）
    adv1 = [(334, 50)] * 200 + [(333, 50)] * 400
    rng.shuffle(adv1)
    write_case("exact_adv", "ADV1_triplet_34", 1000, adv1, "exact OPT=10000")

    # ADV2: 巨高窄柱 + 矮块（测试棚架 +h_max 膨胀效应，精确 OPT = 1000）
    adv2 = [(20, 1000)] + [(980, 50)] + [(490, 50)] * 38
    rng.shuffle(adv2)
    write_case("exact_adv", "ADV2_large_hmax", 1000, adv2, "exact OPT=1000")

    # ADV3: NFDH 交替封层陷阱（按高度降序交替出现宽 10 与宽 995，NFDH 逼近 2*OPT）
    adv3 = []
    for k in range(100):
        adv3.append((10, 400 - 2 * k))
        adv3.append((995, 399 - 2 * k))
    rng.shuffle(adv3)
    write_case("exact_adv", "ADV3_nfdh_killer", 1000, adv3)

    # ADV4: 异质阶梯 + 1/2 临界对抗（混合宽 501 矮块、窄 499 高柱与宽 251 中块）
    adv4 = [(501, 20)] * 30 + [(499, 240)] * 15 + [(251, 80)] * 60 + [(249, 80)] * 60
    rng.shuffle(adv4)
    write_case("exact_adv", "ADV4_staircase_mix", 1000, adv4)

    # 3. 高分辨率宽条带扩展对照（W=50000，w~U[10,500]，测 Skyline-BL 随活跃段数 S 膨胀的二次退化）
    for n in [500, 1000, 2000, 5000, 10000]:
        rects = [(rng.randint(10, 500), rng.randint(10, 500)) for _ in range(n)]
        write_case("exact_adv", f"HR_n{n}", 50000, rects, f"high-res W=50000 N={n}")

    # 4. 可视化专用实例（N=48 混排零浪费，方便肉眼对比 4 种算法打包密实度）
    vis_rects = gen_zero_waste_rects(100, 120, 48, rng)
    write_case("exact_adv", "VIS_zerowaste_n48", 100, vis_rects, "exact OPT=120")


def main():
    rng = random.Random(20261130)
    gen_suite_scale(rng)
    gen_suite_dist(rng)
    gen_suite_width_ratio(rng)
    gen_suite_shape_corr(rng)
    gen_suite_exact_and_adv(rng)
    print(f"已生成五大实验族输入到: {DATA_DIR}")


if __name__ == "__main__":
    main()
