#include"packers.h"

#include<algorithm>
#include<ctime>
#include<limits>
#include<set>
#include<stdexcept>
#include<utility>

using namespace std;

/*
总面积与证书判定统一使用 128 位整数 __int128：
避免大 N 高坐标相乘或整数证书倍数乘法（如 17*LB）溢出，同时规避浮点舍入误差。
*/
using i128=__int128;

namespace{

// 条带左右虚拟无限高墙的高度常量，避免加法溢出且严格高于任意有限矩形
const long long INF_Y=numeric_limits<long long>::max()/4;

/*
计时沿用标准 C 的 clock()（Windows 下 1 ms 粒度），
外层 runTimed 通过重复执行 repeat 次取均值平滑小规模滴答截断误差。
*/
double elapsedMs(clock_t start,clock_t end){
    return (double)(end-start)*1000.0/CLOCKS_PER_SEC;
}

//---------- 手写数据结构 1：迭代最大值线段树（FFDH 棚架查询） ----------
/*
FFDH 需要找到编号最小且剩余宽度 >= w 的已开棚架：
用 1-indexed 迭代最大值线段树维护各层剩余宽度，每次优先走左子树下探，
将朴素 O(N^2) 线性扫层加速至严格 O(N log N)。
*/
class ShelfSegTree{
private:
    int cap;// 叶子容量（>=N 的最小 2 的幂）
    vector<int> mx;// 1-indexed 区间最大剩余宽度数组

public:
    explicit ShelfSegTree(int n){
        cap=1;
        while(cap<n) cap<<=1;// 补齐满二叉树叶层
        mx.assign(2*cap,0);// 未开棚架剩余宽度置 0，不会响应任意 w>=1 查询
    }

    // 单点更新第 idx 层剩余宽度并沿父链刷新最大值，返回访问步数
    long long update(int idx,int val){
        int p=cap+idx;// 0-based 层号映射到 1-indexed 满二叉树叶结点
        mx[p]=val;// 覆盖该层最新剩余宽度
        long long steps=1;// 计入本次叶结点更新
        for(p>>=1;p>=1;p>>=1){// 逐层回溯父结点直至根结点 1
            int l=mx[p<<1],r=mx[(p<<1)|1];// 读取左右子树各自最大剩余宽度
            mx[p]=l>r?l:r;// 父结点维持区间最大剩余宽度不变式
            steps++;// 统计树高步数以验证 O(log N)
        }
        return steps;
    }

    // 查询编号最小且剩余宽度 >= need 的棚架下标；无可行层返回 -1
    int findFirst(int need,long long& ops) const{
        ops++;
        if(mx[1]<need) return -1;// 全局最大剩余宽度不足，需开新层
        int p=1;// 从根结点开始沿二叉树下探
        while(p<cap){// 尚未抵达叶层时继续二分下降
            ops++;// 每次下降对应 O(1) 比较
            // 左子树可行则必走左，保持 First-Fit 最左（最低）语义
            if(mx[p<<1]>=need) p<<=1;// 左区间存在可行层，优先取较小编号
            else p=(p<<1)|1;// 否则右区间必存在可行层（由父结点 >= need 保证）
        }
        return p-cap;// 还原 0-based 棚架下标
    }
};

//---------- 手写数据结构 2：路径压缩并查集（CAS 最宽选件分支） ----------
/*
全部矩形按 (w 升序, h 升序, id 升序) 排好后，满足 w <= g 的候选构成前缀 [0, r]，
最宽（平局最高）未放矩形即该前缀中下标最大的未放槽位。
用 1-indexed 迭代路径压缩并查集维护向左最近未放槽位（0 为耗尽哨兵），均摊 O(alpha(N))。
*/
class PrevAvailDSU{
private:
    vector<int> parent;// parent[i] 指向 <=i 的最近未放 1-based 槽位

public:
    explicit PrevAvailDSU(int n){
        parent.resize(n+1);// 0 号位作为「左侧无可用件」哨兵，1..n 对应排序下标 0..n-1
        for(int i=0;i<=n;i++) parent[i]=i;// 初始全部未放，各自指向自身
    }

    // 迭代路径压缩查询 <=x 的最大未放 1-based 下标（0 表示耗尽）
    int find(int x,long long& ops){
        int root=x;// 迭代上溯而非递归，避免极端 N 下栈深度过大
        while(parent[root]!=root){// 沿并查集指针寻找代表元
            root=parent[root];
            ops++;// 记录指针跳数用于实测均摊常数
        }
        while(x!=root){// 第二遍将沿途结点直接挂到 root 之下
            int nxt=parent[x];
            parent[x]=root;// 路径压平，平摊后续查询代价
            x=nxt;
            ops++;
        }
        ops++;// 计入终止检查
        return root;// 返回 0 代表整个前缀 [0, x-1] 均已放置
    }

