#include"packers.h"

#include<algorithm>
#include<climits>
#include<ctime>
#include<limits>
#include<set>
#include<stdexcept>
#include<utility>

using namespace std;

/*
总面积与证书判定统一使用 128 位有符号整数 __int128：
  1. 当 N=10000、W=10000、h<=10000 时，总面积可达 10^12，虽在 64 位内，
     但做证书乘法（如 17*LB、4*Area）与大坐标压力测试时用 __int128 可彻底杜绝中间溢出；
  2. 理论证书判定全部采用精确整数不等式，避免浮点舍入误差误放行或误触发回退。
*/
using i128=__int128;

namespace{

// 用 INT64_MAX/4 作为条带左右虚拟无限高墙的高度，避免加法溢出同时严格高于任意有限矩形
const long long INF_Y=numeric_limits<long long>::max()/4;

/*
计时口径沿用标准 C 的 clock()（与本课程前序项目保持一致）：
Windows 下 CLOCKS_PER_SEC=1000（1 ms 粒度），单次不足 1 ms 时容易量化为 0；
因此外层 runTimed 对同一原始输入重复执行 repeat 次累加后取均值以压低量化误差。
*/
double elapsedMs(clock_t start,clock_t end){
    return (double)(end-start)*1000.0/CLOCKS_PER_SEC;
}

//---------- 手写数据结构 1：迭代最大值线段树（FFDH 棚架查询） ----------
/*
FFDH 需要在所有已开设棚架中找出「编号最小且剩余宽度 >= w」的一层：
  - 若直接线性扫描，在棚架数接近 N（如宽物品占比高）时退化为 O(N^2)；
  - 用 1-indexed 满二叉树迭代线段树维护区间最大剩余宽度，每次只需从根向下二分走
    左/右子树，严格 O(log N) 定位最左（最低）可行棚架，总复杂度降至 O(N log N)。
  - 迭代数组实现避免递归栈开销，且结点连续排布有利于缓存局部性。
*/
class ShelfSegTree{
private:
    int cap;// 叶子层容量（大于等于 N 的最小 2 的幂）
    vector<int> mx;// 1-indexed 结点数组，mx[p] 存子树内最大剩余宽度

public:
    explicit ShelfSegTree(int n){
        cap=1;// 向上取 2 的幂，使叶子位于 [cap, 2*cap-1]，父子下标满足 p>>1 / p<<1
        while(cap<n) cap<<=1;
        // 未开设的棚架剩余宽度置 0，天然不会响应任意 w>=1 的查询
        mx.assign(2*cap,0);
    }

    /*
    单点更新第 idx 层的剩余宽度并沿父链回传最大值：
    只触碰根到叶的 log2(cap) 个祖先，返回访问步数计入 ops 用于第 4 章机制拆解。
    */
    long long update(int idx,int val){
        int p=cap+idx;// 映射到满二叉树对应叶结点
        mx[p]=val;// 写入该层最新剩余宽度
        long long steps=1;// 计入叶子写入本身
        for(p>>=1;p>=1;p>>=1){
            int l=mx[p<<1],r=mx[(p<<1)|1];// 取左右子树最大剩余宽度
            mx[p]=l>r?l:r;// 维护区间最大值不变式
            steps++;// 累加向上合并步数
        }
        return steps;
    }

    /*
    查询编号最小且剩余宽度 >= need 的棚架下标：
    若根结点最大值仍 < need 说明所有既有棚架均放不下，直接返回 -1 开新层；
    否则每层只要左子树最大值 >= need 就向左走，保证命中全局最左（最低）可行层。
    */
    int findFirst(int need,long long& ops) const{
        ops++;// 计入根结点可行性判断
        if(mx[1]<need) return -1;// 无任何已开棚架能容纳 need
        int p=1;// 从根出发向下二分
        while(p<cap){
            ops++;// 累加每层向下分支比较
            if(mx[p<<1]>=need) p<<=1;// 左半存在可行层，优先走左保持 First-Fit 语义
            else p=(p<<1)|1;// 否则必然落在右半子树
        }
        return p-cap;// 还原 0-based 棚架编号
    }
};

//---------- 手写数据结构 2：路径压缩并查集（VF-Wide 选件引擎） ----------
/*
VF-Wide 每次需要在「所有宽度 <= g 的未放矩形」中取出最宽（平局最高）的一件：
  - 将全部矩形按 (w 升序, h 升序, id 升序) 排好后，宽度 <= g 的候选构成前缀 [0, r]；
  - 于是最优候选恰为前缀 [0, r] 中「下标最大的未放矩形」；
  - 用 1-indexed 并查集维护每个位置向左跳到的最近未放位置（0 号为耗尽哨兵），
    单次定位均摊 O(alpha(N))，且采用迭代路径压缩避免深链递归爆栈。
*/
class PrevAvailDSU{
private:
    vector<int> parent;// parent[i] 指向 <=i 的最近可用位置（1..N），0 表示左侧全空

public:
    explicit PrevAvailDSU(int n){
        parent.resize(n+1);// 0 号位作为越界哨兵，1..n 对应排序数组的 0..n-1
        for(int i=0;i<=n;i++) parent[i]=i;// 初始全部矩形未放，各自指向自身
    }

    /*
    迭代路径压缩查询：返回 <=x 的最大未放 1-based 下标（0 表示前缀已空）。
    分两趟迭代（先找根再压平路径），彻底消除极端连续删除时的递归栈风险。
    */
    int find(int x,long long& ops){
        int root=x;
        while(parent[root]!=root){
            root=parent[root];// 沿链向左跳过已被放置的连续块
            ops++;// 记录指针跳转步数
        }
        while(x!=root){
            int nxt=parent[x];// 暂存原父指针以便推进压缩
            parent[x]=root;// 直接挂到当前最右未放根结点，平摊后续查询成本
            x=nxt;
            ops++;
        }
        ops++;// 计入至少一次根判定
        return root;
    }

