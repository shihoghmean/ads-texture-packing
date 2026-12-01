Texture Packing —— Project 6 的 code/ 说明（build & run）
===========================================================

code/ 内部结构
--------------
src/          主程序源码，三个文件，C++17
  packers.h     统一数据结构（Rect / Placement / LowerBound / PackResult）、
                独立 O(N log N) 扫描线几何校验器与全部求解器声明
  packers.cpp   六个主对比算法与三个消融接口的实现：
                nfdh（Next-Fit Decreasing Height，O(N log N)）
                ffdh（First-Fit Decreasing Height，迭代最大值线段树 O(N log N)）
                bfdh（Best-Fit Decreasing Height，平衡树 multiset O(N log N)）
                sleator（Sleator 分半条带算法，绝对 2.5-近似，O(N log N)）
                skyline_bl（经典静态高度排序天际线，O(N*S) <= O(N^2)）
                cas（本文提出：贴高墙谷底双引擎 VF-Wide/VF-Tall + 双包络整数证书，O(N log N)）
                以及消融接口 vf_wide_left / vf_wide / vf_tall
  main.cpp      标准 stdin/stdout 入口、四层内建自检 test、单文件求解 solve、批量基准 bench
samples/      五组代表性样例（常规、零浪费精确 OPT、宽件断崖、反相关、交替封层陷阱）
tools/        Python 3 辅助脚本：生成五大实验族、批量测速、画四张图、注释率与匿名打包自检
Readme.txt    本文件

浏览顺序：src/packers.h -> src/main.cpp -> src/packers.cpp。

环境要求
--------
g++ 支持 C++17（Windows 下 MinGW-w64 g++ 与 Linux 下 g++ 均适用），
需要 64 位编译器支持 __int128（GCC/Clang 均原生支持）。
只使用 C++17 标准库，不依赖第三方库。

tools/ 中的脚本使用 Python 3，除 plot.py 需要 matplotlib 与 numpy 外仅用标准库；
主程序本身不依赖 Python，只编译 C++ 即可运行全部求解、几何校验与自检功能。

编译
----
源码为 C++17（.cpp 与 .h）。在本目录（code/）内用一条命令即可编译：

    g++ -O2 -std=c++17 -Wall -Wextra src/main.cpp src/packers.cpp -o packer.exe

Linux / macOS 下将输出名改为 packer 即可。
-O2 必须保留：报告中的运行时间全部在 -O2 下测得，换优化级别耗时不可比。

如果使用完整仓库（含仓库根目录的 CMakeLists.txt 与 CMakePresets.json），
也可以用 CMake + Ninja 构建，产物位于仓库根的 build/packer.exe：

    cmake --preset default
    cmake --build --preset default

运行
----
以下示例均假设在 code/ 目录内执行、可执行文件为当前目录的 packer.exe。
若采用 CMake 构建，请将 .\packer.exe 换为 ..\build\packer.exe（或在仓库根运行）。

1) 标准评测模式（无命令行参数，输入首行 N W，随后 N 行 w_i h_i；默认用 CAS 求解并输出高度 H）：

       .\packer.exe < samples\sample1_basic.in

   期望输出：

       135

   其余样例（sample2_zero_waste.in、sample3_wide_cliff.in、sample4_anti_corr.in、
   sample5_nfdh_trap.in）对应输出写在同名 .out 文件中。

2) 内建四层正确性自检（不需要任何外部数据文件）：

       .\packer.exe test

   依次运行 3 组反向破损布局验证扫描线校验器本身、12 组手工边界/对抗用例、
   200 组固定种子（20261130）随机多分布全算法对拍与 20 组中大规模（N=500..4500）
   压力对拍，逐例校验几何无重叠与理论近似界。全部通过时打印汇总行并以 0 退出。

3) 单文件求解与二维布局坐标导出（可指定单个算法或 main/known/ablation/all）：

       .\packer.exe solve samples\sample2_zero_waste.in main
       .\packer.exe solve samples\sample2_zero_waste.in cas --export layout.csv

4) 批量计时与近似比统计：

       .\packer.exe bench <输入文件> [算法或算法组] [重复次数] [--csv]

       算法/组    nfdh | ffdh | bfdh | sleator | skyline_bl |
                  vf_wide_left | vf_wide | vf_tall | cas |
                  main | known | fast | ablation | all
                  缺省 main（运行全部六个主对比算法）
       重复次数   缺省 1；小规模耗时较短时设 100~8000 次平滑 clock() 1 ms 滴答粒度
       --csv      输出 19 列 CSV（含多组分下界、H/Area、H/LB、分段耗时、ops 与回退标记）

   每次 bench 均会强制运行独立 O(N log N) 扫描线几何校验，重叠或越界直接以 1 退出。

辅助脚本（tools/，在仓库根执行）
--------------------------------
    python code/tools/gen_cases.py    按固定种子 20261130 生成五大实验族数据到 data/
    python code/tools/run_bench.py    批量运行全部实验与布局导出，写出 CSV 到 documents/results/
    python code/tools/plot.py         读取 CSV，生成四张高清统计图到 documents/results/figures/
    python code/tools/check_pkg.py    检查源码注释率、审计匿名合规并生成 PR 提交包
