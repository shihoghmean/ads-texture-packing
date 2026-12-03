#ifndef PACKERS_H
#define PACKERS_H

#include<string>
#include<vector>

/*
本头文件定义「Texture Packing (2D Orthogonal Strip Packing)」的数据结构、
下界计算、独立 O(N log N) 扫描线几何校验器与五个 O(N log N) 近似算法的统一接口：
  - 四个经典已知条带算法（Bonus 对照）：nfdh、ffdh、bfdh、sleator；
  - 本文提出的认证自适应天际线算法：cas。

所有算法共享只读 const vector<Rect>& 原始数组，各自拷贝后排序，保证横向测速公平；
每次求解均输出完整放置坐标 placements，经 verifyPacking 确认无重叠、不越界。
*/

// 输入纹理矩形：保留原始下标 id 供校验器逐件核对与布局可视化
struct Rect{
    int id;// 原始输入下标（0..N-1）
    int w;// 纹理宽度（1 <= w <= W）
    int h;// 纹理高度（h >= 1）
};

// 单个矩形的放置结果（左下角整数坐标 + 原始尺寸）
struct Placement{
    int id;// 对应原始矩形下标
    int x;// 左下角横坐标（0 <= x <= W - w）
    long long y;// 左下角纵坐标（64 位防大 N 累加溢出）
    int w;// 放置宽度
    int h;// 放置高度
};

/*
三组分可证明下界：
  - lbArea = ceil(sum(w_i * h_i) / W)，面积守恒下界；
  - lbHmax = max(h_i)，最高单件下界；
  - lbWide = sum_{2*w_i > W} h_i，宽矩形互斥下界（任意两件宽 > W/2 不能同行）；
  - lb     = max(lbArea, lbHmax, lbWide) <= OPT。
*/
struct LowerBound{
    long long lbArea;// 面积下界（向上取整）
    long long lbHmax;// 最大单件高度
    long long lbWide;// 宽矩形（w > W/2）高度之和
    long long lb;// 综合紧下界
    double areaExact;// 精确浮点面积比 sum(w_i*h_i)/W
};

// 单次求解结果：含总高度、工作量计数、分段耗时与完整坐标
struct PackResult{
    long long height;// 打包总高度 H = max(y_i + h_i)
    long long ops;// 核心数据结构操作步数
    long long shelves;// 棚架类记层数，天际线类记谷底抬升次数
    double sortMs;// 预处理（排序/建树）耗时（ms）
    double solveMs;// 核心装箱阶段耗时（ms）
    double totalMs;// 单次总耗时（ms）
    bool fallbackUsed;// 仅 cas 使用：是否触发证书兜底
    std::string chosen;// 实际生效的算法/分支标识
    std::vector<Placement> placements;// 全部 N 个矩形的放置坐标
};

//---------- 下界与独立几何校验 ----------

// 计算三组分可证明下界（__int128 累加防溢出），时间 O(N)
LowerBound computeLowerBound(int stripW,const std::vector<Rect>& rects);

// 独立 O(N log N) 扫描线校验：核对无重叠、不越界、无漏件/改尺寸且最高点等于 height
bool verifyPacking(int stripW,const std::vector<Rect>& rects,const PackResult& res,std::string& err);

//---------- 四个经典已知条带算法（Bonus 对照组） ----------

// NFDH (Coffman et al. 1980)：高度降序单层 Next-Fit，O(N log N)，H <= 2*OPT + h_max
PackResult packNFDH(int stripW,const std::vector<Rect>& rects);

// FFDH (Coffman et al. 1980)：迭代最大值线段树加速至 O(N log N)，H <= 1.7*OPT + h_max
PackResult packFFDH(int stripW,const std::vector<Rect>& rects);

// BFDH (Coffman et al. 1980)：std::multiset 平衡树加速至 O(N log N)，H <= 1.7*OPT + h_max
PackResult packBFDH(int stripW,const std::vector<Rect>& rects);

// Sleator (1980)：宽件底叠 + 左右半宽交替铺层，O(N log N)，H <= 2*OPT + 0.5*h_max <= 2.5*OPT
PackResult packSleator(int stripW,const std::vector<Rect>& rects);

//---------- 本文提出算法：认证自适应天际线（CAS） ----------

/*
CAS (Certified Adaptive Skyline)：
以最小堆 + 数组双向链表维护贴高墙谷底天际线，并行评估最宽（并查集）与最高（线段树）
两种 O(N log N) 选件策略取低，再以 __int128 整数双包络证书校验，必要时以 FFDH/Sleator
兜底；严格 O(N log N) 时间、O(N) 空间，兼具 H <= min(2*OPT+0.5*h_max, 1.7*OPT+h_max) <= 2.5*OPT。
*/
PackResult packCAS(int stripW,const std::vector<Rect>& rects);

// 统一定时包装器：重复运行 repeat 次并用外层 clock() 压低 1 ms 滴答粒度误差
PackResult runTimed(const std::string& algo,int stripW,const std::vector<Rect>& rects,int repeat);

#endif