    /*
    标记 0-based 矩形 pos 已被放置：
    将其 1-based 槽位指向左侧最近的未放槽位，后续任何查询落在此处都会自动跳过它。
    */
    void markUsed(int pos,long long& ops){
        int idx=pos+1;// 转为 1-based 避开 0 号哨兵
        parent[idx]=find(idx-1,ops);// 合并到紧邻左侧的可用等价类
    }
};

//---------- 手写数据结构 3：迭代最大高度线段树（VF-Tall 选件引擎） ----------
/*
VF-Tall 同样在按 (w 升序, h 升序) 排好的前缀 [0, r] 中选件，但目标改为「高度最大
（平局最宽，即下标最大）」：单点删除后需要动态前缀最大值查询，故采用迭代线段树，
每次查询与删除严格 O(log N)，同时将 (h, idx) 打包进单个结构体减少数组间接寻址。
*/
struct TallNode{
    int h;// 当前区间内未放矩形的最大高度，-1 表示区间已空
    int idx;// 取得最大高度的矩形在排序数组中的下标（平局取较大下标即更宽）
};

// 比较两个候选结点：主关键字高度更大，平局取排序下标更大（因按 w 升序即宽度更大）
inline TallNode pickBetterTall(const TallNode& a,const TallNode& b){
    if(a.h!=b.h) return a.h>b.h?a:b;
    return a.idx>b.idx?a:b;
}

class TallSegTree{
private:
    int cap;// 叶子层容量（大于等于 N 的最小 2 的幂）
    vector<TallNode> seg;// 1-indexed 线段树数组

public:
    /*
    自底向上 O(N) 建树：
    相比逐个插入的 O(N log N) 建树，线性填充叶子后反向汇总可将建树常数压缩近一个量级。
    */
    explicit TallSegTree(const vector<Rect>& sorted){
        int n=(int)sorted.size();
        cap=1;
        while(cap<n) cap<<=1;// 补齐满二叉树叶层规模
        seg.assign(2*cap,{-1,-1});// 多出的虚叶子填 {-1,-1} 充当单位元
        for(int i=0;i<n;i++) seg[cap+i]={sorted[i].h,i};// 写入初始活跃矩形
        for(int i=cap-1;i>=1;i--) seg[i]=pickBetterTall(seg[i<<1],seg[(i<<1)|1]);
    }

    /*
    查询前缀 [0, r] 中高度最大（平局下标最大）的未放矩形下标；区间全空返回 -1。
    采用自底向上闭区间迭代查询，循环至多执行 log2(cap) 次。
    */
    int queryPrefix(int r,long long& ops) const{
        if(r<0) return -1;// 无宽度 <= g 的矩形
        int l=cap,rr=cap+r;// 映射闭区间 [0, r] 到叶层下标
        TallNode best={-1,-1};
        while(l<=rr){
            ops++;// 累加每层区间拆分步数
            if(l&1) best=pickBetterTall(best,seg[l++]);// 左端点为右孩子则先并入答案
            if(!(rr&1)) best=pickBetterTall(best,seg[rr--]);// 右端点为左孩子则先并入答案
            l>>=1;// 向父层收缩区间
            rr>>=1;
        }
        return best.idx;
    }

    // 将已放置矩形 pos 置空并沿父链刷新最大值，严格 O(log N)
    void erase(int pos,long long& ops){
        int p=cap+pos;
        seg[p]={-1,-1};// 写入空标记，保证不会再次被选出
        for(p>>=1;p>=1;p>>=1){
            ops++;// 累加父链维护步数
            seg[p]=pickBetterTall(seg[p<<1],seg[(p<<1)|1]);
        }
    }
};

//---------- 手写数据结构 4：1-indexed 二叉最小堆（最低谷底调度） ----------
/*
天际线谷底优先算法每轮需要弹出「当前最低（平局最左）」的存活水平段。
手写 1-indexed 二叉最小堆（空穴法）有两个目的：
  1. 精确统计每次上滤/下沉的比较次数 ops，用于第 4 章将实测耗时还原为操作步数；
  2. 空穴法每层单向赋值取代三次赋值的 swap，减少堆调整期的内存写带宽。
*/
struct ValleyKey{
    long long y;// 谷底高度（主键：越小越优先）
    int x;// 左端点横坐标（次键：平局取最左）
    int id;// 对应 SkyNode 数组下标
};

// 谷底键比较：先按高度 y 升序，平局按左端点 x 升序（确定性偏序）
inline bool valleyLess(const ValleyKey& a,const ValleyKey& b){
    if(a.y!=b.y) return a.y<b.y;
    return a.x<b.x;
}

class ValleyMinHeap{
private:
    vector<ValleyKey> a;// 1-indexed 连续数组（0 号位为哨兵）

public:
    ValleyMinHeap(){
        a.reserve(128);// 预留基础容量减少小用例扩容
        a.push_back({0,0,-1});// 写入 0 号哨兵使堆根固定在下标 1
    }

    // 预分配容量：避免 N=10000 时多次倍增重分配拷贝
    void reserve(size_t cap){
        a.reserve(cap+1);
    }

    // 仅剩 0 号哨兵即表示堆空
    bool empty() const{
        return a.size()<=1;
    }

    // 空穴法上滤入堆：暂存待插结点 v，仅在最终落位写回一次
    void push(const ValleyKey& v,long long& ops){
        a.push_back(v);
        int idx=(int)a.size()-1;// 新空穴起始于数组末尾
        while(idx>1){
            int p=idx>>1;// 父结点下标
            ops++;// 计入父子比较
            if(!valleyLess(v,a[p])) break;// 满足小根堆序立即终止上滤
            a[idx]=a[p];// 父结点下拉填补空穴
            idx=p;
        }
        a[idx]=v;// 将新元素写入最终空穴
    }

