#include"packers.h"

#include<algorithm>
#include<cstdio>
#include<cstdlib>
#include<cstring>
#include<iostream>
#include<random>
#include<string>
#include<vector>

using namespace std;

/*
主程序编译为单一可执行文件 packer.exe，承接四种入口：
  1. 无命令行参数：兼容标准 stdin/stdout 评测格式（首行 N W，随后 N 行 w_i h_i），
     默认以本文提出的 CAS 求解，校验几何合法后输出最小打包高度 H；
  2. test：内建四层正确性与理论界自检（3 组反向校验器测试、12 组手工边界与对抗用例、
     200 组固定种子随机多分布对拍、20 组中大规模压力测试）；
  3. solve <file> [algo] [--export <csv>]：单文件求解并可选导出二维装箱坐标供绘图；
  4. bench <file> [algo_group] [repeat] [--csv]：批量测速与近似比统计，供实验脚本汇总。

设计原则：
  - 每次求解完成后都必须经过独立 O(N log N) 扫描线 verifyPacking 核验无重叠与不越界，
    任意算法出错或输入违背 1 <= w_i <= W 约束时立即以非零码终止，避免静默污染实验数据；
  - 将全部自检折进 test 子命令而不额外搭建重型测试框架，符合课程单可执行文件约定。
*/

