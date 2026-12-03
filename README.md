# Texture Packing — ADS Project 6

浙江大学《高级数据结构与算法分析》(ADS) Project 6 工程仓库。

## 问题简介

给定固定宽度 $W$ 的半无限条带与 $N$ 个轴对齐矩形纹理 $(w_i, h_i)$（$1 \le w_i \le W,\ h_i \ge 1$，标准无旋转模型），为每件纹理分配无重叠整数坐标以最小化总高度 $H$。

## 实现的五个 $O(N\log N)$ 算法

| 算法 | 核心思路与数据结构 | 时间 / 空间 | 理论近似界 | 定位 |
|---|---|---|---|---|
| `nfdh` | 高度降序，单层 Next-Fit | $O(N\log N)$ / $O(N)$ | $\le 2\,\mathrm{OPT} + h_{\max}$ | 已知条带算法（Bonus） |
| `ffdh` | 高度降序 + 迭代最大值线段树 | $O(N\log N)$ / $O(N)$ | $\le 1.7\,\mathrm{OPT} + h_{\max}$ | 已知条带算法（Bonus） |
| `bfdh` | 高度降序 + `multiset` 平衡树 | $O(N\log N)$ / $O(N)$ | $\le 1.7\,\mathrm{OPT} + h_{\max}$ | 已知条带算法（Bonus） |
| `sleator` | 宽件底叠 + 左右半宽交替铺层 | $O(N\log N)$ / $O(N)$ | $\le 2\,\mathrm{OPT} + 0.5h_{\max} \le 2.5\,\mathrm{OPT}$ | 已知绝对界算法（Bonus） |
| `cas` | 贴高墙谷底双引擎（堆+双链+DSU/线段树）+ 整数证书 | $O(N\log N)$ / $O(N)$ | $\le \min(2\,\mathrm{OPT}+0.5h_{\max},\,1.7\,\mathrm{OPT}+h_{\max}) \le 2.5\,\mathrm{OPT}$ | **本文提出算法** |

## 快速构建与复现

```powershell
cmake --preset default
cmake --build --preset default
.\build\packer.exe test
python code\tools\gen_cases.py
python code\tools\run_bench.py
python code\tools\plot.py
python code\tools\check_pkg.py
```