    // 将 0-based 槽位 pos 标记为已用，指向其左侧最近可用槽位
    void markUsed(int pos,long long& ops){
        int idx=pos+1;// 转为 1-based 避免与 0 哨兵冲突
        parent[idx]=find(idx-1,ops);// 跨越当前槽位并合入左侧可用链
    }
};

//---------- 手写数据结构 3：迭代最大高度线段树（CAS 最高选件分支） ----------
/*
在同一排序前缀 [0, r] 中选「最高（平局最宽，即下标最大）」未放矩形：
用迭代线段树支持 O(N) 自底向上建树与严格 O(log N) 前缀最值查询/单点删除。
*/
struct TallNode{
    int h;// 区间内未放矩形最大高度，-1 表示已空
    int idx;// 对应排序数组下标（平局取大下标即更宽）
};

// 比较两个候选结点：主关键字高度更大，平局取更大下标
inline TallNode pickBetterTall(const TallNode& a,const TallNode& b){
    if(a.h!=b.h) return a.h>b.h?a:b;// 主准则优先选更高矩形以压低后续高件
    return a.idx>b.idx?a:b;// 同高时取大下标即更宽者，减少谷底碎缝
}

class TallSegTree{
private:
    int cap;// 叶子层容量（2 的幂）
    vector<TallNode> seg;// 1-indexed 线段树结点数组

public:
    explicit TallSegTree(const vector<Rect>& sorted){
        int n=(int)sorted.size();
        cap=1;
        while(cap<n) cap<<=1;// 向上取整至 2 的幂以支持位运算定位左右儿子
        seg.assign(2*cap,{-1,-1});// 虚叶子填单位元 {-1,-1}
        for(int i=0;i<n;i++) seg[cap+i]={sorted[i].h,i};// 叶子存高度与原始排序位置
        // 自底向上 O(N) 建树，省去逐点插入的 O(log N) 倍常数
        for(int i=cap-1;i>=1;i--) seg[i]=pickBetterTall(seg[i<<1],seg[(i<<1)|1]);
    }

    // 闭区间前缀 [0, r] 最大值查询，严格 O(log N)
    int queryPrefix(int r,long long& ops) const{
        if(r<0) return -1;// 无任何满足 w <= g 的候选
        int l=cap,rr=cap+r;// 将闭区间 [0, r] 映射为叶层闭区间 [cap, cap+r]
        TallNode best={-1,-1};// 单位元，保证被任意存活矩形覆盖
        while(l<=rr){// 迭代非递归区段汇聚，每轮至多收集 2 个边界结点
            ops++;
            if(l&1) best=pickBetterTall(best,seg[l++]);// 左端为右儿子则单独吸收并右移
            if(!(rr&1)) best=pickBetterTall(best,seg[rr--]);// 右端为左儿子则单独吸收并左移
            l>>=1;// 收缩至父层左边界
            rr>>=1;// 收缩至父层右边界
        }
        return best.idx;// 空区间时返回 -1
    }

    // 单点置空并刷新祖先最大值，严格 O(log N)
    void erase(int pos,long long& ops){
        int p=cap+pos;// 定位待删除矩形对应的叶结点
        seg[p]={-1,-1};// 写入空标记防止重复选中
        for(p>>=1;p>=1;p>>=1){// 沿父链自底向上重算区间最高值
            ops++;
            seg[p]=pickBetterTall(seg[p<<1],seg[(p<<1)|1]);
        }
    }
};

//---------- 手写数据结构 4：1-indexed 二叉最小堆（最低谷底调度） ----------
/*
空穴法二叉最小堆：按 (y 升序, x 升序) 弹出当前最低谷底，
既能在 siftUp / siftDown 中精确累计 ops，又减少 swap 写入次数。
*/
struct ValleyKey{
    long long y;// 谷底高度（主键）
    int x;// 谷底左端横坐标（次键）
    int id;// 对应 SkyNode 池下标
};

inline bool valleyLess(const ValleyKey& a,const ValleyKey& b){
    if(a.y!=b.y) return a.y<b.y;// 优先处理最低谷底，贴合底部优先填充原则
    return a.x<b.x;// 同高时从左向右确定性打破平局
}

class ValleyMinHeap{
private:
    vector<ValleyKey> a;// 1-indexed 堆数组，0 号位为哨兵

public:
    ValleyMinHeap(){
        a.reserve(128);
        a.push_back({0,0,-1});// 哨兵占位使堆根固定在下标 1
    }

    void reserve(size_t cap){ a.reserve(cap+1); }// 预留容量避免堆增长时反复重分配
    bool empty() const{ return a.size()<=1; }// 仅剩哨兵时堆空

    // 空穴法上滤入堆
    void push(const ValleyKey& v,long long& ops){
        a.push_back(v);// 先扩尾占位
        int idx=(int)a.size()-1;// 空穴初始位于末尾
        while(idx>1){// 尚未到达根结点时持续与父结点比较
            int p=idx>>1;// 1-indexed 父结点下标
            ops++;
            if(!valleyLess(v,a[p])) break;// 满足最小堆序则空穴定位完成
            a[idx]=a[p];// 父结点下移填穴，避免三步 swap
            idx=p;
        }
        a[idx]=v;// 新元素最终落入空穴
    }