namespace{

using i128=__int128;

//---------- 统一输入读取与合法性防线 ----------
/*
自定义 64 位整数快读：
N=10000 时需读入两万个尺寸整数，课程码风不使用 ios::sync_with_stdio，
直接走 stdio fgetc 缓冲读取兼顾速度与兼容性（同时支持 stdin 与 fopen 文件流），
并允许测试文件以 # 开头书写说明行而不影响解析。
*/
bool readLL(FILE* fp,long long& out){
    int ch=fgetc(fp);
    // 跳过空白、换行及 # 注释行，兼容 Windows CRLF 与 Unix LF
    while(ch!=EOF){
        if(ch=='#'){
            while(ch!=EOF&&ch!='\n') ch=fgetc(fp);// 整行注释丢弃到换行符
        }else if((ch>='0'&&ch<='9')||ch=='-'){
            break;// 到达数字或负号起点
        }else{
            ch=fgetc(fp);
        }
    }
    if(ch==EOF) return false;// 正常读到文件末尾
    long long sgn=1;
    if(ch=='-'){
        sgn=-1;// 记录负号供上层校验器拦截非法负数尺寸
        ch=fgetc(fp);
    }
    if(ch<'0'||ch>'9') return false;// 孤立负号视为格式损坏
    long long val=0;
    while(ch>='0'&&ch<='9'){
        val=val*10+(ch-'0');
        ch=fgetc(fp);
    }
    out=val*sgn;
    return true;
}

/*
读取并校验一组 Texture Packing 实例：
输入格式为首行 N W，随后 N 行每行两个正整数 w_i h_i。
若输入缺行、尺寸非正或某矩形宽度超过条带宽度 W，立即报错停机，
防止损坏的输入把下界计算或天际线谷底抬升带入死循环。
*/
bool loadInstance(FILE* fp,int& stripW,vector<Rect>& rects,string& err){
    long long nLL=0,wLL=0;
    if(!readLL(fp,nLL)||!readLL(fp,wLL)){
        err="文件为空或缺少首行 N W";
        return false;
    }
    if(nLL<0||wLL<=0){
        err="N 不能为负且条带宽度 W 必须为正整数";
        return false;
    }
    int n=(int)nLL;
    stripW=(int)wLL;
    rects.resize(n);
    for(int i=0;i<n;i++){
        long long wi=0,hi=0;
        if(!readLL(fp,wi)||!readLL(fp,hi)){
            err="矩形条目数量不足 N 个（停在第 "+to_string(i)+" 项）";
            return false;
        }
        // 硬前提：标准无旋转模型要求每个矩形满足 1 <= w_i <= W 且 h_i >= 1
        if(wi<=0||hi<=0||wi>wLL){
            err="第 "+to_string(i)+" 个矩形尺寸非法（要求 1<=w<=W 且 h>=1）";
            return false;
        }
        rects[i]={i,(int)wi,(int)hi};// 记录原始序号 0..N-1 供校验器逐件核对
    }
    return true;
}

// 截掉路径前缀只留文件名：防止绝对路径写进 CSV，既简洁也符合 PR 互评匿名规范
string baseName(const string& path){
    size_t pos=path.find_last_of("/\\");
    return pos==string::npos?path:path.substr(pos+1);
}

/*
算法组展开映射：
  - main     ：6 个主对比算法（4 经典条带 + 经典天际线 BL + 本文 CAS）；
  - known    ：5 个已知对照算法（nfdh / ffdh / bfdh / sleator / skyline_bl）；
  - fast     ：5 个严格 O(N log N) 算法（不含最坏 O(N^2) 的 skyline_bl）；
  - ablation ：CAS 内部消融对照（vf_wide_left / vf_wide / vf_tall / cas）；
  - all      ：全部 9 个实现（主对比 + 消融）。
*/
vector<string> expandAlgos(const string& name){
    if(name=="main") return {"nfdh","ffdh","bfdh","sleator","skyline_bl","cas"};
    if(name=="known") return {"nfdh","ffdh","bfdh","sleator","skyline_bl"};
    if(name=="fast") return {"nfdh","ffdh","bfdh","sleator","cas"};
    if(name=="ablation") return {"vf_wide_left","vf_wide","vf_tall","cas"};
    if(name=="all") return {"nfdh","ffdh","bfdh","sleator","skyline_bl","vf_wide_left","vf_wide","vf_tall","cas"};
    return {name};
}

//---------- 内建自检辅助：零浪费精确 OPT 切分生成器 ----------
/*
递归断头台切分构造「精确已知 OPT = H*」的零浪费测试实例：
由于一般 2D Strip Packing 为强 NP-hard 问题，N=10000 时不可能求精确 OPT；
通过从一块 W x targetH 完整画布出发反复一分为二直至恰好 N 块，可使所有子块面积和
严格等于 W * targetH，且切分本身给出高度为 targetH 的无重叠装箱，从而在任意规模下
都能拿到无下界松弛误差的精确最优值 OPT = targetH。
*/
vector<Rect> makeZeroWaste(int stripW,int targetH,int n,mt19937& rng){
    struct Piece{ int w; int h; };// 切分过程中的临时画布子块
    vector<Piece> pieces;
    pieces.reserve(n);
    pieces.push_back({stripW,targetH});// 从整块无浪费目标画布起步
    while((int)pieces.size()<n){
        // 按「面积 * 随机抖动因子」挑选待切块，兼顾大块优先拆分与最终尺寸分布多样性
        int bestIdx=-1;
        long long bestScore=-1;
        for(int i=0;i<(int)pieces.size();i++){
            if(pieces[i].w<=1&&pieces[i].h<=1) continue;// 1x1 不可再分
            long long area=(long long)pieces[i].w*pieces[i].h;
            long long noise=(long long)(rng()%1000+500);
            long long sc=area*noise;
            if(sc>bestScore){
                bestScore=sc;
                bestIdx=i;
            }
        }
        if(bestIdx==-1) break;// 画布已全拆成 1x1 时提前停止
        Piece cur=pieces[bestIdx];
        pieces[bestIdx]=pieces.back();// O(1) 交换尾部弹出待切块
        pieces.pop_back();

        bool canV=(cur.w>=2);// 是否允许竖切
        bool canH=(cur.h>=2);// 是否允许横切
        bool cutV=(canV&&canH)?(rng()%2==0):canV;

        if(cutV){
            int cut=1+(int)(rng()%(cur.w-1));// 随机内部竖切点，保证两子块宽度均 >= 1
            pieces.push_back({cut,cur.h});
            pieces.push_back({cur.w-cut,cur.h});
        }else{
            int cut=1+(int)(rng()%(cur.h-1));// 随机内部横切点，保证两子块高度均 >= 1
            pieces.push_back({cur.w,cut});
            pieces.push_back({cur.w,cur.h-cut});
        }
    }
    shuffle(pieces.begin(),pieces.end(),rng);// 打乱切分顺序消除构造轨迹相关性
    vector<Rect> out;
    out.reserve(pieces.size());
    for(int i=0;i<(int)pieces.size();i++) out.push_back({i,pieces[i].w,pieces[i].h});
    return out;
}

//---------- 四层综合校验核心逻辑 ----------
/*
统一校验单个实例上的全部待测算法（四道硬门禁）：
  1. 几何合法性：每个算法必须通过独立 O(N log N) 扫描线 verifyPacking；
  2. 下界一致性：任意算法高度不得低于综合紧下界 lb（低于下界说明必有隐藏重叠或下界公式错误）；
  3. 精确理论界核验：
     - NFDH   : W * H <= 2 * Area + W * h_max（Coffman et al. 1980）
     - Sleator: 2 * H <= 4 * LB + h_max（Sleator 1980，绝对 2.5-近似）
     - CAS    : 2 * H <= 4 * LB + h_max 且不劣于两个内部谷底策略（回退时还不劣于 FFDH/Sleator）
  4. 平凡精确最优用例：要求所有算法严格命中 exactOpt。
*/
bool checkInstance(const string& tag,int stripW,const vector<Rect>& rects,const vector<string>& algos,
                   bool hasExactOpt,long long exactOpt,bool mustMatchExact){
    LowerBound lb=computeLowerBound(stripW,rects);
    i128 totalArea=0;
    for(const Rect& r:rects) totalArea+=(i128)r.w*(i128)r.h;

    // 反向核对下界自身绝不能超过已知精确 OPT
    if(hasExactOpt&&lb.lb>exactOpt){
        cerr<<"[FAIL] "<<tag<<" 下界大于已知精确 OPT: lb="<<lb.lb<<" opt="<<exactOpt<<"\n";
        return false;
    }

    long long hWide=-1,hTall=-1,hFfdh=-1,hSleator=-1,hCas=-1;// 记录跨算法比对所需高度
    bool casFb=false;

    for(const string& algo:algos){
        PackResult res=runTimed(algo,stripW,rects,1);
        string err;
        // 门禁 1：独立扫描线核验不重叠、不越界、不错尺寸、不漏件
        if(!verifyPacking(stripW,rects,res,err)){
            cerr<<"[FAIL] "<<tag<<" 算法 "<<algo<<" 几何校验失败: "<<err<<"\n";
            return false;
        }
        // 门禁 2：任何合法解高度必不低于综合紧下界 lb
        if(res.height<lb.lb){
            cerr<<"[FAIL] "<<tag<<" 算法 "<<algo<<" 高度低于理论下界: H="<<res.height<<" < LB="<<lb.lb<<"\n";
            return false;
        }
        // 门禁 3：对零浪费精确 OPT 用例额外核验 H >= OPT
        if(hasExactOpt&&res.height<exactOpt){
            cerr<<"[FAIL] "<<tag<<" 算法 "<<algo<<" 高度低于精确 OPT: H="<<res.height<<" < OPT="<<exactOpt<<"\n";
            return false;
        }
        // 门禁 4：平凡精确用例（如空集、单件、W=1、全满宽）要求严格命中 OPT
        if(mustMatchExact&&res.height!=exactOpt){
            cerr<<"[FAIL] "<<tag<<" 算法 "<<algo<<" 未达到平凡精确最优: H="<<res.height<<" != OPT="<<exactOpt<<"\n";
            return false;
        }
        // 理论界 1：NFDH 满足精确整数界 W * H_NFDH <= 2 * Area + W * h_max
        if(algo=="nfdh"&&!rects.empty()){
            if((i128)stripW*(i128)res.height>2*totalArea+(i128)stripW*(i128)lb.lbHmax){
                cerr<<"[FAIL] "<<tag<<" NFDH 违反理论界 2*Area/W + h_max\n";
                return false;
            }
        }
        // 理论界 2：Sleator 满足精确整数绝对界 2 * H_Sleator <= 4 * LB + h_max (<= 2.5*OPT)
        if(algo=="sleator"&&!rects.empty()){
            if(2*(i128)res.height>4*(i128)lb.lb+(i128)lb.lbHmax){
                cerr<<"[FAIL] "<<tag<<" Sleator 违反绝对理论界 2*LB + 0.5*h_max: H="
                    <<res.height<<" LB="<<lb.lb<<" hmax="<<lb.lbHmax<<"\n";
                return false;
            }
        }
        // 理论界 3：本文 CAS 同样严格满足 2 * H_CAS <= 4 * LB + h_max
        if(algo=="cas"&&!rects.empty()){
            if(2*(i128)res.height>4*(i128)lb.lb+(i128)lb.lbHmax){
                cerr<<"[FAIL] "<<tag<<" CAS 违反绝对理论界 2*LB + 0.5*h_max\n";
                return false;
            }
            hCas=res.height;
            casFb=res.fallbackUsed;
        }
        // 暂存各分支高度，循环结束后验证 CAS 相对其子策略的单调不劣性
        if(algo=="vf_wide") hWide=res.height;
        if(algo=="vf_tall") hTall=res.height;
        if(algo=="ffdh") hFfdh=res.height;
        if(algo=="sleator") hSleator=res.height;
    }

    // 跨算法一致性：CAS 必不劣于其内部天际线双策略；触发回退时必不劣于 FFDH 与 Sleator
    if(hCas>=0&&hWide>=0&&hTall>=0){
        long long skyBest=min(hWide,hTall);// 阶段 1 两谷底策略的较优高度
        if(hCas>skyBest){
            cerr<<"[FAIL] "<<tag<<" CAS 高度劣于内部天际线最优: cas="<<hCas<<" sky="<<skyBest<<"\n";
            return false;
        }
        // 当理论证书触发回退后，CAS 取四策略最小值，不得劣于任一兜底算法
        if(casFb&&hFfdh>=0&&hSleator>=0){
            if(hCas>min(hFfdh,hSleator)){
                cerr<<"[FAIL] "<<tag<<" CAS 触发回退后仍劣于兜底算法\n";
                return false;
            }
        }
    }
    return true;
}

/*
反向验证扫描线校验器本身（防止校验器形同虚设）：
构造三类故意损坏的布局（内部重叠、超宽越界、漏放重复），
确认 verifyPacking 能 100% 准确拦截而不是永远返回 true。
*/
bool testVerifierNegatives(){
    vector<Rect> rects={{0,4,5},{1,4,5}};
    /*
    反向校验 1：构造两矩形在 [2,4) x [1,5) 发生内部交叠的非法布局，
    确认扫描线遇到活跃区间重叠时能立即返回 false。
    */
    PackResult badOverlap{};
    badOverlap.height=6;
    badOverlap.placements={{0,0,0,4,5},{1,2,1,4,5}};
    string err;
    if(verifyPacking(10,rects,badOverlap,err)){
        cerr<<"[FAIL] 扫描线校验器漏放了重叠布局！\n";
        return false;
    }

    /*
    反向校验 2：构造 1 号矩形右边缘 7+4=11 超出条带宽度 W=10 的越界布局，
    确认边界检查生效。
    */
    PackResult badBound{};
    badBound.height=5;
    badBound.placements={{0,0,0,4,5},{1,7,0,4,5}};
    if(verifyPacking(10,rects,badBound,err)){
        cerr<<"[FAIL] 扫描线校验器漏放了越界布局！\n";
        return false;
    }

    /*
    反向校验 3：构造 0 号矩形重复放置、1 号矩形缺失的损坏布局，
    确认编号唯一性与完备性检查生效。
    */
    PackResult badDup{};
    badDup.height=5;
    badDup.placements={{0,0,0,4,5},{0,4,0,4,5}};
    if(verifyPacking(10,rects,badDup,err)){
        cerr<<"[FAIL] 扫描线校验器漏放了重复编号布局！\n";
        return false;
    }
    return true;
}

/*
执行完整四层内建自检：
  - 第 0 层：扫描线校验器自身反向验证（3/3）；
  - 第 1 层：12 组手工边界、精确 OPT、奇偶宽与对抗陷阱用例；
  - 第 2 层：固定种子 20261130 的 200 组随机多分布全算法对拍（N in [1,120]）；
  - 第 3 层：20 组中大规模压力对拍（N 从 500 到 4500，交替测试偶宽 1024 与素数宽 997）。
*/
int runSelfTests(){
    const vector<string> allAlgos=expandAlgos("all");
    const vector<string> mainAlgos=expandAlgos("main");

    if(!testVerifierNegatives()) return 1;// 校验器自身先过关，后续全部校验结论才可信

    struct HandCase{
        string name;// 用例编号与测试目的标签
        int stripW;// 条带宽度 W
        vector<Rect> rects;// 矩形列表
        bool hasOpt;// 是否已知精确最优高度
        long long opt;// 已知精确最优高度
        bool mustExact;// 平凡用例是否要求全部算法精确命中 opt
    };
    auto makeRects=[](const vector<pair<int,int>>& wh){
        vector<Rect> r;
        for(int i=0;i<(int)wh.size();i++) r.push_back({i,wh[i].first,wh[i].second});
        return r;
    };

    // 12 组手工边界用例：覆盖退化边界、精确 OPT、奇偶条带宽与对抗陷阱
    vector<HandCase> fixedCases={
        // T01: 退化空集，核验零项不除零、不访空堆
        {"T01_empty",100,{},true,0,true},
        // T02: 单矩形，任何合理算法都必须直接给出该件高度
        {"T02_single",100,makeRects({{37,53}}),true,53,true},
        // T03: W=1 退化为一维纯竖直堆叠，同时测试 Sleator halfW=0 分支
        {"T03_unit_W",1,makeRects({{1,5},{1,3},{1,7},{1,2}}),true,17,true},
        // T04: 全部满宽 w=W，每件独占一行，核验不误触宽件合并边界
        {"T04_full_width",50,makeRects({{50,10},{50,20},{50,15}}),true,45,true},
        // T05: 宽度总和恰好等于 W，检验单行严丝合缝贴合且不越界
        {"T05_exact_row",100,makeRects({{30,10},{40,10},{30,10}}),true,10,true},
        // T06: 奇数条带宽度 W=99，专门核验 Sleator 左右半宽 floor(W/2)=49 无中缝重叠
        {"T06_odd_W_split",99,makeRects({{50,20},{50,15},{49,12},{49,12},{49,8},{49,8}}),false,0,false},
        // T07: 全部满足 w=51 > W/2，验证宽件下界 LB_wide=50 精确紧贴最优解
        {"T07_wide_cliff",100,makeRects({{51,10},{51,10},{51,10},{51,10},{51,10}}),true,50,true},
        // T08: 2x2 零浪费拼接，已知精确 OPT=10
        {"T08_exact_2x2",10,makeRects({{6,4},{4,4},{3,6},{7,6}}),true,10,false},
        // T09: 34+33+33 经典 1/3 拼配陷阱，最宽优先易误配 34+34 留 32 废缝
        {"T09_triplet_34",100,makeRects({{34,50},{34,50},{33,50},{33,50},{33,50},{33,50}}),true,100,false},
        // T10: 单件巨高 h_max=100 混入矮块，验证棚架 +h_max 效应与天际线回填能力
        {"T10_large_hmax",100,makeRects({{10,100},{90,10},{50,10},{50,10},{50,10},{50,10}}),false,0,false},
        // T11: 宽扁与窄高强负相关混排，考验 VF-Wide 与 VF-Tall 互补性
        {"T11_anti_corr",100,makeRects({{95,4},{90,5},{85,6},{8,80},{9,75},{7,70},{10,65}}),false,0,false},
        // T12: 2 的幂次贴图装入 W=64，模拟真实 GPU Mipmap 纹理图集
        {"T12_pow2_exact",64,makeRects({{32,32},{32,16},{32,16},{16,16},{16,16},{16,16},{16,16}}),true,48,false},
    };

    for(const HandCase& tc:fixedCases){
        if(!checkInstance(tc.name,tc.stripW,tc.rects,allAlgos,tc.hasOpt,tc.opt,tc.mustExact)) return 1;
    }

    // 第 2 层：200 组固定种子随机对拍，轮换 6 种不同分布与奇偶条带宽度
    mt19937 rng(20261130);// 固定随机种子确保任意机器复现完全一致的对拍序列
    for(int t=0;t<200;t++){
        int n=1+(int)(rng()%120);// 小中规模覆盖离散边界与多行装箱过渡区
        // 交替产生偶宽与奇宽，专门暴露中线取整偏差
        int stripW=(t%2==0)?(20+(int)(rng()%200)*2):(21+(int)(rng()%200)*2);
        int mode=t%6;// 轮换 6 种分布以覆盖各类退化与对抗形态
        vector<Rect> rects;
        bool hasOpt=false;
        long long exactOpt=0;

        if(mode==5&&stripW>=4){
            // 模式 5：递归断头台切分，携带精确已知 OPT，直接检验无松弛间隙下的表现
            exactOpt=20+(int)(rng()%300);
            rects=makeZeroWaste(stripW,(int)exactOpt,n,rng);
            hasOpt=true;
        }else{
            rects.reserve(n);
            for(int i=0;i<n;i++){
                int w=1,h=1;
                if(mode==0){
                    // 模式 0：全幅均匀随机，检验常规分布下的稳定性
                    w=1+(int)(rng()%stripW);
                    h=1+(int)(rng()%200);
                }else if(mode==1){
                    // 模式 1：宽物品密集区 (0.45W ~ 0.85W)，考验宽件下界与 Sleator 切分
                    int lo=max(1,(int)(stripW*0.45));
                    int hi=max(lo,(int)(stripW*0.85));
                    w=lo+(int)(rng()%(hi-lo+1));
                    h=10+(int)(rng()%150);
                }else if(mode==2){
                    // 模式 2：宽高强负相关（宽扁条与窄高柱混排），考验两类选件策略互补
                    if(i%2==0){
                        w=max(1,(int)(stripW*0.6))+(int)(rng()%max(1,(int)(stripW*0.4)));
                        if(w>stripW) w=stripW;// 截断防超宽越界
                        h=1+(int)(rng()%15);
                    }else{
                        w=1+(int)(rng()%max(1,stripW/6));
                        h=80+(int)(rng()%200);
                    }
                }else if(mode==3){
                    // 模式 3：极端高度方差（少数巨高矩形 + 大量扁平碎片），考验 +h_max 边界
                    w=1+(int)(rng()%max(1,stripW/2));
                    h=(i<2)?(300+(int)(rng()%500)):(1+(int)(rng()%20));
                }else{
                    // 模式 4：1/3 拼配陷阱，考验谷底抬升与高墙对齐
                    int a=stripW/3+1;
                    int b=max(1,(stripW-a)/2);
                    w=(i%3==0)?min(stripW,a):b;
                    h=20+(int)(rng()%80);
                }
                rects.push_back({i,w,h});
            }
        }
        // 每组都在全部 9 个算法上同步执行扫描线校验与理论界核验
        if(!checkInstance("R_"+to_string(t),stripW,rects,allAlgos,hasOpt,exactOpt,false)) return 1;
    }

    // 第 3 层：20 组中大规模压力对拍（N=500..4500），核验大规模下扫描线与数据结构零故障
    for(int t=0;t<20;t++){
        int n=500+(t%5)*1000;// 依次覆盖 500, 1500, 2500, 3500, 4500
        int stripW=(t%2==0)?1024:997;// 交替使用 2 的幂与素数条带宽度
        vector<Rect> rects;
        bool hasOpt=false;
        long long exactOpt=0;
        if(t%4==0){
            // 大规模零浪费精确 OPT 压力测：同时核验切分生成器与打包器在高 N 下不溢栈
            exactOpt=4000;
            rects=makeZeroWaste(stripW,(int)exactOpt,n,rng);
            hasOpt=true;
        }else{
            // 大规模均匀分布压力测：核验所有主对比算法在数千件规模下的无重叠性
            rects.reserve(n);
            for(int i=0;i<n;i++){
                int w=10+(int)(rng()%(stripW/2));
                int h=10+(int)(rng()%300);
                rects.push_back({i,w,h});
            }
        }
        if(!checkInstance("L_"+to_string(t),stripW,rects,mainAlgos,hasOpt,exactOpt,false)) return 1;
    }

    cout<<"ALL TESTS PASSED (verifier 3/3 + fixed 12/12 + random 200/200 + large 20/20).\n";
    return 0;
}

//---------- 可视化导出与命令行帮助 ----------

/*
将完整二维装箱坐标导出为标准 CSV，供 plot.py 渲染真实 2D 纹理图集对比图：
每行记录 id,x,y,w,h,strip_w,total_h，包含总高度与条带宽度便于画图脚本直接统一纵轴比例，
避免跨算法对比时因各自缩放纵轴造成视觉误导。
*/
bool exportLayoutCSV(const string& outPath,int stripW,const PackResult& res){
    FILE* fp=fopen(outPath.c_str(),"w");
    if(!fp) return false;// 打开失败交由上层打印诊断并以非零码退出
    fprintf(fp,"id,x,y,w,h,strip_w,total_h\n");
    for(const Placement& p:res.placements){
        fprintf(fp,"%d,%d,%lld,%d,%d,%d,%lld\n",p.id,p.x,p.y,p.w,p.h,stripW,res.height);
    }
    fclose(fp);
    return true;
}

/*
打印命令行使用说明到 stderr（避免污染 stdout 的评测或 CSV 管道输出）：
列出标准评测模式、自检 test、单文件 solve 与批量基准 bench 的全部参数约定。
*/
void printUsage(){
    cerr<<"用法:\n"
        <<"  packer                           从 stdin 读入 (N W + N 行 w h)，以 CAS 输出最小高度 H\n"
        <<"  packer test                      运行全部内置几何校验与理论界自检\n"
        <<"  packer solve <file> [algo] [--export <csv>]  求解单文件并校验，可选导出布局坐标\n"
        <<"  packer bench <file> [group] [repeat] [--csv] 批量测速与近似比统计\n"
        <<"    algo/group: nfdh | ffdh | bfdh | sleator | skyline_bl | vf_wide_left | vf_wide | vf_tall | cas\n"
        <<"                main | known | fast | ablation | all\n";
}

} // namespace

