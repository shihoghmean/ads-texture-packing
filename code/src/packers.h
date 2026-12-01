#ifndef PACKERS_H
#define PACKERS_H

#include<string>
#include<vector>

/*
本头文件定义「Texture Packing (2D Orthogonal Strip Packing)」问题的数据结构、
下界计算、独立几何合法性校验器与多组多项式时间近似算法的统一接口。

设计约定：
  1. 全部算法共享同一份只读原始矩形列表 const vector<Rect>&，各自在内部拷贝后排序，
     防止同一批次中前一个算法原地改序影响后一个算法的排序耗时；
  2. 坐标系统一采用非负整数（纹理像素坐标），固定条带宽度 W，目标最小化总高度 H，
     且标准模型不允许旋转（与 Coffman et al. 1980 及 Sleator 1980 理论界严格对齐）；
  3. 每次求解均产出完整放置坐标 placements，经独立 O(N log N) 扫描线校验无重叠、
     无越界、无漏放后才计入实验结果。
*/

// 输入纹理矩形：保留原始编号 id，便于校验器逐项核对与可视化导出
struct Rect{
    int id;// 原始输入下标（0..N-1）
    int w;// 纹理宽度（满足 1 <= w <= W）
    int h;// 纹理高度（满足 h >= 1）
};

// 单个矩形的最终放置位置（左下角坐标 + 原始尺寸）
struct Placement{
    int id;// 对应原始矩形下标
    int x;// 左下角横坐标（0 <= x <= W - w）
    long long y;// 左下角纵坐标（y >= 0，用 64 位防止大 N 高矩形累加溢出）
    int w;// 放置宽度
    int h;// 放置高度
};

/*
多组分可证明下界汇总：
  - lbArea = ceil(sum(w_i * h_i) / W)，纯面积下界；
  - lbHmax = max(h_i)，单件高度下界；
  - lbWide = sum_{w_i > W/2} h_i，宽矩形垂直互斥下界（任意两件宽 > W/2 不能同行）；
  - lb     = max(lbArea, lbHmax, lbWide)，综合紧下界，恒满足 lb <= OPT。
同时保留 lbArea 与 lb，是为了在宽矩形占比高时区分「几何必然浪费」与「算法自身损耗」。
*/
struct LowerBound{
    long long lbArea;// 面积下界（向上取整）
    long long lbHmax;// 最大单件高度
    long long lbWide;// 宽矩形（2*w > W）高度之和
    long long lb;// 三者最大值，作为 OPT 的紧下界
    double areaExact;// 精确浮点面积比 sum(w_i*h_i)/W，用于计算填充率
};

// 单次算法求解结果：同时记录打包高度、分段耗时、工作量计数与 CAS 内部诊断信息
struct PackResult{
    long long height;// 打包总高度 H = max(y_i + h_i)
    long long ops;// 核心数据结构操作步数（堆调整、线段树/并查集查询、天际线扫描等）
    long long raises;// 天际线算法特有：谷底抬升次数（反映水平碎片化程度；棚架类记层数）
    long long wasteArea;// 谷底抬升造成的不可回收面积（仅天际线谷底优先算法统计）
    double sortMs;// 预处理排序与建树耗时（毫秒，单次）
    double solveMs;// 核心装箱循环耗时（毫秒，单次）
    double totalMs;// 单次总耗时（毫秒）
    bool fallbackUsed;// 仅 cas 使用：是否触发了理论证书回退（调用 ffdh / sleator）
    std::string chosen;// 实际胜出的子策略标识（如 vf_wide / vf_tall / ffdh / sleator）
    std::vector<Placement> placements;// 全部 N 个矩形的完整放置坐标
};

//---------- 下界与独立几何校验 ----------

/*
计算实例的多组分理论下界（使用 __int128 累加总面积，避免 N=10000 时 64 位溢出）。
时间 O(N)，空间 O(1)。
*/
LowerBound computeLowerBound(int stripW,const std::vector<Rect>& rects);

/*
独立 O(N log N) 扫描线几何合法性校验器：
逐项检查 (1) 数量恰好为 N 且每个原始 id 出现一次、尺寸未被篡改；
(2) 所有矩形落在 [0, stripW] x [0, res.height] 内且顶边最大值恰好等于 res.height；
(3) 任意两矩形内部严格不相交（边界相切合法）。
校验失败时将具体冲突写入 err 并返回 false。
*/
bool verifyPacking(int stripW,const std::vector<Rect>& rects,const PackResult& res,std::string& err);

//---------- 经典已知条带装箱算法（Bonus 对照组） ----------