    // 空穴法弹出堆顶最低谷底：取末元素从根向下筛选，避免多次 swap
    ValleyKey pop(long long& ops){
        ValleyKey top=a[1];// 暂存返回值
        ValleyKey last=a.back();// 取出堆尾元素待下沉
        a.pop_back();
        int n=(int)a.size()-1;
        if(n>=1){
            int idx=1;// 空穴起始于根
            while((idx<<1)<=n){
                int ch=idx<<1;// 先指向左孩子
                // 若右孩子存在且键更小，改与右孩子竞争，保持父 <= 两子
                if(ch<n&&valleyLess(a[ch+1],a[ch])) ch++;
                ops++;// 计入下沉比较步数
                if(!valleyLess(a[ch],last)) break;// 堆序已恢复
                a[idx]=a[ch];// 较小孩子上提填补空穴
                idx=ch;
            }
            a[idx]=last;// 写入最终落位
        }
        return top;
    }
};

//---------- 天际线谷底优先核心引擎（VF-Wide / VF-Tall 共用） ----------
/*
天际线每个水平段用单个 struct SkyNode 封装坐标、高度、双向链指针与存活标记：
  - 绝不原地修改已入堆结点的 x/len/y（否则堆中尚未弹出的旧 ValleyKey 会读到错误字段），
    每次分裂、放置或合并都把旧结点 alive 置 false 并追加新结点下标；
  - 势能分析保证复杂度上界：设活跃天际线段数为 S，初始 S=1；每次放置最多新增 1 段
    （S 最多增加 N 次），每次谷底抬升必定与至少一侧邻墙等高合并使 S 至少减 1；
    因 S 恒 >= 1，全过程抬升次数 <= N，总分配结点 <= 6N，总时间严格 O(N log N)。
*/
struct SkyNode{
    int x;// 左端点横坐标
    int len;// 水平段宽度（恒 > 0）
    long long y;// 水平段高度（恒 >= 0）
    int prev;// 左侧相邻存活段下标，-1 表示左边界 x=0
    int next;// 右侧相邻存活段下标，-1 表示右边界 x=W
    bool alive;// 懒删除标记：失效后堆中残留键弹出时直接丢弃
};

enum class VFPolicy{
    Wide,// 最宽适配（平局最高），由并查集在 O(alpha(N)) 内定位
    Tall // 最高适配（平局最宽），由迭代线段树在 O(log N) 内定位
};

/*
通用谷底优先天际线执行器：
  - policy 控制在满足 w <= g 的候选集合中优先压水平空隙 (Wide) 还是压垂直方差 (Tall)；
  - wallFlush 控制矩形窄于谷底时是否紧贴较高侧墙：贴高墙能把剩余窄缝留给较矮一侧，
    一旦该窄缝后续无法填件被迫抬升，只需抬升到较矮侧墙高度即可合并成更宽的平台，
    从几何根源减少谷底抬升面积损失。
*/
PackResult runValleyFirst(int stripW,const vector<Rect>& rects,VFPolicy policy,bool wallFlush,const string& tag){
    PackResult res{};
    res.chosen=tag;
    int n=(int)rects.size();
    if(n==0) return res;// 空输入直接返回高度 0

    clock_t t0=clock();
    /*
    拷贝原始输入后按 (w 升序, h 升序, id 升序) 排序：
    拷贝确保不修改调用方数组（保证多算法基准公平性）；按 w 升序使宽度 <= g 的合法候选
    在数组中构成连续前缀 [0, r]，从而能用单次 upper_bound + DSU/线段树完成选件。
    */
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),[](const Rect& a,const Rect& b){
        if(a.w!=b.w) return a.w<b.w;
        if(a.h!=b.h) return a.h<b.h;
        return a.id<b.id;
    });

    // 单独抽出连续 int 宽度数组供 upper_bound 连续访存，避免二分跨结构体步长
    vector<int> widths(n);
    for(int i=0;i<n;i++) widths[i]=sorted[i].w;

    // 仅构建当前策略所需的那一份索引结构，避免无谓的预处理开销干扰分段计时
    PrevAvailDSU dsu(policy==VFPolicy::Wide?n:0);
    TallSegTree tallTree(policy==VFPolicy::Tall?sorted:vector<Rect>{});
    clock_t t1=clock();// 预处理（排序 + 建树）计时终点

    // 一次性预留 6N+16 结点容量，避免循环中 vector 扩容搬移
    vector<SkyNode> nodes;
    nodes.reserve((size_t)6*n+16);
    auto makeNode=[&](int x,int len,long long y,int prev,int next){
        int id=(int)nodes.size();
        nodes.push_back({x,len,y,prev,next,true});
        return id;
    };

    /*
    等高邻段合并器（维护天际线规范不变式：任意两相邻存活段高度严格不等）：
    只有保持该不变式，才能保证当最低谷底无件可放时，其左右邻墙高度必严格高于当前 y，
    从而谷底抬升必定触发至少一次合并、严格减少活跃段数 S，彻底防止死循环。
    */
    auto coalesce=[&](int id){
        int L=nodes[id].prev;// 先检查左侧紧邻段
        int R=nodes[id].next;
        if(L!=-1&&nodes[L].y==nodes[id].y){
            int LL=nodes[L].prev;// 合并后新段的左邻将是 L 的左邻
            int mx=nodes[L].x;// 合并段左端点继承 L
            int mlen=nodes[L].len+nodes[id].len;// 合并段宽度为两段之和
            long long my=nodes[id].y;
            nodes[L].alive=false;// 两旧段同时懒删除
            nodes[id].alive=false;
            int m=makeNode(mx,mlen,my,LL,R);// 追加全新结点避免污染堆中旧键
            if(LL!=-1) nodes[LL].next=m;// 回填双向链指针
            if(R!=-1) nodes[R].prev=m;
            id=m;// 以合并后的新结点继续检查右侧
        }
        L=nodes[id].prev;// 重新读取可能已更新的左邻
        R=nodes[id].next;// 再检查右侧紧邻段
        if(R!=-1&&nodes[R].y==nodes[id].y){
            int RR=nodes[R].next;// 合并后新段的右邻将是 R 的右邻
            int mx=nodes[id].x;
            int mlen=nodes[id].len+nodes[R].len;
            long long my=nodes[id].y;
            nodes[id].alive=false;// 两旧段同时懒删除
            nodes[R].alive=false;
            int m=makeNode(mx,mlen,my,L,RR);
            if(L!=-1) nodes[L].next=m;
            if(RR!=-1) nodes[RR].prev=m;
            id=m;
        }
        return id;
    };

    // 初始化天际线为覆盖整个条带底部的单段 [0, W) at y=0
    ValleyMinHeap heap;
    heap.reserve((size_t)4*n+16);
    int rootId=makeNode(0,stripW,0,-1,-1);
    heap.push({0,0,rootId},res.ops);

    res.placements.reserve(n);
    int placed=0;// 已成功放置的矩形计数
    long long maxH=0;// 实时维护当前装箱最高点

    while(placed<n){
        // 跳过已被合并或分裂淘汰的懒删除历史结点，直到弹出真正的当前最低谷底
        int u=-1;
        while(!heap.empty()){
            ValleyKey cur=heap.pop(res.ops);
            if(nodes[cur.id].alive){
                u=cur.id;
                break;
            }
        }
        if(u==-1) throw runtime_error("天际线堆异常提前耗尽");

        // 在调用 makeNode 前先拷贝当前段字段到局部变量，彻底杜绝扩容引起的引用失效
        int x=nodes[u].x;
        int g=nodes[u].len;
        long long y=nodes[u].y;
        int L=nodes[u].prev;
        int R=nodes[u].next;

        // 二分定位满足 w <= g 的前缀右端下标 r（O(log N)）
        int r=(int)(upper_bound(widths.begin(),widths.end(),g)-widths.begin())-1;
        res.ops++;// 计入二分上界查询

        int pick=-1;
        if(r>=0){
            if(policy==VFPolicy::Wide){
                // 策略 W：在 [0, r] 中找下标最大的未放矩形（最宽，平局最高）
                int found=dsu.find(r+1,res.ops);
                if(found>0) pick=found-1;
            }else{
                // 策略 H：在 [0, r] 中找高度最大的未放矩形（最高，平局最宽）
                pick=tallTree.queryPrefix(r,res.ops);
            }
        }

        if(pick!=-1){
            // 命中可行矩形：记录放置并从候选索引结构中移除
            const Rect& item=sorted[pick];
            if(policy==VFPolicy::Wide) dsu.markUsed(pick,res.ops);
            else tallTree.erase(pick,res.ops);

            // 条带边界视作无限高墙 INF_Y：若谷底紧挨某侧边界，优先贴边界把余缝留向内侧矮墙
            long long yL=(L==-1?INF_Y:nodes[L].y);
            long long yR=(R==-1?INF_Y:nodes[R].y);
            // 贴高墙对齐：仅当启用 wallFlush、矩形严格窄于谷底且右墙严格高于左墙时靠右放
            bool alignRight=(wallFlush&&item.w<g&&yR>yL);
            int px=alignRight?(x+g-item.w):x;
            long long topY=y+item.h;
            if(topY>maxH) maxH=topY;

            res.placements.push_back({item.id,px,y,item.w,item.h});
            placed++;

            // 先淘汰旧谷底段，再按「恰好填满 / 靠左放置 / 靠右放置」三种拓扑重写邻接
            nodes[u].alive=false;
            if(item.w==g){
                // 恰好填满谷宽：不新增段，且新顶面可能与左右两侧同时齐平合并
                int a=makeNode(x,g,topY,L,R);
                if(L!=-1) nodes[L].next=a;
                if(R!=-1) nodes[R].prev=a;
                a=coalesce(a);
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
            }else if(!alignRight){
                // 靠左放置：左段 a 升至 topY，右段 b 保留原底高 y 作为待填窄谷
                int a=makeNode(x,item.w,topY,L,-1);
                int b=makeNode(x+item.w,g-item.w,y,a,R);
                nodes[a].next=b;
                if(L!=-1) nodes[L].next=a;
                if(R!=-1) nodes[R].prev=b;
                // 因 a.y = y+h > y = b.y，先合并 a 绝不会吞掉 b，且会自动更新 b.prev
                a=coalesce(a);
                b=coalesce(b);
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
                heap.push({nodes[b].y,nodes[b].x,b},res.ops);
            }else{
                // 靠右贴高墙放置：左段 b 保留原底高 y 紧挨较矮左墙，右段 a 升至 topY
                int b=makeNode(x,g-item.w,y,L,-1);
                int a=makeNode(x+g-item.w,item.w,topY,b,R);
                nodes[b].next=a;
                if(L!=-1) nodes[L].next=b;
                if(R!=-1) nodes[R].prev=a;
                // 同理先合并右侧抬高的 a，再检查左侧余缝 b
                a=coalesce(a);
                b=coalesce(b);
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
                heap.push({nodes[b].y,nodes[b].x,b},res.ops);
            }
        }else{
            /*
            无任何剩余矩形能放进窄谷 g：把谷底抬升至左右较矮邻墙高度 min(yL, yR)。
            因规范不变式保证邻墙严格高于 y，且全部合法输入满足 w_i <= W（必存在至少一侧邻墙），
            抬升后 coalesce 必然将本段与较矮邻墙合并，使活跃段数严格减少。
            */
            long long yL=(L==-1?INF_Y:nodes[L].y);
            long long yR=(R==-1?INF_Y:nodes[R].y);
            long long newY=(yL<yR?yL:yR);
            res.raises++;// 记录谷底抬升次数（用于分析碎片化）
            res.wasteArea+=(long long)g*(newY-y);// 记录抬升封死的面积

            nodes[u].alive=false;
            int a=makeNode(x,g,newY,L,R);
            if(L!=-1) nodes[L].next=a;
            if(R!=-1) nodes[R].prev=a;
            a=coalesce(a);
            heap.push({nodes[a].y,nodes[a].x,a},res.ops);
        }
    }

    clock_t t2=clock();// 核心循环计时终点
    res.height=maxH;
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