    // 空穴法弹出最低谷底
    ValleyKey pop(long long& ops){
        ValleyKey top=a[1];// 缓存堆顶最小键
        ValleyKey last=a.back();// 取出末元素准备下滤
        a.pop_back();
        int n=(int)a.size()-1;// 当前有效堆大小
        if(n>=1){
            int idx=1;// 空穴从根开始向下沉降
            while((idx<<1)<=n){// 至少存在左儿子时继续比较
                int ch=idx<<1;
                if(ch<n&&valleyLess(a[ch+1],a[ch])) ch++;// 选更小儿子以维护堆性质
                ops++;
                if(!valleyLess(a[ch],last)) break;// 末元素不大于较小儿子则定位完成
                a[idx]=a[ch];// 较小儿子上移填穴
                idx=ch;
            }
            a[idx]=last;// 末元素落位
        }
        return top;
    }
};

//---------- 贴高墙谷底优先天际线引擎（CAS 内部双策略共用） ----------
/*
天际线每段用单个 struct SkyNode 封装坐标、高度、双向链指针与懒删除标记：
  - 任何分裂/合并都淘汰旧结点（alive=false）并分配新下标，防止堆中残留键错读；
  - 每次放置最多增 1 段，每次谷底抬升因等高合并至少减 1 段，势能分析保证全过程
    抬升次数 <= N、总分配结点 <= 6N、时间严格 O(N log N)。
*/
struct SkyNode{
    int x;// 左端点横坐标
    int len;// 水平段宽度（>0）
    long long y;// 水平段高度（>=0）
    int prev;// 左侧相邻存活段下标，-1 表示左边界
    int next;// 右侧相邻存活段下标，-1 表示右边界
    bool alive;// 懒删除标记
};

enum class VFPolicy{ Wide,Tall };// CAS 内部两条选件策略：最宽优先 vs 最高优先

PackResult runValleyFirst(int stripW,const vector<Rect>& rects,VFPolicy policy,const string& tag){
    PackResult res{};
    res.chosen=tag;// 记录分支标识供统计与 CAS 胜出分析
    int n=(int)rects.size();
    if(n==0) return res;// 空实例直接返回零高度，防止后续访问空数组

    clock_t t0=clock();
    // 拷贝原始输入后按 (w 升序, h 升序, id 升序) 排好，使可行候选构成连续前缀 [0, r]
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),[](const Rect& a,const Rect& b){
        if(a.w!=b.w) return a.w<b.w;// 宽度升序保证 w <= g 映射到前缀 [0, r]
        if(a.h!=b.h) return a.h<b.h;// 等宽时较高者下标更大，使最宽分支平局优先高件
        return a.id<b.id;// 全序化保证跨编译器排序结果确定
    });

    // 抽出连续 int 宽度数组供 upper_bound 连续访存
    vector<int> widths(n);
    for(int i=0;i<n;i++) widths[i]=sorted[i].w;// 缓存友好地支持每次 O(log N) 二分

    PrevAvailDSU dsu(policy==VFPolicy::Wide?n:0);// 仅在最宽分支构造并查集，避免多余内存
    TallSegTree tallTree(policy==VFPolicy::Tall?sorted:vector<Rect>{});// 仅在最高分支建树
    clock_t t1=clock();// 预处理（排序+建结构）耗时截止点

    vector<SkyNode> nodes;
    nodes.reserve((size_t)6*n+16);// 预留上限容量避免扩容搬移
    auto makeNode=[&](int x,int len,long long y,int prev,int next){
        int id=(int)nodes.size();// 追加分配新槽位，永不覆写历史结点以保障懒删除安全
        nodes.push_back({x,len,y,prev,next,true});
        return id;
    };

    /*
    等高邻段合并器（维护相邻存活段严格不等高的不变式）：
    保证最低谷底无件可放时两侧邻墙必严格更高，抬升后必定触发至少一次合并。
    */
    auto coalesce=[&](int id){
        int L=nodes[id].prev,R=nodes[id].next;
        if(L!=-1&&nodes[L].y==nodes[id].y){// 若与左邻段等高则合并为单段
            int LL=nodes[L].prev;
            int mx=nodes[L].x,mlen=nodes[L].len+nodes[id].len;// 合并后跨两段全宽
            long long my=nodes[id].y;
            nodes[L].alive=false;// 懒删除旧左段，堆中旧键弹出时跳过
            nodes[id].alive=false;// 懒删除旧中段
            int m=makeNode(mx,mlen,my,LL,R);// 创建新合并段接管左右指针
            if(LL!=-1) nodes[LL].next=m;// 回链更左侧邻段
            if(R!=-1) nodes[R].prev=m;// 回链右侧邻段
            id=m;// 继续用新段检查右邻
        }
        L=nodes[id].prev;
        R=nodes[id].next;
        if(R!=-1&&nodes[R].y==nodes[id].y){// 若与右邻段等高则再次合并（抬升常同时合两侧）
            int RR=nodes[R].next;
            int mx=nodes[id].x,mlen=nodes[id].len+nodes[R].len;
            long long my=nodes[id].y;
            nodes[id].alive=false;// 懒删除旧中段
            nodes[R].alive=false;// 懒删除旧右段
            int m=makeNode(mx,mlen,my,L,RR);
            if(L!=-1) nodes[L].next=m;// 维护双向链表对称指针
            if(RR!=-1) nodes[RR].prev=m;
            id=m;
        }
        return id;// 返回合并后唯一存活段下标
    };

    ValleyMinHeap heap;
    heap.reserve((size_t)4*n+16);// 每次放置或抬升至多入堆 2 个新段
    int rootId=makeNode(0,stripW,0,-1,-1);// 初始天际线为整条底边 [0, W) @ y=0
    heap.push({0,0,rootId},res.ops);

    res.placements.reserve(n);
    int placed=0;// 已完成放置的矩形计数
    long long maxH=0;// 实时维护最高顶边 y + h

    while(placed<n){
        // 弹出当前最低的存活谷底，跳过已懒删除的历史键
        int u=-1;
        while(!heap.empty()){
            ValleyKey cur=heap.pop(res.ops);
            if(nodes[cur.id].alive){// 仅接收仍存活的最新天际线段
                u=cur.id;
                break;
            }
        }
        if(u==-1) throw runtime_error("天际线堆异常提前耗尽");// 防御性断言，合法输入不可达

        // 先读取局部副本再执行 makeNode，避免引用失效
        int x=nodes[u].x,g=nodes[u].len;
        long long y=nodes[u].y;
        int L=nodes[u].prev,R=nodes[u].next;

        // O(log N) 二分定位满足 w <= g 的前缀右端 r
        int r=(int)(upper_bound(widths.begin(),widths.end(),g)-widths.begin())-1;
        res.ops++;

        int pick=-1;// 选中矩形在 sorted 中的下标，-1 表示当前谷宽放不下任何剩余件
        if(r>=0){
            if(policy==VFPolicy::Wide){
                int found=dsu.find(r+1,res.ops);// 1-based 查询 <= r+1 的最大未放槽位
                if(found>0) pick=found-1;// 跳过 0 哨兵还原 0-based 下标
            }else{
                pick=tallTree.queryPrefix(r,res.ops);// O(log N) 查前缀 [0, r] 最高件
            }
        }

        if(pick!=-1){
            const Rect& item=sorted[pick];
            if(policy==VFPolicy::Wide) dsu.markUsed(pick,res.ops);// 并查集摘除已选矩形
            else tallTree.erase(pick,res.ops);// 线段树置空已选矩形

            // 贴高墙对齐：将窄于谷底的矩形紧贴较高邻墙，把残余缝留在较矮邻墙侧减少抬升损失
            long long yL=(L==-1?INF_Y:nodes[L].y);// 条带左边界视作无限高墙
            long long yR=(R==-1?INF_Y:nodes[R].y);// 条带右边界视作无限高墙
            bool alignRight=(item.w<g&&yR>yL);// 仅右墙严格更高时右对齐，同高默认靠左
            int px=alignRight?(x+g-item.w):x;
            long long topY=y+item.h;// 放置后局部顶边高度
            if(topY>maxH) maxH=topY;

            res.placements.push_back({item.id,px,y,item.w,item.h});
            placed++;

            nodes[u].alive=false;// 旧谷底被覆盖或分裂，立即懒删除
            if(item.w==g){
                // 恰好填满谷宽：替换单段后与两侧检查等高合并
                int a=makeNode(x,g,topY,L,R);
                if(L!=-1) nodes[L].next=a;
                if(R!=-1) nodes[R].prev=a;
                a=coalesce(a);// 若新顶恰好与邻段齐平则顺势拉宽天际线
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
            }else if(!alignRight){
                // 靠左放置：左段抬升为新顶，右段保留原谷底高 y
                int a=makeNode(x,item.w,topY,L,-1);
                int b=makeNode(x+item.w,g-item.w,y,a,R);
                nodes[a].next=b;// 绑定新生成的相邻两段
                if(L!=-1) nodes[L].next=a;
                if(R!=-1) nodes[R].prev=b;
                a=coalesce(a);// 分别维护等高合并不变式
                b=coalesce(b);
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
                heap.push({nodes[b].y,nodes[b].x,b},res.ops);
            }else{
                // 靠右贴高墙：左段留作低谷，右段抬升为新顶
                int b=makeNode(x,g-item.w,y,L,-1);
                int a=makeNode(x+g-item.w,item.w,topY,b,R);
                nodes[b].next=a;// 维持从左到右的链表顺序
                if(L!=-1) nodes[L].next=b;
                if(R!=-1) nodes[R].prev=a;
                a=coalesce(a);
                b=coalesce(b);
                heap.push({nodes[a].y,nodes[a].x,a},res.ops);
                heap.push({nodes[b].y,nodes[b].x,b},res.ops);
            }
        }else{
            // 无任何剩余矩形可放入窄谷 g：抬升至较矮邻墙高度并合并，严格减少段数
            long long yL=(L==-1?INF_Y:nodes[L].y);
            long long yR=(R==-1?INF_Y:nodes[R].y);
            long long newY=(yL<yR?yL:yR);// 只抬至较矮邻墙，避免浪费可复用空间
            res.shelves++;// 借用 shelves 字段记录谷底抬升总次数（用于验证 <= N）
            nodes[u].alive=false;
            int a=makeNode(x,g,newY,L,R);
            if(L!=-1) nodes[L].next=a;
            if(R!=-1) nodes[R].prev=a;
            a=coalesce(a);// 必与至少一侧邻墙等高合并，段数严格减 1 或 2
            heap.push({nodes[a].y,nodes[a].x,a},res.ops);
        }
    }

    clock_t t2=clock();
    res.height=maxH;
    res.sortMs=elapsedMs(t0,t1);// 排序与候选索引构建耗时
    res.solveMs=elapsedMs(t1,t2);// 主天际线循环耗时
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