/*
NFDH (Next-Fit Decreasing Height, Coffman et al. 1980)：
按高度降序排好后仅在当前最顶层水平顺排，放不下即封层开新层。
时间 O(N log N)，空间 O(N)；理论界 H <= 2*OPT + h_max <= 3*OPT。
*/
PackResult packNFDH(int stripW,const std::vector<Rect>& rects);

/*
FFDH (First-Fit Decreasing Height, Coffman et al. 1980)：
按高度降序排好后，每次选择能容纳当前矩形的最低（最早开设）一层放入。
采用手写迭代最大值线段树维护各层剩余宽度，将朴素 O(N^2) 加速至严格 O(N log N)。
理论界 H <= 1.7*OPT + h_max <= 2.7*OPT。
*/
PackResult packFFDH(int stripW,const std::vector<Rect>& rects);

/*
BFDH (Best-Fit Decreasing Height, Coffman et al. 1980)：
按高度降序排好后，每次选择能容纳当前矩形且剩余水平空隙最小的一层放入。
用有序平衡树 (std::multiset) 维护 (剩余宽度, 层号)，严格 O(N log N)。
理论界 H <= 1.7*OPT + h_max <= 2.7*OPT。
*/
PackResult packBFDH(int stripW,const std::vector<Rect>& rects);

/*
Sleator 分半条带算法 (Sleator 1980)：
先将宽矩形 (w > W/2) 堆叠在底部，再将剩余矩形按高度降序排成首层，
随后以中线把条带分为左右两个半宽子条带，每轮选择基线较低一侧按 Next-Fit 铺层。
时间 O(N log N)，空间 O(N)；严格绝对近似比界 H <= 2*OPT + 0.5*h_max <= 2.5*OPT。
*/
PackResult packSleator(int stripW,const std::vector<Rect>& rects);

/*
Skyline-BL (Skyline Bottom-Left Decreasing Height, 经典纹理图集轮廓启发式)：
按高度降序枚举矩形，在当前天际线各水平段左端点中选取落位顶高 y+h 最小
（平局按下方空洞面积最小、再按最左）的位置放置并合并等高段。
最坏时间 O(N^2)（实际 O(N*S)，S 为活跃天际线段数），用于对比静态排序天际线与
动态选件天际线的速度与质量差异。
*/
PackResult packSkylineBL(int stripW,const std::vector<Rect>& rects);

//---------- 本文提出算法：认证自适应天际线（CAS）及其消融组件 ----------

/*
VF-Wide-Left（消融基线）：谷底优先天际线 + 宽度最大匹配（并查集 O(N log N)），
但仅采用简单左对齐（不贴高墙），用于量化「贴高墙对齐」规则的独立增益。
*/
PackResult packVFWideLeft(int stripW,const std::vector<Rect>& rects);

/*
VF-Wide（CAS 核心策略 W）：谷底优先天际线 + 贴高墙对齐 + 最宽适配（平局取最高）。
数据结构：手写二叉最小堆（选最低谷底）+ 数组双向链表（维护天际线轮廓）+
路径压缩并查集（O(alpha(N)) 查找宽度 <= g 的最宽未放矩形），总时间严格 O(N log N)。
*/
PackResult packVFWide(int stripW,const std::vector<Rect>& rects);

/*
VF-Tall（CAS 核心策略 H）：谷底优先天际线 + 贴高墙对齐 + 最高适配（平局取最宽）。
数据结构：手写二叉最小堆 + 数组双向链表 + 迭代最大值线段树（O(log N) 查询宽度 <= g
前缀内的最高未放矩形），总时间严格 O(N log N)，专克窄高与高方差分布。
*/
PackResult packVFTall(int stripW,const std::vector<Rect>& rects);

/*
CAS (Certified Adaptive Skyline, 本文提出的多项式时间近似算法)：
第一阶段并行评估 O(N log N) 的贴高墙谷底天际线双策略（VF-Wide 与 VF-Tall）取优；
第二阶段执行 O(1) 精确整数理论证书检查：若 H_sky 同时满足
  H_sky <= 2*LB + 0.5*h_max  且  H_sky <= 1.7*LB + h_max，
则直接认证返回（零回退开销）；仅在对抗分布触碰包络边界时调用 O(N log N) 的 FFDH 与
Sleator 兜底并取全局最优。
全场景严格 O(N log N) 时间、O(N) 空间，兼具双理论界 min(2*OPT+0.5*h_max, 1.7*OPT+h_max) <= 2.5*OPT。
*/
PackResult packCAS(int stripW,const std::vector<Rect>& rects);

/*
统一定时包装器：重复运行同一算法 repeat 次并累加 clock() 耗时，
平滑 Windows 下 1 ms 滴答粒度误差；每次重复均传入原始只读 rects。
*/
PackResult runTimed(const std::string& algo,int stripW,const std::vector<Rect>& rects,int repeat);

#endif