// 经典高度降序比较器（NFDH / FFDH / BFDH / Sleator / Skyline-BL 共用，确保排序口径统一）
bool cmpHeightDesc(const Rect& a,const Rect& b){
    if(a.h!=b.h) return a.h>b.h;
    if(a.w!=b.w) return a.w>b.w;
    return a.id<b.id;
}

} // namespace

//---------- 下界计算与独立 O(N log N) 扫描线几何校验 ----------
/*
多组分可证明下界计算：
  1. lbArea = ceil(sum(w_i*h_i) / W) 是面积守恒下界；
  2. lbHmax = max(h_i) 是单件最高下界；
  3. lbWide = sum_{2*w_i > W} h_i 是宽矩形互斥下界：任意两个宽度严格大于 W/2 的矩形
     水平投影均包含中线 x = W/2，为不重叠其纵向区间必须两两不相交，故总高度 >= lbWide。
三者取最大值 lb <= OPT，在宽物品密集区比纯面积下界紧近一倍。
*/
LowerBound computeLowerBound(int stripW,const vector<Rect>& rects){
    LowerBound lb{0,0,0,0,0.0};
    if(rects.empty()||stripW<=0) return lb;
    i128 area=0;// 用 128 位累加总面积防溢出
    long long hmax=0;
    long long wideSum=0;
    for(const Rect& r:rects){
        area+=(i128)r.w*(i128)r.h;
        if(r.h>hmax) hmax=r.h;
        // 用精确整数 2*w > W 判定严格宽于半条带，兼容奇偶条带宽度
        if(2LL*r.w>(long long)stripW) wideSum+=r.h;
    }
    lb.lbArea=(long long)((area+stripW-1)/stripW);// 整数向上取整
    lb.lbHmax=hmax;
    lb.lbWide=wideSum;
    lb.lb=max({lb.lbArea,lb.lbHmax,lb.lbWide});
    lb.areaExact=(double)area/(double)stripW;
    return lb;
}