// 经典棚架与 Sleator 共用的高度降序比较器
bool cmpHeightDesc(const Rect& a,const Rect& b){
    if(a.h!=b.h) return a.h>b.h;// 棚架算法要求高件先开层，保障后入件不超层高
    if(a.w!=b.w) return a.w>b.w;// 同高时宽件优先，减少小件先占满层而挤出宽件
    return a.id<b.id;// 全序平局打破，保证结果与 std::sort 实现无关
}

} // namespace

//---------- 下界计算与独立 O(N log N) 扫描线几何校验 ----------

/*
计算三组分可证明下界：面积下界、单件最高下界、宽矩形互斥下界（2*w > W 的任意两件
水平投影均含中线 W/2，纵向必须互斥），取三者最大作为 OPT 的紧下界。
*/
LowerBound computeLowerBound(int stripW,const vector<Rect>& rects){
    LowerBound lb{0,0,0,0,0.0};
    if(rects.empty()||stripW<=0) return lb;// 空实例或无效条带宽度下界均为 0
    i128 area=0;// 用 128 位防大 N 乘积累加溢出
    long long hmax=0,wideSum=0;
    for(const Rect& r:rects){
        area+=(i128)r.w*(i128)r.h;
        if(r.h>hmax) hmax=r.h;// 任何合法装箱高度至少不低于最高单件
        if(2LL*r.w>(long long)stripW) wideSum+=r.h;// 严格宽于 W/2 的矩形无法两件同行
    }
    lb.lbArea=(long long)((area+stripW-1)/stripW);// 整数上取整 ceil(Area/W) 避开浮点误差
    lb.lbHmax=hmax;
    lb.lbWide=wideSum;
    lb.lb=max({lb.lbArea,lb.lbHmax,lb.lbWide});// 三组分取最大构成可证紧下界
    lb.areaExact=(double)area/(double)stripW;// 保留实数面积比用于统计对照
    return lb;
}

