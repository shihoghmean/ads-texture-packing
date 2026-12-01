# Texture Packing — ADS Project 6

浙江大学《高级数据结构与算法分析》(ADS) Project 6 工程仓库。

## 问题简介

给定固定宽度 $W$ 的半无限条带与 $N$ 个轴对齐矩形纹理 $(w_i, h_i)$（$1 \le w_i \le W,\ h_i \ge 1$，标准无旋转模型），为每件纹理分配无重叠坐标 $(x_i, y_i)$ 以最小化总高度 $H = \max_i (y_i + h_i)$。项目要求设计多项式时间近似算法、生成 $N = 10$ 至 $10\,000$ 多分布测试集、分析所有影响近似比的因素，并在 Bonus 中与经典已知条带装箱算法做全面比较。

## 实现的六个主对比算法

| 算法标识 | 核心数据结构与思路 | 时间复杂度 | 空间复杂度 | 可证明理论近似界 | 定位 |
|---|---|---|---|---|---|
| `nfdh` | 高度降序，单层 Next-Fit | $O(N\log N)$ | $O(N)$ | $\le 2\,\mathrm{OPT} + h_{\max} \le 3\,\mathrm{OPT}$ | 已知条带基线（Bonus） |
| `ffdh` | 高度降序 + 迭代最大值线段树 | $O(N\log N)$ | $O(N)$ | $\le 1.7\,\mathrm{OPT} + h_{\max}$ | 已知棚架算法（Bonus） |
| `bfdh` | 高度降序 + `multiset` 平衡树 | $O(N\log N)$ | $O(N)$ | $\le 1.7\,\mathrm{OPT} + h_{\max}$ | 已知棚架算法（Bonus） |
| `sleator` | 宽件底叠 + 左右半宽交替铺层 | $O(N\log N)$ | $O(N)$ | $\le 2\,\mathrm{OPT} + 0.5h_{\max} \le 2.5\,\mathrm{OPT}$ | 已知绝对界算法（Bonus） |
| `skyline_bl` | 高度降序 + 静态天际线左端扫描 | $O(N\cdot S) \le O(N^2)$ | $O(N)$ | 启发式（无紧常数界） | 已知图集启发式（Bonus） |
| `cas` | 贴高墙谷底双引擎（堆+双链+DSU/线段树）+ 双包络整数证书 | $O(N\log N)$ | $O(N)$ | $\le \min(2\,\mathrm{OPT}+0.5h_{\max},\,1.7\,\mathrm{OPT}+h_{\max}) \le 2.5\,\mathrm{OPT}$ | **本文提出算法** |

此外暴露 `vf_wide_left`、`vf_wide`、`vf_tall` 三个消融接口用于量化贴高墙对齐与双策略互补贡献，并内置独立 $O(N\log N)$ 扫描线几何无重叠校验器。

## 目录结构

```text
P6-texture-packing/
├── CMakeLists.txt          # CMake 构建配置（固定 C++17 / -O2 / -Wall -Wextra）
├── CMakePresets.json       # MinGW g++ / Ninja 预设
├── code/
│   ├── Readme.txt          # 编译与运行说明（随提交包交付）
│   ├── src/                # 平铺源码：packers.h / packers.cpp / main.cpp
│   ├── samples/            # 5 组边界与对抗样例（.in / .out）
│   └── tools/              # 数据生成、批量测速、画图与注释率/匿名打包自检脚本
└── documents/
    ├── readme.txt          # documents/ 浏览说明
    ├── report.tex          # XeLaTeX 报告源码
    ├── report.pdf          # 编译完成的 PDF 报告
    └── results/            # 6 份基准 CSV、4 份布局坐标与 4 张高清图
```

## 快速构建与复现

```powershell
# 1. CMake + Ninja 构建（或进 code/ 执行单条 g++ 命令，见 code/Readme.txt）
cmake --preset default
cmake --build --preset default

# 2. 运行四层内置正确性自检（校验器反向 3 + 固定边界 12 + 随机 200 + 大规模 20）
.\build\packer.exe test

# 3. 标准输入输出测试
Get-Content code\samples\sample1_basic.in | .\build\packer.exe

# 4. 复现全部五大实验族、消融实验与四张图表
python code\tools\gen_cases.py
python code\tools\run_bench.py
python code\tools\plot.py
python code\tools\check_pkg.py
```