/*
独立 O(N log N) 扫描线几何合法性校验器：
为什么不用 O(N^2) 两两枚举？因为 N=10000 时两两检查需 5e7 次判定、在批量 bench 中开销过大；
沿 x 轴做平面扫描，用有序平衡树维护当前截面上两两不相交的活跃纵向区间 [y0, y1)：
  - 同一 x 处先处理离开事件 (type=0) 再处理进入事件 (type=1)，保证仅边相切不误报；
  - 插入新区间前只需检查其直接前驱与直接后继，若均不相交即可保持全集无交不变式。
*/
bool verifyPacking(int stripW,const vector<Rect>& rects,const PackResult& res,string& err){
    int n=(int)rects.size();
    if((int)res.placements.size()!=n){
        err="放置数量不匹配：期望 "+to_string(n)+"，实际 "+to_string(res.placements.size());
        return false;
    }
    if(n==0){
        if(res.height!=0){
            err="空实例总高度应为 0";
            return false;
        }
        return true;
    }

    // 扫描线事件结构体：按 (x, type, y0, id) 排序，确保离开事件早于进入事件
    struct SweepEvent{
        int x;// 扫描线横坐标
        int type;// 0=右边界离开，1=左边界进入
        long long y0;// 纵向区间下端
        long long y1;// 纵向区间上端
        int id;// 矩形原始编号
    };
    // 平衡树中的活跃纵向区间：所有已插入区间满足两两不相交
    struct ActiveSeg{
        long long y0;
        long long y1;
        int id;
        bool operator<(const ActiveSeg& o) const{
            if(y0!=o.y0) return y0<o.y0;
            if(y1!=o.y1) return y1<o.y1;
            return id<o.id;
        }
    };

    vector<bool> seen(n,false);// 检查 0..N-1 是否不重不漏
    vector<SweepEvent> events;
    events.reserve((size_t)2*n);
    long long maxTop=0;

    for(const Placement& p:res.placements){
        if(p.id<0||p.id>=n){
            err="出现非法矩形编号 id="+to_string(p.id);
            return false;
        }
        if(seen[p.id]){
            err="矩形重复放置 id="+to_string(p.id);
            return false;
        }
        seen[p.id]=true;
        // 严格核对矩形未被旋转或篡改尺寸（标准有向条带装箱模型）
        if(p.w!=rects[p.id].w||p.h!=rects[p.id].h){
            err="矩形尺寸与原始输入不一致 id="+to_string(p.id);
            return false;
        }
        // 核对横纵坐标完全落在合法半无限条带 [0, W] x [0, +inf) 内
        if(p.x<0||p.x+p.w>stripW||p.y<0){
            err="矩形越出条带边界 id="+to_string(p.id);
            return false;
        }
        long long top=p.y+p.h;
        if(top>maxTop) maxTop=top;
        events.push_back({p.x,1,p.y,top,p.id});// 左边缘进入扫描线
        events.push_back({p.x+p.w,0,p.y,top,p.id});// 右边缘离开扫描线
    }

    // 核对算法回报的总高度与真实包络最高点完全一致，防虚报高度
    if(maxTop!=res.height){
        err="回报总高度与放置最高点不符：report="+to_string(res.height)+" actual="+to_string(maxTop);
        return false;
    }

    sort(events.begin(),events.end(),[](const SweepEvent& a,const SweepEvent& b){
        if(a.x!=b.x) return a.x<b.x;
        if(a.type!=b.type) return a.type<b.type;
        if(a.y0!=b.y0) return a.y0<b.y0;
        return a.id<b.id;
    });

    set<ActiveSeg> active;
    for(const SweepEvent& ev:events){
        ActiveSeg seg{ev.y0,ev.y1,ev.id};
        if(ev.type==0){
            active.erase(seg);// 离开扫描线后移除该纵向区间
        }else{
            auto it=active.lower_bound(seg);
            // 若存在任何重叠，必与有序集中的直接后继或直接前驱发生严格区间交叠
            if(it!=active.end()&&it->y0<ev.y1){
                err="检测到矩形重叠：id="+to_string(ev.id)+" 与 id="+to_string(it->id);
                return false;
            }
            if(it!=active.begin()){
                auto pit=prev(it);
                if(pit->y1>ev.y0){
                    err="检测到矩形重叠：id="+to_string(ev.id)+" 与 id="+to_string(pit->id);
                    return false;
                }
            }
            active.insert(seg);// 确认无交后加入活跃集合
        }
    }
    return true;
}

//---------- 经典已知条带装箱算法实现（Bonus 对照组） ----------

