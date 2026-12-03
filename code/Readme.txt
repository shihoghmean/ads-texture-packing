Texture Packing —— Project 6 的 code/ 说明（build & run）
===========================================================

code/ 内部结构
--------------
src/          主程序源码，三个文件，C++17
  packers.h     数据结构、三组分下界、O(N log N) 扫描线校验器与五个求解器声明
  packers.cpp   五个 O(N log N) 求解器实现：
                nfdh（Next-Fit Decreasing Height）
                ffdh（First-Fit Decreasing Height，迭代最大值线段树）
                bfdh（Best-Fit Decreasing Height，平衡树 multiset）
                sleator（Sleator 分半条带算法，绝对 2.5-近似）
                cas（本文提出：贴高墙谷底双引擎 + 双包络整数证书）
  main.cpp      标准 stdin/stdout 入口、四层内建自检 test、单文件 solve、批量基准 bench
samples/      五组代表性样例（.in 与对应的 .out）
tools/        Python 3 脚本：生成四组基准数据、批量测速、绘制三张图、注释率与匿名打包自检
Readme.txt    本文件

浏览顺序：src/packers.h -> src/main.cpp -> src/packers.cpp。

环境要求
--------
g++ 支持 C++17 与 __int128（GCC/Clang 均原生支持），仅使用标准库，无第三方依赖。
tools/ 中除 plot.py 需要 matplotlib 与 numpy 外仅用 Python 3 标准库。

编译
----
在 code/ 目录内用一条命令即可编译：

    g++ -O2 -std=c++17 -Wall -Wextra src/main.cpp src/packers.cpp -o packer.exe

也可在仓库根用 CMake + Ninja 构建（产物位于 build/packer.exe）：

    cmake --preset default
    cmake --build --preset default

运行
----
1) 标准评测模式（首行 N W，随后 N 行 w_i h_i；默认以 CAS 输出最小高度 H）：

       .\packer.exe < samples\sample1_basic.in

2) 内建四层正确性自检（校验器反向 3 + 手工边界 10 + 随机 200 + 大规模 20）：

       .\packer.exe test

3) 单文件求解与坐标导出：

       .\packer.exe solve samples\sample2_zero_waste.in all
       .\packer.exe solve samples\sample2_zero_waste.in cas --export layout.csv

4) 批量测速与近似比输出：

       .\packer.exe bench <输入文件> [nfdh|ffdh|bfdh|sleator|cas|known|all] [repeat] [--csv]

辅助脚本（tools/，在仓库根执行）
--------------------------------
    python code/tools/gen_cases.py    固定种子 20261130 生成四组实验数据到 data/
    python code/tools/run_bench.py    批量运行基准实验与布局导出到 documents/results/
    python code/tools/plot.py         生成三张高清图到 documents/results/figures/
    python code/tools/check_pkg.py    统计注释率、匿名审计并生成 PR 提交包