//---------- 主入口 ----------
int main(int argc,char** argv){
    // 模式 1：无参数标准 stdin/stdout 入口（默认采用本文提出的 CAS 算法）
    if(argc==1){
        int stripW=0;
        vector<Rect> rects;
        string err;
        if(!loadInstance(stdin,stripW,rects,err)){
            cerr<<"[ERROR] 输入解析失败: "<<err<<"\n";
            return 1;
        }
        PackResult res=packCAS(stripW,rects);
        // 即便在标准评测模式也做 O(N log N) 几何复核，确保绝不输出非法解
        if(!verifyPacking(stripW,rects,res,err)){
            cerr<<"[ERROR] 内部校验失败: "<<err<<"\n";
            return 1;
        }
        printf("%lld\n",res.height);
        return 0;
    }

    string cmd=argv[1];
    // 模式 2：全套内建正确性与理论界自检
    if(cmd=="test") return runSelfTests();

    // 模式 3：单文件求解（可指定单个算法或组名，并支持 --export 导出二维坐标）
    if(cmd=="solve"){
        if(argc<3){
            printUsage();// 缺少输入文件路径时给出用法并报非零码
            return 1;
        }
        string filePath=argv[2];
        // 若第 3 参数不是 -- 选项则视作算法名，缺省默认用本文提出的 cas
        string algoArg=(argc>=4&&strncmp(argv[3],"--",2)!=0)?argv[3]:"cas";
        string exportPath="";
        for(int i=3;i<argc;i++){
            if(string(argv[i])=="--export"&&i+1<argc){
                exportPath=argv[i+1];// 记录二维坐标 CSV 输出路径，供绘图脚本直接读取
                i++;
            }
        }
        FILE* fp=fopen(filePath.c_str(),"r");
        if(!fp){
            cerr<<"[ERROR] 无法打开输入文件: "<<filePath<<"\n";
            return 1;
        }
        int stripW=0;
        vector<Rect> rects;
        string err;
        bool ok=loadInstance(fp,stripW,rects,err);// 读入并核验 1<=w<=W 合法性
        fclose(fp);
        if(!ok){
            cerr<<"[ERROR] 解析失败: "<<err<<"\n";
            return 1;
        }

        // 先算多组分下界，后续所有算法共享同一下界基线输出 H/Area 与 H/LB
        LowerBound lb=computeLowerBound(stripW,rects);
        vector<string> algos=expandAlgos(algoArg);
        for(const string& algo:algos){
            PackResult res=runTimed(algo,stripW,rects,1);
            // 任何求解器在打印前都必须通过独立扫描线无重叠校验
            if(!verifyPacking(stripW,rects,res,err)){
                cerr<<"[ERROR] "<<algo<<" 几何校验失败: "<<err<<"\n";
                return 1;
            }
            // 计算相对纯面积下界与综合紧下界的双口径比值，避免空实例除零
            double rArea=lb.areaExact>0.0?(double)res.height/lb.areaExact:1.0;
            double rLB=lb.lb>0?(double)res.height/(double)lb.lb:1.0;
            printf("%-13s H=%-8lld LB=%-8lld H/Area=%.4f H/LB=%.4f total=%.3fms ops=%lld chosen=%s fb=%d\n",
                   algo.c_str(),res.height,lb.lb,rArea,rLB,res.totalMs,res.ops,
                   res.chosen.c_str(),res.fallbackUsed?1:0);
            // 仅当指定单个算法时写出坐标文件，防止组模式反复覆盖同一路径
            if(!exportPath.empty()&&algos.size()==1){
                if(!exportLayoutCSV(exportPath,stripW,res)){
                    cerr<<"[ERROR] 无法写出布局文件: "<<exportPath<<"\n";
                    return 1;
                }
            }
        }
        return 0;
    }

    // 模式 4：批量基准测速与近似比统计（支持 --csv 输出供 Python 实验管线汇总）
    if(cmd=="bench"){
        if(argc<3){
            printUsage();
            return 1;
        }
        string filePath=argv[2];
        string groupArg="main";// 缺省跑全部 6 个主对比算法（4 经典条带 + Skyline-BL + CAS）
        int repeat=1;// 缺省重复 1 次；小规模由 run_bench.py 拉高至 10~200 次平滑 1 ms 滴答
        bool csvMode=false;
        vector<string> posArgs;// 过滤掉 --csv 标志后再按位置解析 group 与 repeat
        for(int i=3;i<argc;i++){
            if(string(argv[i])=="--csv") csvMode=true;
            else posArgs.push_back(argv[i]);
        }
        if(posArgs.size()>=1) groupArg=posArgs[0];
        if(posArgs.size()>=2) repeat=max(1,atoi(posArgs[1].c_str()));// 防止非法非正数导致零次循环

        FILE* fp=fopen(filePath.c_str(),"r");
        if(!fp){
            cerr<<"[ERROR] 无法打开输入文件: "<<filePath<<"\n";
            return 1;
        }
        int stripW=0;
        vector<Rect> rects;
        string err;
        bool ok=loadInstance(fp,stripW,rects,err);
        fclose(fp);
        if(!ok){
            cerr<<"[ERROR] 解析失败: "<<err<<"\n";
            return 1;
        }

        // 一次读入后对同组全部算法复用同一只读 rects，保证横向对比口径完全一致
        LowerBound lb=computeLowerBound(stripW,rects);
        string cname=baseName(filePath);// 仅保留裸文件名，杜绝绝对路径泄露
        vector<string> algos=expandAlgos(groupArg);

        for(const string& algo:algos){
            PackResult res=runTimed(algo,stripW,rects,repeat);
            // 每组基准输出前强制做几何合法性与下界一致性双重核验，防静默脏数据入表
            if(!verifyPacking(stripW,rects,res,err)){
                cerr<<"[ERROR] "<<cname<<" "<<algo<<" 几何校验失败: "<<err<<"\n";
                return 1;
            }
            if(res.height<lb.lb){
                cerr<<"[ERROR] "<<cname<<" "<<algo<<" 高度低于理论下界\n";
                return 1;
            }
            double rArea=lb.areaExact>0.0?(double)res.height/lb.areaExact:1.0;
            double rLB=lb.lb>0?(double)res.height/(double)lb.lb:1.0;
            if(csvMode){
                // 19 列 CSV，与 code/tools/run_bench.py 表头严格一一对应
                printf("%s,%s,%d,%d,%lld,%lld,%lld,%lld,%lld,%.6f,%.6f,%d,%.4f,%.4f,%.4f,%lld,%lld,%d,%s\n",
                       algo.c_str(),cname.c_str(),(int)rects.size(),stripW,res.height,
                       lb.lbArea,lb.lbHmax,lb.lbWide,lb.lb,rArea,rLB,repeat,
                       res.sortMs,res.solveMs,res.totalMs,res.ops,res.raises,
                       res.fallbackUsed?1:0,res.chosen.c_str());
            }else{
                // 终端人类可读摘要，便于交互式抽查单组用例表现
                printf("%-13s case=%-20s N=%-6d H=%-8lld LB=%-8lld H/LB=%.4f total=%.3fms ops=%lld\n",
                       algo.c_str(),cname.c_str(),(int)rects.size(),res.height,lb.lb,rLB,res.totalMs,res.ops);
            }
        }
        return 0;
    }

    printUsage();
    return 1;
}