/*
独立 O(N log N) 扫描线几何合法性校验器：
沿 x 轴排序进入/离开事件（同一 x 处离开优先，允许边相切），用 std::set 维护当前截面
两两不相交的活跃纵向区间，只需比对前驱与后继即可判定是否存在任意二维内部重叠。
*/
bool verifyPacking(int stripW,const vector<Rect>& rects,const PackResult& res,string& err){
    int n=(int)rects.size();
    if((int)res.placements.size()!=n){// 防止漏放或多余放置
        err="放置数量不匹配";
        return false;
    }
    if(n==0){
        if(res.height!=0){ err="空实例总高度应为 0"; return false; }
        return true;
    }

    struct SweepEvent{ int x; int type; long long y0; long long y1; int id; };// type: 0 离开, 1 进入
    struct ActiveSeg{
        long long y0,y1;// 矩形在当前垂直截面上的纵向投影开区间 (y0, y1)
        int id;
        bool operator<(const ActiveSeg& o) const{
            if(y0!=o.y0) return y0<o.y0;// 按底边升序排列保证相邻区间即纵向最近邻
            if(y1!=o.y1) return y1<o.y1;
            return id<o.id;// 唯一键防止极端退化时被 set 去重吞并
        }
    };

    vector<bool> seen(n,false);// 检查 0..n-1 每个矩形恰被放置一次
    vector<SweepEvent> events;
    events.reserve((size_t)2*n);// 每个矩形产生左进入与右离开两条事件
    long long maxTop=0;

    for(const Placement& p:res.placements){
        if(p.id<0||p.id>=n||seen[p.id]){ err="矩形编号非法或重复"; return false; }
        seen[p.id]=true;
        // 核对尺寸未被旋转或篡改，且完全落在 [0, stripW] x [0, +inf) 内
        if(p.w!=rects[p.id].w||p.h!=rects[p.id].h){ err="矩形尺寸与输入不符"; return false; }
        if(p.x<0||p.x+p.w>stripW||p.y<0){ err="矩形越出条带边界"; return false; }
        long long top=p.y+p.h;
        if(top>maxTop) maxTop=top;// 独立重算实际最高顶边，防算法虚报低高度
        events.push_back({p.x,1,p.y,top,p.id});// 左边界进入
        events.push_back({p.x+p.w,0,p.y,top,p.id});// 右边界离开
    }

    if(maxTop!=res.height){ err="回报总高度与最高顶边不符"; return false; }

    sort(events.begin(),events.end(),[](const SweepEvent& a,const SweepEvent& b){
        if(a.x!=b.x) return a.x<b.x;// 沿 x 轴从左到右扫描
        if(a.type!=b.type) return a.type<b.type;// 离开事件 (0) 先于进入事件 (1)，允许边贴合
        if(a.y0!=b.y0) return a.y0<b.y0;
        return a.id<b.id;
    });

    set<ActiveSeg> active;// 平衡树维持当前截面不相交纵向区间集合
    for(const SweepEvent& ev:events){
        ActiveSeg seg{ev.y0,ev.y1,ev.id};
        if(ev.type==0){
            active.erase(seg);// 矩形右边界已过扫描线，从活跃集移除
        }else{
            auto it=active.lower_bound(seg);// O(log N) 定位直接后继
            // 活跃集合两两不相交，故任何重叠必发生在直接后继或直接前驱处
            if(it!=active.end()&&it->y0<ev.y1){ err="检测到矩形重叠"; return false; }
            if(it!=active.begin()&&prev(it)->y1>ev.y0){ err="检测到矩形重叠"; return false; }
            active.insert(seg);// 确认无交后加入活跃集
        }
    }
    return true;
}

