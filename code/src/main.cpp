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
主程序编译为单一可执行文件 packer.exe，支持四种入口：
  1. 无参数：从 stdin 读入 (N W 与 N 行 w_i h_i)，默认以 CAS 求解并输出高度 H；
  2. test：内建正确性与理论界自检（校验器反向 3 组 + 手工边界 10 组 + 随机 200 组 + 大规模 20 组）；
  3. solve <file> [algo] [--export <csv>]：单文件求解并校验，可选导出二维装箱坐标；
  4. bench <file> [algo|all|known] [repeat] [--csv]：批量测速与近似比输出。

每次求解均经过独立 O(N log N) 扫描线 verifyPacking 强检无重叠与不越界，
任何非法输入或几何冲突立刻以非零退出码终止。
*/

namespace{

using i128=__int128;

//---------- 统一输入读取与合法性检查 ----------
/*
自定义 stdio 整数快读（不使用 ios::sync_with_stdio）：
自动跳过空白、换行与 # 注释行，兼容 Windows CRLF 与 Unix LF。
*/
bool readLL(FILE* fp,long long& out){
    int ch=fgetc(fp);
    while(ch!=EOF){
        if(ch=='#'){
            while(ch!=EOF&&ch!='\n') ch=fgetc(fp);// 整行注释直接丢弃
        }else if((ch>='0'&&ch<='9')||ch=='-'){
            break;// 找到整数起始字符（数字或负号）
        }else{
            ch=fgetc(fp);// 跳过空白字符与换行符
        }
    }
    if(ch==EOF) return false;// 已到流末尾，通知外层停止读入
    long long sgn=1;
    if(ch=='-'){
        sgn=-1;// 支持读入负值以便外层精准报出「尺寸非法」而非静默截断
        ch=fgetc(fp);
    }
    if(ch<'0'||ch>'9') return false;// 孤立负号视为格式错误
    long long val=0;
    while(ch>='0'&&ch<='9'){
        val=val*10+(ch-'0');// 十进制逐位累加，避免 fscanf 缓冲行为差异
        ch=fgetc(fp);
    }
    out=val*sgn;
    return true;
}

// 读入实例并强制核验 1 <= w_i <= W 与 h_i >= 1，防止非法尺寸把算法带入未定义行为
bool loadInstance(FILE* fp,int& stripW,vector<Rect>& rects,string& err){
    long long nLL=0,wLL=0;
    if(!readLL(fp,nLL)||!readLL(fp,wLL)){
        err="文件为空或缺少首行 N W";
        return false;
    }
    if(nLL<0||wLL<=0){// 允许 N=0 测空集边界，但禁止负数量或非正条带宽度
        err="N 不能为负且条带宽度 W 必须为正整数";
        return false;
    }
    int n=(int)nLL;
    stripW=(int)wLL;
    rects.resize(n);
    for(int i=0;i<n;i++){
        long long wi=0,hi=0;
        if(!readLL(fp,wi)||!readLL(fp,hi)){
            err="矩形条目不足 N 个";// 防截断文件造成静默补零
            return false;
        }
        if(wi<=0||hi<=0||wi>wLL){// 题目不允许旋转，故宽度严格不可超过 W
            err="矩形尺寸非法（要求 1<=w<=W 且 h>=1）";
            return false;
        }
        rects[i]={i,(int)wi,(int)hi};// 按输入行序赋予 0-based 唯一编号
    }
    return true;
}

// 仅保留裸文件名，避免绝对路径写入 CSV 造成环境信息泄露
string baseName(const string& path){
    size_t pos=path.find_last_of("/\\");// 兼容 Windows 反斜杠与 POSIX 正斜杠
    return pos==string::npos?path:path.substr(pos+1);
}

// 展开算法组：all 跑全部 5 个算法，known 跑 4 个经典对照算法
vector<string> expandAlgos(const string& name){
    if(name=="all"||name=="main") return {"nfdh","ffdh","bfdh","sleator","cas"};// 含 4 经典 + CAS
    if(name=="known") return {"nfdh","ffdh","bfdh","sleator"};// 仅跑经典对照组
    return {name};// 单个算法名称原样透传
}

//---------- 内建自检：零浪费切分与多门禁核验 ----------
/*
递归断头台切分：从完整 W x targetH 画布反复一分为二直至恰好 N 块，
保证所有子块面积和严格等于 W * targetH 且存在高度 targetH 的无重叠拼合，
从而在大规模下也能获得精确 OPT = targetH。
*/
vector<Rect> makeZeroWaste(int stripW,int targetH,int n,mt19937& rng){
    struct Piece{ int w; int h; };
    vector<Piece> pieces;
    pieces.reserve(n);
    pieces.push_back({stripW,targetH});// 初始为完整无浪费画布
    while((int)pieces.size()<n){
        // 挑选较大可切块加随机扰动拆分，兼顾尺寸多样性
        int bestIdx=-1;
        long long bestScore=-1;
        for(int i=0;i<(int)pieces.size();i++){
            if(pieces[i].w<=1&&pieces[i].h<=1) continue;// 1x1 单元块不可再分
            long long sc=(long long)pieces[i].w*pieces[i].h*(long long)(rng()%1000+500);// 面积加权随机抽样
            if(sc>bestScore){ bestScore=sc; bestIdx=i; }
        }
        if(bestIdx==-1) break;// 所有子块均退化为 1x1 时提前停止
        Piece cur=pieces[bestIdx];
        pieces[bestIdx]=pieces.back();// O(1) 尾覆盖删除待切块
        pieces.pop_back();

        bool canV=(cur.w>=2),canH=(cur.h>=2);// 判断纵切与横切可行性
        bool cutV=(canV&&canH)?(rng()%2==0):canV;// 双向可切时等概率随机方向
        if(cutV){
            int cut=1+(int)(rng()%(cur.w-1));// 保证左右两子块宽度均为正整数
            pieces.push_back({cut,cur.h});// 左侧子块沿用原高度
            pieces.push_back({cur.w-cut,cur.h});// 右侧子块补足剩余宽度
        }else{
            int cut=1+(int)(rng()%(cur.h-1));// 保证上下两子块高度均为正整数
            pieces.push_back({cur.w,cut});// 下侧子块沿用原宽度
            pieces.push_back({cur.w,cur.h-cut});// 上侧子块补足剩余高度
        }
    }
    shuffle(pieces.begin(),pieces.end(),rng);// 打乱切分顺序消除构造轨迹
    vector<Rect> out;
    out.reserve(pieces.size());
    for(int i=0;i<(int)pieces.size();i++) out.push_back({i,pieces[i].w,pieces[i].h});// 赋予 0-based 编号
    return out;
}

/*
统一核验单个实例上的全部 5 个算法：
  1. 全部通过独立扫描线 verifyPacking（无重叠、不越界、尺寸一致）；
  2. 高度不低于三组分紧下界 lb（及已知精确 opt）；
  3. 逐项核对理论近似比硬上界（NFDH <= 2*Area/W + h_max，Sleator/CAS <= 2*LB + 0.5*h_max）。
*/
bool checkInstance(const string& tag,int stripW,const vector<Rect>& rects,
                   bool hasExactOpt,long long exactOpt,bool mustMatchExact){
    const vector<string> algos={"nfdh","ffdh","bfdh","sleator","cas"};
    LowerBound lb=computeLowerBound(stripW,rects);
    i128 totalArea=0;// 128 位精确总面积供 NFDH 整数不等式检验
    for(const Rect& r:rects) totalArea+=(i128)r.w*(i128)r.h;
    if(hasExactOpt&&lb.lb>exactOpt){// 若下界反超精确解则说明下界公式本身有误
        cerr<<"[FAIL] "<<tag<<" 下界超过已知精确 OPT\n";
        return false;
    }

    for(const string& algo:algos){
        PackResult res=runTimed(algo,stripW,rects,1);
        string err;
        if(!verifyPacking(stripW,rects,res,err)){// 几何合法性硬门禁
            cerr<<"[FAIL] "<<tag<<" "<<algo<<" 几何校验失败: "<<err<<"\n";
            return false;
        }
        if(res.height<lb.lb||(hasExactOpt&&res.height<exactOpt)){// 合法解绝不可低于紧下界或精确 OPT
            cerr<<"[FAIL] "<<tag<<" "<<algo<<" 高度低于理论下界\n";
            return false;
        }
        if(mustMatchExact&&res.height!=exactOpt){// 平凡退化边界必须命中唯一最优高
            cerr<<"[FAIL] "<<tag<<" "<<algo<<" 未命中平凡精确最优\n";
            return false;
        }
        // 精确整数核对 NFDH 理论界：W*H <= 2*Area + W*h_max
        if(algo=="nfdh"&&!rects.empty()){
            if((i128)stripW*(i128)res.height>2*totalArea+(i128)stripW*(i128)lb.lbHmax){
                cerr<<"[FAIL] "<<tag<<" NFDH 违反理论界\n";
                return false;
            }
        }
        // 精确整数核对 Sleator 与 CAS 的绝对界：2*H <= 4*LB + h_max (<= 2.5*OPT)
        if((algo=="sleator"||algo=="cas")&&!rects.empty()){
            if(2*(i128)res.height>4*(i128)lb.lb+(i128)lb.lbHmax){
                cerr<<"[FAIL] "<<tag<<" "<<algo<<" 违反绝对 2.5-近似界\n";
                return false;
            }
        }
    }
    return true;
}

/*
反向测试扫描线校验器本身：故意喂入重叠、越界与重复编号三类破损布局，
确认 verifyPacking 全部准确拦截而不是永远返回 true。
*/
bool testVerifierNegatives(){
    vector<Rect> rects={{0,4,5},{1,4,5}};
    string err;
    // 破损 1：内部重叠
    PackResult badOverlap{6,0,0,0,0,0,false,"",{{0,0,0,4,5},{1,2,1,4,5}}};
    if(verifyPacking(10,rects,badOverlap,err)) return false;// 必须检出二维重叠
    // 破损 2：超出右边界 W=10
    PackResult badBound{5,0,0,0,0,0,false,"",{{0,0,0,4,5},{1,7,0,4,5}}};
    if(verifyPacking(10,rects,badBound,err)) return false;// 必须检出 x+w > W
    // 破损 3：重复放置 0 号、缺失 1 号
    PackResult badDup{5,0,0,0,0,0,false,"",{{0,0,0,4,5},{0,4,0,4,5}}};
    if(verifyPacking(10,rects,badDup,err)) return false;// 必须检出编号重复/漏件
    return true;
}

/*
四层自动自检：
  - 第 0 层：校验器反向拦截（3/3）；
  - 第 1 层：10 组手工边界用例（空集、单件、W=1、满宽、奇宽、宽件断崖、精确拼合等）；
  - 第 2 层：固定种子 20261130 的 200 组随机多分布对拍（N in [1,120]，奇偶宽交替）；
  - 第 3 层：20 组中大规模压力测试（N = 500..4500）。
*/
int runSelfTests(){
    if(!testVerifierNegatives()){
        cerr<<"[FAIL] 扫描线校验器反向验证失败\n";
        return 1;
    }

    struct HandCase{ string name; int stripW; vector<Rect> rects; bool hasOpt; long long opt; bool mustExact; };
    auto mk=[](const vector<pair<int,int>>& wh){// 快捷构造带连续编号的矩形数组
        vector<Rect> r;
        for(int i=0;i<(int)wh.size();i++) r.push_back({i,wh[i].first,wh[i].second});
        return r;
    };

    vector<HandCase> fixedCases={
        {"T01_empty",100,{},true,0,true},// 空集防除零
        {"T02_single",100,mk({{37,53}}),true,53,true},// 单件最优
        {"T03_unit_W",1,mk({{1,5},{1,3},{1,7},{1,2}}),true,17,true},// W=1 退化竖排
        {"T04_full_W",50,mk({{50,10},{50,20},{50,15}}),true,45,true},// 全部满宽
        {"T05_exact_row",100,mk({{30,10},{40,10},{30,10}}),true,10,true},// 单行严丝合缝
        {"T06_odd_W",99,mk({{50,20},{50,15},{49,12},{49,12},{49,8},{49,8}}),false,0,false},// 奇宽中线边界
        {"T07_wide_cliff",100,mk({{51,10},{51,10},{51,10},{51,10},{51,10}}),true,50,true},// 全宽件互斥下界
        {"T08_exact_2x2",10,mk({{6,4},{4,4},{3,6},{7,6}}),true,10,false},// 零浪费精确拼接
        {"T09_anti_corr",100,mk({{95,4},{90,5},{85,6},{8,80},{9,75},{7,70}}),false,0,false},// 宽扁窄高混排
        {"T10_pow2",64,mk({{32,32},{32,16},{32,16},{16,16},{16,16},{16,16},{16,16}}),true,48,false},// 2 的幂次拼接
    };
    for(const HandCase& tc:fixedCases){
        if(!checkInstance(tc.name,tc.stripW,tc.rects,tc.hasOpt,tc.opt,tc.mustExact)) return 1;
    }

    mt19937 rng(20261130);// 固定种子保证可复现
    for(int t=0;t<200;t++){
        int n=1+(int)(rng()%120);// 随机规模覆盖极小到百级实例
        int stripW=(t%2==0)?(20+(int)(rng()%200)*2):(21+(int)(rng()%200)*2);// 交替测试奇偶条带宽度
        int mode=t%5;// 轮换 5 种典型病态/随机分布
        vector<Rect> rects;
        bool hasOpt=false;
        long long exactOpt=0;
        if(mode==4&&stripW>=4){
            exactOpt=20+(int)(rng()%300);// 精确 OPT 已知的零浪费切分样本
            rects=makeZeroWaste(stripW,(int)exactOpt,n,rng);
            hasOpt=true;
        }else{
            rects.reserve(n);
            for(int i=0;i<n;i++){
                int w=1,h=1;
                if(mode==0){
                    w=1+(int)(rng()%stripW);// 全宽均匀分布
                    h=1+(int)(rng()%200);// 均匀中等高度
                }else if(mode==1){
                    // 宽件密集区
                    int lo=max(1,(int)(stripW*0.45)),hi=max(lo,(int)(stripW*0.85));// 跨 W/2 互斥线抽样
                    w=lo+(int)(rng()%(hi-lo+1));
                    h=10+(int)(rng()%150);
                }else if(mode==2){
                    // 宽高强负相关
                    if(i%2==0){ w=min(stripW,max(1,(int)(stripW*0.6))+(int)(rng()%max(1,(int)(stripW*0.4)))); h=1+(int)(rng()%15); }// 宽而矮条块
                    else{ w=1+(int)(rng()%max(1,stripW/6)); h=80+(int)(rng()%200); }// 窄而高条块
                }else{
                    // 极端高度方差
                    w=1+(int)(rng()%max(1,stripW/2));// 保持半宽以内便于对比棚架层顶损耗
                    h=(i<2)?(300+(int)(rng()%500)):(1+(int)(rng()%20));// 少数超高件混大量矮件
                }
                rects.push_back({i,w,h});
            }
        }
        if(!checkInstance("R_"+to_string(t),stripW,rects,hasOpt,exactOpt,false)) return 1;// 任一随机组失败即终止
    }

    for(int t=0;t<20;t++){
        int n=500+(t%5)*1000;// 覆盖 500..4500 规模
        int stripW=(t%2==0)?1024:997;// 交替 2 的幂与素数宽
        vector<Rect> rects;
        bool hasOpt=false;
        long long exactOpt=0;
        if(t%4==0){
            exactOpt=4000;// 大规模零浪费实例检验高 N 下天际线池与证书稳定性
            rects=makeZeroWaste(stripW,(int)exactOpt,n,rng);
            hasOpt=true;
        }else{
            rects.reserve(n);
            for(int i=0;i<n;i++) rects.push_back({i,10+(int)(rng()%(stripW/2)),10+(int)(rng()%300)});// 随机中大规模样本
        }
        if(!checkInstance("L_"+to_string(t),stripW,rects,hasOpt,exactOpt,false)) return 1;// 核验大规模压力组
    }

    cout<<"ALL TESTS PASSED (verifier 3/3 + fixed 10/10 + random 200/200 + large 20/20).\n";
    return 0;
}

// 导出二维坐标 CSV 供 plot.py 绘制真实装箱布局图
bool exportLayoutCSV(const string& outPath,int stripW,const PackResult& res){
    FILE* fp=fopen(outPath.c_str(),"w");
    if(!fp) return false;
    fprintf(fp,"id,x,y,w,h,strip_w,total_h\n");// 表头固定字段供绘图脚本解析
    for(const Placement& p:res.placements){
        fprintf(fp,"%d,%d,%lld,%d,%d,%d,%lld\n",p.id,p.x,p.y,p.w,p.h,stripW,res.height);
    }
    fclose(fp);
    return true;
}

// 输出命令行帮助说明（参数非法或缺失时调用）
void printUsage(){
    cerr<<"用法:\n"
        <<"  packer                                       从 stdin 读入并默认以 CAS 输出高度 H\n"
        <<"  packer test                                  运行四层内置正确性与理论界自检\n"
        <<"  packer solve <file> [algo] [--export <csv>]  求解单文件并校验，可选导出坐标\n"
        <<"  packer bench <file> [group] [repeat] [--csv] 批量测速与近似比输出\n"
        <<"    algo/group: nfdh | ffdh | bfdh | sleator | cas | known | all\n";
}

} // namespace

