// The comparison is independent of the voice.
#include "text.h"
#include <stdio.h>
#include <stdlib.h>

static const char *const cases[][2] = {
    {"看看爷爷", "kan4kan5ye2ye5"},
    {"听听妹妹", "ting1ting5mei4mei5"},
    {"甜得很", "tian2de5hen3"},
    {"车得先开", "che1dei3xian1kai1"},
    {"得分", "de2fen1"},
    {"待在家里", "dai1zai4jia1li3"},
    {"待两天", "dai1liang3tian1"},
    {"等待客人", "deng3dai4ke4ren2"},
    {"成都", "cheng2du1"},
    {"人们都会", "ren2men5dou1hui4"},
    {"缓存246 KB", "缓存二百四十六kei1"},
    {"容量0.05GB", "容量零点零五ji4"},
    {"１２．０５　ＭＢ", "十二点零五兆"},
    {"1,024 KB", "一千零二十四kei1"},
    {"下载2 TB", "下载两ti1"},
    {"备份007MB", "备份零零七兆"},
    {"上传128 MB/s", "上传每秒一百二十八兆字节"},
    {"带宽45Mbps", "带宽每秒四十五兆比特"},
    {"容量4MiB", "容量四ai4mu5ai1bi1"},
    {"容量7Kib/s", "容量每秒七kei1ai1比特"},
    {"编号123KBX", "编号yi1er4san1KBX"},
    {"The file is 512 MB", "The file is five hundred twelve M B"},
    {"接入CPU", "接入xi1pi1you1"},
    {"打开 PDF", "打开pi1di1ai4fu5"},
    {"从A点到B点", "从ei1点到bi1点"},
    {"她说，I can help you.", "她说，i can help you."},
    {"他写 A good day.", "他写 a good day."},
    {"他用的是 MacBook", "他用的是 Mac Book"},
    {"访问HTTPServer", "访问HTTP Server"},
    {"请读red和blue。", "请读 red 和 blue。"},
    {"请你想想", "qing2ni3xiang2xiang3"},
    {"找找看", "zhao2zhao3kan4"},
    {"洗洗手", "xi2xi3shou3"},
    {"讲讲故事", "jiang2jiang3gu4shi5"},
    {"听听歌", "ting1ting5ge1"},
    {"去逛逛", "qu4guang4guang5"},
    {"哥哥姐姐", "ge1ge5jie3jie5"},
    {"奶奶", "nai3nai5"},
    {"宝宝", "bao3bao5"},
    {"慢慢说", "man4man4shuo1"},
    {"好好吃饭", "hao2hao3chi1fan4"},
    {"天天向上", "tian1tian1xiang4shang4"},
    {"想一想", "xiang3yi5xiang3"},
    {"说说笑笑", "shuo1shuo1xiao4xiao4"},
    {"找，找", "zhao3,zhao3"},
    {"想xiang5", "xiang3xiang5"},
    {"一页一页地读", "yi2ye4yi2ye4de5du2"},
    {"一层又一层地盖", "yi4ceng2you4yi4ceng2de5gai4"},
    {"一行人写了一行字", "yi4xing2ren2xie3le5yi4hang2zi4"},
    {"一行行字", "yi4hang2hang2zi4"},
    {"一只只鸟", "yi4zhi1zhi1niao3"},
    {"一排排树", "yi4pai2pai2shu4"},
    {"银行行长发言", "yin2hang2hang2zhang3fa1yan2"},
    {"长长的头发", "chang2chang2de5tou2fa4"},
    {"女儿长得真快", "nv3er2zhang3de5zhen1kuai4"},
    {"我得了奖", "wo3de2le5jiang3"},
    {"我们得先走", "wo3men5dei3xian1zou3"},
    {"他听得到", "ta1ting1de5dao4"},
    {"他受得了", "ta1shou4de5liao3"},
    {"我还得还书", "wo3hai2dei3huan2shu1"},
    {"她睡不着", "ta1shui4bu4zhao2"},
    {"握着手", "wo4zhe5shou3"},
    {"拿着手机", "na2zhe5shou3ji1"},
    {"眯着眼睛", "mi1zhe5yan3jing5"},
    {"着眼未来", "zhuo2yan3wei4lai2"},
    {"着手准备", "zhuo2shou2zhun3bei4"},
    {"沉着", "chen2zhuo2"},
    {"衣着整洁", "yi1zhuo2zheng3jie2"},
    {"了不起", "liao3bu4qi3"},
    {"我很好", "wo3hen2hao3"},
    {"你想买", "ni3xiang2mai3"},
    {"弹着琴", "tan2zhe5qin2"},
    {"听着乐曲", "ting1zhe5yue4qu3"},
    {"认真地读地图", "ren4zhen1de5du2di4tu2"},
    {"这种花很香", "zhe4zhong3hua1hen3xiang1"},
    {"种花和种菜", "zhong4hua1he2zhong4cai4"},
    {"这只是误差", "zhe4zhi3shi4wu4cha1"},
    {"出差前", "chu1chai1qian2"},
    {"数一数", "shu3yi5shu3"},
    {"调整音调", "tiao2zheng3yin1diao4"},
    {"请系好鞋带", "qing3ji4hao3xie2dai4"},
    {"重新称重", "chong2xin1cheng1zhong4"},
    {"弹吉他和弹钢琴", "tan2ji2ta1he2tan2gang1qin2"},
    {"我答应你", "wo3da1ying5ni3"},
    {"一，行人", "yi1,xing2ren2"},
    {"银行，xing2zou3", "yin2hang2,xing2zou3"},
    {"第12行", "di4shi2er4hang2"},
    {"项目的目的地", "xiang4mu4de5mu4di4di4"},
    {"的确如此", "di2que4ru2ci3"},
    {"2个小时", "两个小时"},
    {"第2次", "第二次"},
    {"12只猫", "十二只猫"},
    {"２１．５℃", "二十yi1点五摄氏度"},
    {"-14°C", "负十四摄氏度"},
    {"8:05出发", "八点零五分出发"},
    {"12:00", "十二点整"},
    {"02:16:03", "两点十六分零三秒"},
    {"2024-02-29", "二零二四年二月二十九日"},
    {"2025/1/2", "二零二五年yi1月二日"},
    {"2026年09月20日", "二零二六年九月二十日"},
    {"1002米", "一千零二米"},
    {"100010003元", "一亿零一万零三元"},
    {"100000034000元", "一千亿零三万四千元"},
    {"2026-02-29", "二零二六-零二-二九"},
    {"12:91", "yi1er4:jiu3yi1"},
    {"2.3.10", "二点三点yi1零"},
    {"编号007", "编号零零七"},
    {"2026", "er4ling2er4liu4"},
    {"电量还有25%", "电量还有百分之二十五"},
    {"当前有0.75%的误差", "当前有百分之零点七五的误差"},
    {"完成了100%", "完成了百分之一百"},
    {"她说，18 people stayed.", "她说，eighteen people stayed."},
    {"到了。3.25 hours later.", "到了。three point two five hours later."},
    {"Try again. 23分钟后", "Try again. 二十三分钟后"},
    {"See you! 2个小时", "See you! 两个小时"},
    {"有提示：25% remaining", "有提示：twenty five percent remaining"},
    {"版本更新了。12 GB of data", "版本更新了。twelve G B of data"},
    {"It is done. 6.5 MB够了", "It is done. 六点五兆够了"},
    {"预算还有1,248元", "预算还有一千二百四十八元"},
    {"We have 3,050 seats", "We have three thousand fifty seats"},
    {"下载1,234.5 MB", "下载一千二百三十四点五兆"},
    {"她发来一张one-way票", "她发来一张one way票"},
    {"请开免提，hands‑free mode", "请开免提，hands free mode"},
    {"the first—second part", "the first/second part"},
    {"使用U.S.B.连接", "使用USB连接"},
    {"打开Ｐ．Ｄ．Ｆ．文件", "打开PDF文件"},
    {"The U.S. team到了", "The U S team到了"},
    {"这里写着，CPU usage is high.", "这里写着，C P U usage is high."},
    {"她用的是 CPU。", "她用的是xi1pi1you1。"},
    {"更新。24.5%已完成", "更新。百分之二十四点wu3已完成"},
    {"I have 23 books", "I have twenty three books"},
    {"3.5 seconds", "three point five seconds"},
};

static int same(const char *a, const char *b) {
    Unit *x = NULL, *y = NULL;
    int nx, ny;
    int ok = !parse_text(a, &x, &nx) && !parse_text(b, &y, &ny) && nx == ny;
    for (int i = 0; ok && i < nx; i++)
        ok = x[i].id == y[i].id && x[i].tone == y[i].tone && x[i].pause == y[i].pause &&
             x[i].english == y[i].english && x[i].stress == y[i].stress &&
             x[i].question == y[i].question && x[i].exclamation == y[i].exclamation &&
             x[i].word == y[i].word;
    free(x);
    free(y);
    return ok;
}

int main(void) {
    int failures = 0;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        if (!same(cases[i][0], cases[i][1])) {
            fprintf(stderr, "%s != %s\n", cases[i][0], cases[i][1]);
            failures++;
        }
    }
    return failures != 0;
}