/*
算法 1：NFDH (Next-Fit Decreasing Height, Coffman et al. 1980)
将矩形按高度降序排好后，只维护当前最顶层：放得下则紧接右排，放不下则永久封层并
以当前矩形高度新开一层。因仅看当前层，核心扫描为线性 O(N)，总时间 O(N log N)；
但任何提前封层留下的水平空隙都无法被后续窄矩形利用，且层顶垂直空间全部浪费。
*/
PackResult packNFDH(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="nfdh";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;// 拷贝后按高度降序排序，不改原始数组
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);
    clock_t t1=clock();

    res.placements.reserve(n);
    long long shelfY=0;// 当前活跃棚架底边纵坐标
    long long totalH=0;// 已封层 + 当前层的总高度
    int curX=0;// 当前棚架已占用的水平宽度
    long long shelves=0;// 开设的棚架总数（记入 raises 列便于与天际线对比）

    for(const Rect& r:sorted){
        res.ops++;// 每件仅需 O(1) 判定是否放得进当前层
        if(shelves==0||curX+r.w>stripW){
            // 当前层放不下即刻封层：新层高度由本层第一件（最高件）决定
            shelfY=totalH;
            totalH+=r.h;
            curX=0;
            shelves++;
        }
        res.placements.push_back({r.id,curX,shelfY,r.w,r.h});
        curX+=r.w;// 推进当前层右侧前沿
    }

    clock_t t2=clock();
    res.height=totalH;
    res.raises=shelves;
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
算法 2：FFDH (First-Fit Decreasing Height, Coffman et al. 1980)
与 NFDH 相比，FFDH 永不封锁旧棚架，而是把每个矩形放入能容纳它的编号最小（最低）
棚架中，将渐近近似比上界从 2 压到 1.7。为避免在宽矩形密集时退化为 O(N^2) 线性扫层，
这里使用手写迭代最大值线段树 ShelfSegTree，使每件查询与更新严格控制在 O(log N)。
*/
PackResult packFFDH(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="ffdh";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);
    ShelfSegTree seg(n);// 线段树初始化归入预处理段，便于对比排序/建树开销
    clock_t t1=clock();

    // 每层底边与剩余宽度封装在同一结构体中，避免平行数组
    struct Shelf{
        long long y;// 该层底边纵坐标
        int rem;// 该层当前剩余可用宽度
    };
    vector<Shelf> shelves;
    shelves.reserve(n);
    res.placements.reserve(n);
    long long totalH=0;

    for(const Rect& r:sorted){
        // 在线段树上沿最左可行路径下探，O(log N) 命中最低可用棚架
        int sid=seg.findFirst(r.w,res.ops);
        if(sid!=-1){
            int px=stripW-shelves[sid].rem;// 紧接该层已有矩形右端放置
            res.placements.push_back({r.id,px,shelves[sid].y,r.w,r.h});
            shelves[sid].rem-=r.w;
            res.ops+=seg.update(sid,shelves[sid].rem);// 回写新剩余宽度到线段树
        }else{
            // 所有旧层剩余宽度均小于 r.w，在顶端新开一层（层高固定为 r.h）
            int newId=(int)shelves.size();
            shelves.push_back({totalH,stripW-r.w});
            res.placements.push_back({r.id,0,totalH,r.w,r.h});
            totalH+=r.h;
            res.ops+=seg.update(newId,stripW-r.w);// 激活新层叶子结点
        }
    }

    clock_t t2=clock();
    res.height=totalH;
    res.raises=(long long)shelves.size();
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
算法 3：BFDH (Best-Fit Decreasing Height, Coffman et al. 1980)
在所有能容纳当前矩形的旧棚架中挑选剩余宽度最小（放完后留缝最紧）的一层，
从而把较宽的残余空间留给后续中等宽度矩形。底层用红黑树 std::multiset 索引
(剩余宽度, 层号)，lower_bound({w, -1}) 在严格 O(log N) 内定位最紧棚架。
*/
PackResult packBFDH(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="bfdh";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);
    clock_t t1=clock();

    vector<long long> shelfY;// 仅记录每层底边纵坐标，剩余宽度由 multiset 实时托管
    shelfY.reserve(n);
    multiset<pair<int,int>> avail;// 按 (rem 升序, shelfId 升序) 组织全部未满棚架
    res.placements.reserve(n);
    long long totalH=0;

    for(const Rect& r:sorted){
        auto it=avail.lower_bound({r.w,-1});// 命中 >= r.w 的最小剩余宽度（平局选低层）
        res.ops++;// 记录平衡树查找（树高 O(log N)）
        if(it!=avail.end()){
            int oldRem=it->first;
            int sid=it->second;
            avail.erase(it);// 先摘除旧键值
            int px=stripW-oldRem;
            res.placements.push_back({r.id,px,shelfY[sid],r.w,r.h});
            int newRem=oldRem-r.w;
            // 仅把尚未填满的棚架重新插回平衡树，减少后续查找时的树规模
            if(newRem>0) avail.insert({newRem,sid});
            res.ops+=2;
        }else{
            // 无任何旧层能容纳 r.w，新开一层并把剩余宽度写入平衡树
            int sid=(int)shelfY.size();
            shelfY.push_back(totalH);
            res.placements.push_back({r.id,0,totalH,r.w,r.h});
            totalH+=r.h;
            int rem=stripW-r.w;
            if(rem>0) avail.insert({rem,sid});
            res.ops++;
        }
    }

    clock_t t2=clock();
    res.height=totalH;
    res.raises=(long long)shelfY.size();
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
算法 4：Sleator 分半条带算法 (Sleator 1980, Information Processing Letters)
经典非棚架绝对 2.5-近似算法（证明见报告第 2 章）：
  1. 将宽矩形 (w > floor(W/2)) 全部竖直堆叠在底部，总高 h0 <= OPT；
  2. 将窄矩形 (w <= floor(W/2)) 按高度降序，先在 y=h0 之上按全宽 W 铺出首层 S0，
     由此定出左半基线 yL = h0 + h1 与右半基线 yR = h0 + hR（hR 为首个侵入右半区的件高）；
  3. 此后把条带拆成左半 [0, halfW) 与右半 [W-halfW, W)，每轮挑基线更低一侧按 Next-Fit
     铺一整层，利用相邻层宽度之和 > W/2 的两倍充电法严格证得 H <= 2*OPT + 0.5*h_max <= 2.5*OPT。