//---------- 主入口 ----------
int main(int argc,char** argv){
    // 模式 1：无参数标准 stdin/stdout 入口（默认采用 CAS）
    if(argc==1){
        int stripW=0;
        vector<Rect> rects;
        string err;
        if(!loadInstance(stdin,stripW,rects,err)){ cerr<<"[ERROR] "<<err<<"\n"; return 1; }
        PackResult res=packCAS(stripW,rects);// 默认选用双包络认证算法 CAS
        if(!verifyPacking(stripW,rects,res,err)){ cerr<<"[ERROR] "<<err<<"\n"; return 1; }// 输出前强校验
        printf("%lld\n",res.height);
        return 0;
    }

    string cmd=argv[1];
    if(cmd=="test") return runSelfTests();// 模式 2：执行四层全自动正确性自检

    // 模式 3：单文件求解（支持 --export 导出二维坐标）
    if(cmd=="solve"){
        if(argc<3){ printUsage(); return 1; }
        string filePath=argv[2];
        string algoArg=(argc>=4&&strncmp(argv[3],"--",2)!=0)?argv[3]:"cas";// 未指明算法时默认跑 CAS
        string exportPath="";
        for(int i=3;i<argc;i++){
            if(string(argv[i])=="--export"&&i+1<argc){ exportPath=argv[i+1]; i++; }// 提取布局导出路径
        }
        FILE* fp=fopen(filePath.c_str(),"r");
        if(!fp){ cerr<<"[ERROR] 无法打开文件: "<<filePath<<"\n"; return 1; }
        int stripW=0;
        vector<Rect> rects;
        string err;
        bool ok=loadInstance(fp,stripW,rects,err);
        fclose(fp);
        if(!ok){ cerr<<"[ERROR] "<<err<<"\n"; return 1; }

        LowerBound lb=computeLowerBound(stripW,rects);
        vector<string> algos=expandAlgos(algoArg);
        for(const string& algo:algos){
            PackResult res=runTimed(algo,stripW,rects,1);
            if(!verifyPacking(stripW,rects,res,err)){ cerr<<"[ERROR] "<<algo<<": "<<err<<"\n"; return 1; }
            double rArea=lb.areaExact>0.0?(double)res.height/lb.areaExact:1.0;// 空实例防除零约定比值为 1
            double rLB=lb.lb>0?(double)res.height/(double)lb.lb:1.0;
            printf("%-8s H=%-8lld LB=%-8lld H/Area=%.4f H/LB=%.4f total=%.3fms ops=%lld chosen=%s fb=%d\n",
                   algo.c_str(),res.height,lb.lb,rArea,rLB,res.totalMs,res.ops,
                   res.chosen.c_str(),res.fallbackUsed?1:0);
            if(!exportPath.empty()&&algos.size()==1){// 仅单算法求解时写出坐标，防止多算法互相覆盖
                if(!exportLayoutCSV(exportPath,stripW,res)){ cerr<<"[ERROR] 无法写出布局文件\n"; return 1; }
            }
        }
        return 0;
    }

    // 模式 4：批量基准测速与近似比统计（支持 --csv 输出供 Python 实验脚本汇总）
    if(cmd=="bench"){
        if(argc<3){ printUsage(); return 1; }
        string filePath=argv[2];
        string groupArg="all";// 默认对比全部 5 个算法
        int repeat=1;// 默认单次执行，小规模由脚本传入较大 repeat 平滑计时
        bool csvMode=false;
        vector<string> posArgs;
        for(int i=3;i<argc;i++){
            if(string(argv[i])=="--csv") csvMode=true;// 兼容 --csv 出现在任意参数位置
            else posArgs.push_back(argv[i]);
        }
        if(posArgs.size()>=1) groupArg=posArgs[0];
        if(posArgs.size()>=2) repeat=max(1,atoi(posArgs[1].c_str()));// 下界钳制为 1 防止除零

        FILE* fp=fopen(filePath.c_str(),"r");
        if(!fp){ cerr<<"[ERROR] 无法打开文件: "<<filePath<<"\n"; return 1; }
        int stripW=0;
        vector<Rect> rects;
        string err;
        bool ok=loadInstance(fp,stripW,rects,err);
        fclose(fp);
        if(!ok){ cerr<<"[ERROR] "<<err<<"\n"; return 1; }

        LowerBound lb=computeLowerBound(stripW,rects);
        string cname=baseName(filePath);// 仅留文件名，杜绝本机绝对路径入表
        vector<string> algos=expandAlgos(groupArg);

        for(const string& algo:algos){
            PackResult res=runTimed(algo,stripW,rects,repeat);
            // 每次基准跑测均强制经过扫描线几何核验与下界一致性检查
            if(!verifyPacking(stripW,rects,res,err)){ cerr<<"[ERROR] "<<cname<<" "<<algo<<": "<<err<<"\n"; return 1; }
            if(res.height<lb.lb){ cerr<<"[ERROR] "<<cname<<" "<<algo<<" 高度低于理论下界\n"; return 1; }
            double rArea=lb.areaExact>0.0?(double)res.height/lb.areaExact:1.0;
            double rLB=lb.lb>0?(double)res.height/(double)lb.lb:1.0;
            if(csvMode){// 机器可读格式，与 run_bench.py 字段顺序严格对应
                printf("%s,%s,%d,%d,%lld,%lld,%lld,%lld,%lld,%.6f,%.6f,%d,%.4f,%.4f,%.4f,%lld,%lld,%d,%s\n",
                       algo.c_str(),cname.c_str(),(int)rects.size(),stripW,res.height,
                       lb.lbArea,lb.lbHmax,lb.lbWide,lb.lb,rArea,rLB,repeat,
                       res.sortMs,res.solveMs,res.totalMs,res.ops,res.shelves,
                       res.fallbackUsed?1:0,res.chosen.c_str());
            }else{// 人类可读对齐摘要，便于命令行直接抽查
                printf("%-8s case=%-20s N=%-6d H=%-8lld LB=%-8lld H/LB=%.4f total=%.3fms ops=%lld\n",
                       algo.c_str(),cname.c_str(),(int)rects.size(),res.height,lb.lb,rLB,res.totalMs,res.ops);
            }
        }
        return 0;
    }

    printUsage();// 未匹配已知子命令时提示用法并以非零码退出
    return 1;
}