//---------- 四个经典已知条带算法实现（Bonus 对照组） ----------

/*
NFDH (Next-Fit Decreasing Height, Coffman et al. 1980)：
高度降序排好后仅在当前最顶层顺排，放不下即封层并按当前矩形高度新开一层。
时间 O(N log N)，空间 O(N)，理论界 H <= 2*OPT + h_max。
*/
PackResult packNFDH(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="nfdh";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;// 拷贝输入以免破坏外层只读样本顺序
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);// 按高度降序保证层内后续件不超层高
    clock_t t1=clock();

    res.placements.reserve(n);
    long long shelfY=0,totalH=0,shelves=0;
    int curX=0;// 当前开放棚架已占用的最右横坐标

    for(const Rect& r:sorted){
        res.ops++;// 每件仅做 O(1) 宽度判断
        if(shelves==0||curX+r.w>stripW){
            // 当前层容不下时封层，新层高度由本层最高（首件）矩形决定
            shelfY=totalH;
            totalH+=r.h;
            curX=0;// 新棚架从条带左壁重新顺排
            shelves++;
        }
        res.placements.push_back({r.id,curX,shelfY,r.w,r.h});
        curX+=r.w;
    }

    clock_t t2=clock();
    res.height=totalH;
    res.shelves=shelves;// 记录棚架数供横向对比
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
FFDH (First-Fit Decreasing Height, Coffman et al. 1980)：
每件放入编号最小（最低）的可行既有棚架；借迭代最大值线段树将时间保持在 O(N log N)。
理论界 H <= 1.7*OPT + h_max。
*/
PackResult packFFDH(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="ffdh";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    vector<Rect> sorted=rects;
    sort(sorted.begin(),sorted.end(),cmpHeightDesc);
    ShelfSegTree seg(n);// 至多开 N 个棚架，预建固定容量最大值线段树
    clock_t t1=clock();

    struct Shelf{ long long y; int rem; };// 封装每层底边纵坐标与剩余宽度
    vector<Shelf> shelves;
    shelves.reserve(n);
    res.placements.reserve(n);
    long long totalH=0;

    for(const Rect& r:sorted){
        int sid=seg.findFirst(r.w,res.ops);// O(log N) 查最左可行层
        if(sid!=-1){
            int px=stripW-shelves[sid].rem;// 由剩余宽度反推该层下一放置横坐标
            res.placements.push_back({r.id,px,shelves[sid].y,r.w,r.h});
            shelves[sid].rem-=r.w;
            res.ops+=seg.update(sid,shelves[sid].rem);// 同步刷新线段树区间最大值
        }else{
            int newId=(int)shelves.size();// 所有旧层均放不下时在顶层新开棚架
            shelves.push_back({totalH,stripW-r.w});
            res.placements.push_back({r.id,0,totalH,r.w,r.h});
            totalH+=r.h;// 因高度降序，首件高度即为该层最终高度
            res.ops+=seg.update(newId,stripW-r.w);
        }
    }

    clock_t t2=clock();
    res.height=totalH;
    res.shelves=(long long)shelves.size();
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
BFDH (Best-Fit Decreasing Height, Coffman et al. 1980)：
放入能容纳当前矩形且残余水平缝最小的一层；用 std::multiset 维护 (rem, shelfId)
实现严格 O(N log N)，理论界同为 H <= 1.7*OPT + h_max。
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

    vector<long long> shelfY;// 按层号记录每层底边高度
    shelfY.reserve(n);
    multiset<pair<int,int>> avail;// 按剩余宽度升序、平局按低层优先
    res.placements.reserve(n);
    long long totalH=0;

    for(const Rect& r:sorted){
        auto it=avail.lower_bound({r.w,-1});// O(log N) 找满足 rem >= r.w 的最小剩余缝层
        res.ops++;
        if(it!=avail.end()){
            int oldRem=it->first,sid=it->second;
            avail.erase(it);// 先摘除旧键再插回更新后的残余缝
            res.placements.push_back({r.id,stripW-oldRem,shelfY[sid],r.w,r.h});
            int newRem=oldRem-r.w;
            if(newRem>0) avail.insert({newRem,sid});// 已满层不再留树，缩小红黑树规模
            res.ops+=2;
        }else{
            int sid=(int)shelfY.size();// 无足够宽残缝则新开一层
            shelfY.push_back(totalH);
            res.placements.push_back({r.id,0,totalH,r.w,r.h});
            totalH+=r.h;
            if(stripW-r.w>0) avail.insert({stripW-r.w,sid});// 仅非满宽首件才产生可复用残缝
            res.ops++;
        }
    }

    clock_t t2=clock();
    res.height=totalH;
    res.shelves=(long long)shelfY.size();
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

/*
Sleator 分半条带算法 (Sleator 1980)：
先将宽矩形 (w > floor(W/2)) 竖叠在底部，再按全宽铺首层 S0 确定左右半区初始基线，
之后每轮选择较低基线一侧按半宽 Next-Fit 铺层。
时间 O(N log N)，严格满足绝对界 H <= 2*OPT + 0.5*h_max <= 2.5*OPT。
*/
PackResult packSleator(int stripW,const vector<Rect>& rects){
    PackResult res{};
    res.chosen="sleator";
    int n=(int)rects.size();
    if(n==0) return res;

    clock_t t0=clock();
    int halfW=stripW/2;// 半宽下取整，兼容奇数宽度 W=2k+1
    int rightStart=stripW-halfW;// 右半起点，与左半 [0, halfW) 无交
    vector<Rect> wideItems,narrowItems;// 按是否超过半宽划分宽件与窄件
    wideItems.reserve(n);
    narrowItems.reserve(n);
    for(const Rect& r:rects){
        if(r.w>halfW) wideItems.push_back(r);// 宽件彼此水平互斥，底部竖叠不损近似界
        else narrowItems.push_back(r);
    }
    sort(narrowItems.begin(),narrowItems.end(),cmpHeightDesc);// 窄件高度降序支持半宽铺层面积下界
    clock_t t1=clock();

    res.placements.reserve(n);
    long long h0=0,shelves=0;

    // 阶段 1：宽矩形全部贴左竖叠到底部
    for(const Rect& r:wideItems){
        res.placements.push_back({r.id,0,h0,r.w,r.h});
        h0+=r.h;// 累加宽件总高，这部分直接被 lbWide 或最优解覆盖
        shelves++;
        res.ops++;
    }
    if(narrowItems.empty()){// 全宽件实例提前收尾，高度恰好等于 h0
        clock_t t2=clock();
        res.height=h0;
        res.shelves=shelves;
        res.sortMs=elapsedMs(t0,t1);
        res.solveMs=elapsedMs(t1,t2);
        res.totalMs=elapsedMs(t0,t2);
        return res;
    }

    // 阶段 2：在 y=h0 之上按全宽铺首层 S0，同时记录侵入右半区的最高矩形高度 hR
    int idx=0,m=(int)narrowItems.size(),curX=0;
    long long h1=narrowItems[0].h,hR=0;// h1 决定左半区起始基线，hR 决定右半区起始基线
    shelves++;
    while(idx<m&&curX+narrowItems[idx].w<=stripW){
        const Rect& r=narrowItems[idx];
        res.placements.push_back({r.id,curX,h0,r.w,r.h});
        if(hR==0&&curX+r.w>rightStart) hR=r.h;// 因高度非增，首个侵入者即最高障碍
        curX+=r.w;
        idx++;
        res.ops++;
    }

    long long yL=h0+h1,yR=h0+hR;// 左右半区独立推进的当前底边高度
    // 阶段 3：交替向较低基线一侧按半宽铺层，锁死两半终态高度差不超过末层高
    while(idx<m){
        bool useLeft=(yL<=yR);// 总是填补较矮一侧，维持两半高度均衡
        int baseX=useLeft?0:rightStart;
        long long baseY=useLeft?yL:yR;
        long long shelfH=narrowItems[idx].h;// 本半层高度由首个放入的窄件决定
        int used=0;
        shelves++;
        while(idx<m&&used+narrowItems[idx].w<=halfW){// 单半层内严格保证宽度不超过 halfW
            const Rect& r=narrowItems[idx];
            res.placements.push_back({r.id,baseX+used,baseY,r.w,r.h});
            used+=r.w;
            idx++;
            res.ops++;
        }
        if(useLeft) yL+=shelfH;// 仅抬升被填充的那一半基线
        else yR+=shelfH;
    }

    clock_t t2=clock();
    res.height=max(yL,yR);// 终态高度取左右半区较大值
    res.shelves=shelves;
    res.sortMs=elapsedMs(t0,t1);
    res.solveMs=elapsedMs(t1,t2);
    res.totalMs=elapsedMs(t0,t2);
    return res;
}

//---------- 本文提出算法：CAS (Certified Adaptive Skyline) ----------
/*
阶段 1 运行贴高墙谷底天际线双策略（最宽 VF-Wide + 最高 VF-Tall）取较低高度 H_sky；
阶段 2 用 __int128 精确整数算术检查双包络证书：
  2*H_sky <= 4*LB + h_max  且  10*H_sky <= 17*LB + 10*h_max；
通过则零回退直接返回，否则以 O(N log N) 的 FFDH 与 Sleator 兜底取全局最优。
*/
PackResult packCAS(int stripW,const vector<Rect>& rects){
    PackResult res{};
    int n=(int)rects.size();
    if(n==0){
        res.chosen="cas";
        return res;
    }

    clock_t t0=clock();
    PackResult rW=runValleyFirst(stripW,rects,VFPolicy::Wide,"vf_wide");// 分支 A：偏宽度互补填缝
    PackResult rH=runValleyFirst(stripW,rects,VFPolicy::Tall,"vf_tall");// 分支 B：偏压低长条高件

    // 在 std::move 前汇总两分支统计字段，避免读取已移动对象
    long long totalOps=rW.ops+rH.ops;
    double totalSort=rW.sortMs+rH.sortMs;
    double totalSolve=rW.solveMs+rH.solveMs;
    PackResult best=(rW.height<=rH.height)?std::move(rW):std::move(rH);// 等高优先保留 vf_wide

    // 双包络快速证书检验：两式同时满足即同时证得绝对 2.5 界与渐近 1.7 界
    LowerBound lb=computeLowerBound(stripW,rects);
    i128 H=best.height,L=lb.lb,hmax=lb.lbHmax;
    bool passAbs=(2*H<=4*L+hmax);// 对应 H <= 2*LB + 0.5*h_max <= 2.5*OPT
    bool passAsym=(10*H<=17*L+10*hmax);// 对应 H <= 1.7*LB + h_max

    if(!passAbs||!passAsym){
        // 仅在极端分布打破包络时触发兜底，仍保持严格 O(N log N)
        best.fallbackUsed=true;
        PackResult rF=packFFDH(stripW,rects);// 兜底保证渐近 1.7*OPT + h_max 界
        PackResult rS=packSleator(stripW,rects);// 兜底保证绝对 2*OPT + 0.5*h_max 界
        totalOps+=rF.ops+rS.ops;
        totalSort+=rF.sortMs+rS.sortMs;
        totalSolve+=rF.solveMs+rS.solveMs;
        if(rF.height<best.height){ best=std::move(rF); best.fallbackUsed=true; }
        if(rS.height<best.height){ best=std::move(rS); best.fallbackUsed=true; }
    }

    clock_t t1=clock();
    best.ops=totalOps;// 汇报包含全部运行分支的真实总操作数，不做选择性遗漏
    best.sortMs=totalSort;
    best.solveMs=totalSolve;
    best.totalMs=elapsedMs(t0,t1);
    return best;
}

//---------- 统一定时包装器 ----------

namespace{

// 按命令行算法名分发单次求解调用，便于统一计时与批量测速复用
PackResult dispatchOnce(const string& algo,int stripW,const vector<Rect>& rects){
    if(algo=="nfdh") return packNFDH(stripW,rects);
    if(algo=="ffdh") return packFFDH(stripW,rects);
    if(algo=="bfdh") return packBFDH(stripW,rects);
    if(algo=="sleator") return packSleator(stripW,rects);
    if(algo=="cas") return packCAS(stripW,rects);
    throw invalid_argument("未知算法名称: "+algo);
}

} // namespace

/*
重复执行 repeat 次并用外层 clock() 计总耗时再取均值，
压低 Windows 下 1 ms 滴答粒度误差；每次均传入只读原始输入避免预排序偏差。
*/
PackResult runTimed(const string& algo,int stripW,const vector<Rect>& rects,int repeat){
    if(repeat<1) repeat=1;// 至少执行一次以返回有效装箱解
    clock_t wall0=clock();// 外层总墙钟起点，覆盖全部 repeat 轮
    double sumSort=0.0,sumSolve=0.0;
    PackResult last{};
    for(int t=0;t<repeat;t++){
        last=dispatchOnce(algo,stripW,rects);// 每次重新拷贝并独立排序，确保轮间无缓存作弊
        sumSort+=last.sortMs;
        sumSolve+=last.solveMs;
    }
    clock_t wall1=clock();
    last.totalMs=elapsedMs(wall0,wall1)/(double)repeat;// 总均耗时优先取外层整段相除减少截断
    last.sortMs=sumSort/(double)repeat;
    last.solveMs=sumSolve/(double)repeat;
    return last;
}