*/
PackResult packSleator(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="sleator";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    int halfW=stripW/2;// 半宽下取整：对任意奇数 W=2k+1，w > k 等价于 w > W/2
    int rightStart=stripW-halfW;// 右半区起点，保证左右两半宽度均为 halfW 且互不重叠
    vector<Rect> wideItems,narrowItems;
    wideItems.reserve(n);
    narrowItems.reserve(n);
    for(const Rect& r:rects){
        // 严格宽于半条带的矩形不可能两件同行，直接归入底部宽件栈
        if(r.w>halfW) wideItems.push_back(r);
        else narrowItems.push_back(r);
    }
    sort(narrowItems.begin(),narrowItems.end(),cmpHeightDesc);// 窄件按高度降序排好
    clock_t t1=clock();

    res.placements.reserve(n);
    long long h0=0;// 宽件栈总高度
    long long shelves=0;

    // 阶段 1：宽矩形全部贴左壁竖直堆叠，不浪费宽件互斥下界
    for(const Rect& r:wideItems){
        res.placements.push_back({r.id,0,h0,r.w,r.h});
        h0+=r.h;
        shelves++;
        res.ops++;
    }

    // 若全部都是宽矩形，阶段 1 已直接给出精确最优解
    if(narrowItems.empty()){
        clock_t t2=clock();
        res.height=h0;
        res.raises=shelves;
        res.sortMs=elapsedMs(t0,t1);
        res.solveMs=elapsedMs(t1,t2);
        res.totalMs=elapsedMs(t0,t2);
        return res;
    }

    // 阶段 2：在 y=h0 之上按全宽 W 铺出首层 S0，同时记录跨入右半区的最高障碍高度 hR
    int idx=0;
    int m=(int)narrowItems.size();
    int curX=0;
    long long h1=narrowItems[0].h;// S0 首件（全窄件最高）决定左半初始基线
    long long hR=0;
    shelves++;
    while(idx<m&&curX+narrowItems[idx].w<=stripW){
        const Rect& r=narrowItems[idx];
        res.placements.push_back({r.id,curX,h0,r.w,r.h});
        // 因高度非增，首个右边界严格大于 rightStart 的矩形必是右半区最高障碍
        if(hR==0&&curX+r.w>rightStart) hR=r.h;
        curX+=r.w;
        idx++;
        res.ops++;
    }

    long long yL=h0+h1;// 左半子条带初始基线
    long long yR=h0+hR;// 右半子条带初始基线（若无件侵入右半则等于 h0）

    // 阶段 3：交替向基线较低的一半铺半宽层，强制两半最终高度差不超过最后一层高度
    while(idx<m){
        bool useLeft=(yL<=yR);// 平局优先填左半，保持确定性
        int baseX=useLeft?0:rightStart;
        long long baseY=useLeft?yL:yR;
        long long shelfH=narrowItems[idx].h;// 该半层高度由本半层首件决定
        int used=0;
        shelves++;
        while(idx<m&&used+narrowItems[idx].w<=halfW){
            const Rect& r=narrowItems[idx];
            res.placements.push_back({r.id,baseX+used,baseY,r.w,r.h});
            used+=r.w;
            idx++;
            res.ops++;
        }
        if(useLeft) yL+=shelfH;
        else yR+=shelfH;
    }

    clock_t t2=clock();
    res.height=max(yL,yR);// 整体总高度取左右两半最终高度的较大值
    res.raises=shelves;
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
算法 5：Skyline-BL (Skyline Bottom-Left Decreasing Height, 经典纹理图集启发式)
游戏引擎与纹理图集工具（如 Jylanki 2010 / stb_rect_pack）最常用的非棚架方法：
按高度降序静态枚举矩形，每件在当前天际线所有段左端扫描落位高度 topY 与下方空洞面积
waste，选 (topY 最小, waste 最小, x 最左) 落位并合并等高段。
由于每件都要扫描当前 S 段天际线，最坏时间复杂度为 O(N^2)（实际 O(N*S)），
用于与本文严格 O(N log N) 的动态谷底选件引擎形成「静态顺序 vs 动态选件」与
「二次级 vs 线性对数级」双维对照。
*/
PackResult packSkylineBL(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="skyline_bl";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);
    clock_t t1=clock();

    // 天际线数组元素按横坐标严格递增，无空隙覆盖 [0, stripW)
    struct Seg{
        int x;
        int len;
        long long y;
    };
    vector<Seg> sky;
    vector<Seg> nextSky;// 双缓冲避免每次重建频繁申请内存
    sky.reserve(2*n+4);
    nextSky.reserve(2*n+4);
    sky.push_back({0,stripW,0});

    res.placements.reserve(n);
    long long maxH=0;

    for(const Rect& r:sorted){
        int bestX=0;
        long long bestY=INF_Y;
        i128 bestWaste=-1;
        int sz=(int)sky.size();

        // 枚举每个天际线段左端点作为左对齐落位锚点
        for(int i=0;i<sz;i++){
            int px=sky[i].x;
            if(px+r.w>stripW) break;// 后续段左端更靠右，不可能放得下
            int rightEnd=px+r.w;
            long long topY=0;
            i128 underArea=0;
            // 单趟同时算出覆盖区间内的最高支撑面 topY 与下方已有轮廓面积 underArea
            for(int j=i;j<sz&&sky[j].x<rightEnd;j++){
                res.ops++;// 累加天际线扫描步数，直接体现 O(N*S) 增长
                if(sky[j].y>topY) topY=sky[j].y;
                int segRight=sky[j].x+sky[j].len;
                int ov=(segRight<rightEnd?segRight:rightEnd)-sky[j].x;
                underArea+=(i128)sky[j].y*(i128)ov;
            }
            // 下方被封死的空洞面积 = 支撑面以下总面积 - 原轮廓面积
            i128 waste=(i128)topY*(i128)r.w-underArea;
            if(topY<bestY||(topY==bestY&&(bestWaste<0||waste<bestWaste))){
                bestY=topY;
                bestX=px;
                bestWaste=waste;
            }
        }

        long long newTop=bestY+r.h;
        if(newTop>maxH) maxH=newTop;
        res.placements.push_back({r.id,bestX,bestY,r.w,r.h});

        // 线性扫描重建被 [bestX, bestX+r.w) 覆盖后的新天际线，并顺手合并等高邻段
        nextSky.clear();
        int placeRight=bestX+r.w;
        bool inserted=false;
        auto appendSeg=[&](int sx,int slen,long long sy){
            if(slen<=0) return;
            if(!nextSky.empty()&&nextSky.back().y==sy){
                nextSky.back().len+=slen;// 等高相邻段立即合并，压低活跃段数 S
            }else{
                nextSky.push_back({sx,slen,sy});
            }
        };

        for(const Seg& s:sky){
            int sRight=s.x+s.len;
            if(sRight<=bestX){
                appendSeg(s.x,s.len,s.y);// 完全在放置区左侧，原样保留
            }else if(s.x>=placeRight){
                if(!inserted){
                    appendSeg(bestX,r.w,newTop);// 刚好跨过放置区时插入新顶面
                    inserted=true;
                }
                appendSeg(s.x,s.len,s.y);// 完全在放置区右侧，原样保留
            }else{
                // 与放置区部分重叠：截留左右未被覆盖的残段并在中间插入新顶面
                if(s.x<bestX) appendSeg(s.x,bestX-s.x,s.y);
                if(!inserted){
                    appendSeg(bestX,r.w,newTop);
                    inserted=true;
                }
                if(sRight>placeRight) appendSeg(placeRight,sRight-placeRight,s.y);
            }
        }
        if(!inserted) appendSeg(bestX,r.w,newTop);// 防御性兜底（放置到最右端时）
        sky.swap(nextSky);// O(1) 交换双缓冲
    }

    clock_t t2=clock();
    res.height=maxH;
    res.raises=(long long)sky.size();// 记录终态活跃天际线段数供分析
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

//---------- 本文提出算法 CAS 及其消融接口 ----------

// 消融基线：关闭贴高墙对齐，仅做简单左对齐的谷底最宽适配
PackResult packVFWideLeft(int stripW,const vector<Rect>& rects){
    return runValleyFirst(stripW,rects,VFPolicy::Wide,false,"vf_wide_left");
}

// CAS 核心分支 W：贴高墙 + 谷底最宽适配（DSU O(N log N)）
PackResult packVFWide(int stripW,const vector<Rect>& rects){
    return runValleyFirst(stripW,rects,VFPolicy::Wide,true,"vf_wide");
}

// CAS 核心分支 H：贴高墙 + 谷底最高适配（迭代线段树 O(N log N)）
PackResult packVFTall(int stripW,const vector<Rect>& rects){
    return runValleyFirst(stripW,rects,VFPolicy::Tall,true,"vf_tall");
}

/*
本文提出算法：CAS (Certified Adaptive Skyline)
为什么单靠纯谷底启发式不够？
  1. 选件偏好存在分布互补：宽扁或负相关分布下 VF-Wide 优先压水平碎片明显胜出，
     而窄高或极端高方差分布下 VF-Tall 优先拉齐竖向烟囱明显胜出；
  2. 任何纯贪心天际线都缺乏严格常数级最坏近似比证明。
因此 CAS 采用两阶段结构：
  - 阶段 1：以严格 O(N log N) 运行 VF-Wide 与 VF-Tall 并取较低高度 H_sky；
  - 阶段 2：用 __int128 精确整数算术核验双理论包络证书：
      2*H_sky <= 4*LB + h_max  (保证 <= 2*OPT + 0.5*h_max <= 2.5*OPT)
      10*H_sky <= 17*LB + 10*h_max (保证 <= 1.7*OPT + h_max)
    常规实例直接零成本认证返回；仅当对抗分布打破包络时才触发 O(N log N) 的 FFDH 与
    Sleator 兜底并取四者最优，从而在严格 O(N log N) 时间内兼具优异实战比与双理论界。
*/
PackResult packCAS(int stripW,const vector<Rect>& rects){
    PackResult res{};
    int n=(int)rects.size();
    if(n==0){
        res.chosen="cas";
        return res;
    }

    clock_t t0=clock();
    PackResult rW=runValleyFirst(stripW,rects,VFPolicy::Wide,true,"vf_wide");
    PackResult rH=runValleyFirst(stripW,rects,VFPolicy::Tall,true,"vf_tall");

    // 必须在 std::move 前先汇总两分支的统计字段，避免读取已移动对象
    long long totalOps=rW.ops+rH.ops;
    double totalSort=rW.sortMs+rH.sortMs;
    double totalSolve=rW.solveMs+rH.solveMs;
    PackResult best=(rW.height<=rH.height)?std::move(rW):std::move(rH);

    // 阶段 2：计算 O(N) 紧下界并执行双包络精确整数证书检查
    LowerBound lb=computeLowerBound(stripW,rects);
    i128 H=best.height;
    i128 L=lb.lb;
    i128 hmax=lb.lbHmax;

    bool passAbs=(2*H<=4*L+hmax);// 绝对 2.5-近似与 2*OPT+0.5*h_max 证书
    bool passAsym=(10*H<=17*L+10*hmax);// 渐近 1.7*OPT+h_max 证书

    if(!passAbs||!passAsym){
        // 仅在对抗/极端实例触碰理论包络时触发兜底，记录 fallbackUsed=true 便于报告统计触发率
        best.fallbackUsed=true;
        PackResult rF=packFFDH(stripW,rects);
        PackResult rS=packSleator(stripW,rects);
        totalOps+=rF.ops+rS.ops;
        totalSort+=rF.sortMs+rS.sortMs;
        totalSolve+=rF.solveMs+rS.solveMs;
        if(rF.height<best.height){
            best=std::move(rF);
            best.fallbackUsed=true;// 保留「已触发证书回退」诊断标记
        }
        if(rS.height<best.height){
            best=std::move(rS);
            best.fallbackUsed=true;
        }
    }

    clock_t t1=clock();
    best.ops=totalOps;
    best.sortMs=totalSort;
    best.solveMs=totalSolve;
    best.totalMs=elapsedMs(t0,t1);// 以整个 CAS 外层墙钟计单次总耗时
    return best;
}

//---------- 统一定时包装器 ----------

namespace{

// 按算法标识分发单次求解调用，遇到未知名称直接抛异常避免静默走错分支
PackResult dispatchOnce(const string& algo,int stripW,const vector<Rect>& rects){
    if(algo=="nfdh") return packNFDH(stripW,rects);
    if(algo=="ffdh") return packFFDH(stripW,rects);
    if(algo=="bfdh") return packBFDH(stripW,rects);
    if(algo=="sleator") return packSleator(stripW,rects);
    if(algo=="skyline_bl") return packSkylineBL(stripW,rects);
    if(algo=="vf_wide_left") return packVFWideLeft(stripW,rects);
    if(algo=="vf_wide") return packVFWide(stripW,rects);
    if(algo=="vf_tall") return packVFTall(stripW,rects);
    if(algo=="cas") return packCAS(stripW,rects);
    throw invalid_argument("未知算法名称: "+algo);
}

} // namespace

/*
统一定时包装器：
将同一算法连续运行 repeat 次并用外层 clock() 包裹整段耗时再除以 repeat，
可把 Windows 下 1 ms 滴答量化误差压缩 repeat 倍；每次均传入只读原始 rects，
确保每次重复都包含完整拷贝与排序预处理，避免缓存热序污染。
*/
PackResult runTimed(const string& algo,int stripW,const vector<Rect>& rects,int repeat){
    if(repeat<1) repeat=1;// 至少执行一次以产出合法结果
    clock_t wall0=clock();
    double sumSort=0.0,sumSolve=0.0;
    PackResult last{};
    for(int t=0;t<repeat;t++){
        last=dispatchOnce(algo,stripW,rects);
        sumSort+=last.sortMs;
        sumSolve+=last.solveMs;
    }
    clock_t wall1=clock();
    last.totalMs=elapsedMs(wall0,wall1)/(double)repeat;// 外层均摊总耗时（最平滑）
    last.sortMs=sumSort/(double)repeat;// 内部分段均值（小规模可能触及 1 ms 下限）
    last.solveMs=sumSolve/(double)repeat;
    return last;
}
