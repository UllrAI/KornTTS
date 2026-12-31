// Local disambiguation after the shared two-character lexicon and before sandhi.
// The caller already splits on pauses and language changes. A zero Han value
// (explicit pinyin or a code digit) never receives a lexical override.
// b and p precede the current character c, q and r follow it.
static const char *context_reading(unsigned b, unsigned p, unsigned c, unsigned q, unsigned r) {
    switch (c) {
    case U'的':
        if (p == U'目' && !contains("节项科题条栏类", b)) return "di4";
        if (q == U'确' && !contains("认定切", r)) return "di2";
        break;
    case U'得':
        // A result complement takes de even before 到 or 出. In 得到 an
        // explicit subject can otherwise trigger the modal reading from 我得.
        if (contains("觉记显晓舍懂说听看走过做笑睡跑变长玩写读吃喝起唱跳飞学穿买卖带来去回拿进开忙"
                     "累高快慢好急热冷乐吓气疼兴受想找作",
                     p))
            return "de5";
        if (contains("获取博赢值难心不求所", p) ||
            contains("到知出分失奖意手力体病罪救胜益以主票名了", q))
            return "de2";
        if (contains("我你他她们还总就都可也先又非只", p) || (!p && q)) return "dei3";
        if (contains("很真太特不多", q)) return "de5";
        // Modal before an action or an adverb, after excluding result complements.
        if (contains("先再赶早点去回等换提前抓留带走动做问看仔认加买坐快花", q) ||
            (q && q == r && contains("慢好细轻常", q))) return "dei3";
        break;
    case U'待':
        if (contains("等期款招接优看对善亏虐", p) || contains("遇客人命办业定", q))
            return "dai4";
        if (contains("在了着过一两三几多下到会", q) || (p == U'一' && q == U'就'))
            return "dai1";
        break;
    case U'都':
        if (contains("京首成大古国", p) && !contains("家们", b)) break;
        if (contains("会要能得没想愿可以不是好来走在说知道看给怕吃有被像", q))
            return "dou1";
        break;
    case U'个':
        if (contains("一两几每这那哪某半", p) && !contains("性体别", q)) return "ge5";
        break;
    case U'了':
        if (q == U'不' && contains("起得", r)) return "liao3";
        if (p == U'得' && contains("受做吃喝走睡看去来管办装跑", b)) return "liao3";
        if (p == U'为' && q == U'解' && contains("决开答释除救", r)) return "le5";
        break;
    case U'着':
        if ((contains("不得", p) && contains("睡找看听摸够穿吃点接猜", b)) || contains("烧点", p))
            return "zhao2";
        // A progressive verb can be followed by the first syllable of a noun.
        // Do not merge across this boundary into 着手, 着眼 or 着力.
        if (contains("握牵拎拿拖挥拉挽扶抱伸举带戴托按捏搓攥捧提闭睁眨瞪眯蒙遮盯望贴接擦揉"
                     "趴看瞧听跟笑捂指划弹顶背靠捡端抬",
                     p) && contains("眼手力", q))
            return "zhe5";
        if (contains("衣沉执附", p) || (p == U'穿' && contains("得打讲整", q))) return "zhuo2";
        if (contains("眼力想实手迷", q) && !contains("看听跟", p))
            return q == U'迷' ? "zhao2" : "zhuo2";
        break;
    case U'地':
        // Reduplicated adjectives and common adjectival suffixes.
        if (contains("图铁球理震址", q)) return "di4";
        if (p && (p == b || contains("然烈切慎奋快猛细", p) ||
                  (p == U'心' && contains("小开安耐专真用热", b)) || (p == U'真' && b == U'认') ||
                  (p == U'兴' && b == U'高') || (p == U'意' && contains("注特随故满有", b))))
            return "de5";
        break;
    case U'为':
        if (contains("定称名改列化转分选设誉更较", p) || contains("主例首题准期宜限数难", q))
            return "wei2";
        break;
    case U'还':
        if (contains("债贷清", q) && !(q == U'清' && contains("楚醒晰", r))) return "huan2";
        break;
    case U'行':
        if ((p == U'一' && q == U'人') ||
            (p == U'同' && (contains("手路伴您你他她我起", b) || contains("前出去", q))))
            return "xing2";
        if (contains("行同内外", p) && contains("走驶进程动", q)) return "xing2";
        if (contains("二两三四五六七八九十几每这那", p) &&
            (contains("字诗文数代", q) || b == U'第' || b == U'十' || p == U'两'))
            return "hang2";
        if (contains("隔换另", p) && q != U'动') return "hang2";
        break;
    case U'长':
        // Titles and growth verbs take priority over 长期 / 长时间.
        if (contains("校队班市县厅部局院师组行厂站店科家船村区馆会生增成", p)) return "zhang3";
        if (p == c || contains("细狭修超更较过够真", p) ||
            contains("长时方条宽空夜假袖裤裙篇文跑年鸣颈椅廊征河途", q))
            return "chang2";
        if (q == U'一' && contains("点些", r)) return "chang2";
        break;
    case U'重':
        if (contains("尊慎注郑体看负严", p)) return "zhong4";
        if (p == U'双' || (p == U'多' && q && !contains("要吗呢啊", q) && b != U'有') ||
            contains("组演修算获唱拍申叠考审游生塑构", q))
            return "chong2";
        break;
    case U'种':
        if (contains("一二两三四五六七八九十几多每各种这那哪某", p)) return "zhong3";
        if (contains("菜草地粮水瓜豆稻麦果", q) || contains("耕播栽", p)) return "zhong4";
        break;
    case U'只':
        if (q == U'是' && contains("这那", p)) return "zhi3";
        if (contains("二四五六七八九十百千万", p)) return "zhi1";
        break;
    case U'发':
        if (contains("展现生表出布明言挥动送放行", q)) break;
        if (contains("头理短染洗美卷剪长", p) || contains("型丝梢", q)) return "fa4";
        break;
    case U'乐':
        if (contains("管器配", p) || contains("手理迷坛声", q)) return "yue4";
        break;
    case U'曲':
        if (contains("歌乐戏插奏舞编作名", p) || contains("子调谱目风", q)) return "qu3";
        break;
    case U'弹':
        if (q == U'着' && contains("琴钢吉琵古", r)) return "tan2";
        if ((q == U'钢' && r == U'琴') || (q == U'吉' && r == U'他') ||
            (q == U'琵' && r == U'琶') || (q == U'古' && contains("琴筝", r)))
            return "tan2";
        break;
    case U'数':
        if ((q == U'不' && contains("清完尽过", r)) || (q == U'得' && r == U'清') ||
            (p == U'一' && b == c) || q == U'到')
            return "shu3";
        break;
    case U'系':
        if (q == U'着' && contains("绳带围领红", r)) return "ji4";
        if (!contains("联关体直旁", p) && contains("好上紧住鞋安", q)) return "ji4";
        break;
    case U'差':
        if (p == U'出' || q == U'旅') return "chai1";
        if (contains("相温误时偏落", p) || (p == U'间' && b == U'时') ||
            contains("距别异额值价", q))
            return "cha1";
        break;
    case U'应':
        if (contains("反响适回供对相呼", p) || contains("用对急付聘邀变", q)) return "ying4";
        if (p == U'答') return "ying5";
        break;
    case U'答':
        if (q == U'应') return "da1";
        break;
    case U'中':
        if (p == U'命' || contains("奖毒暑标签", q)) return "zhong4";
        break;
    case U'调':
        if (contains("味控皮音和解配大小", q) || (q == U'一' && contains("下调", r)) ||
            (p == U'一' && b == c))
            return "tiao2";
        break;
    case U'背':
        if (q == U'起' || (q == U'书' && r == U'包')) return "bei1";
        break;
    case U'尽':
        if (q == U'量' && !contains("用耗", p)) return "jin3";
        break;
    case U'朝':
        if (contains("夕气", q)) return "zhao1";
        break;
    case U'干':
        if (contains("风吹烘擦沥口", p) || contains("旱枯爽洗裂果粮", q) || (q == c && r == U'净'))
            return "gan1";
        break;
    case U'空':
        if (contains("出余档缺", q) || p == U'趁') return "kong4";
        break;
    case U'倒':
        if (contains("跌摔滑打压吹推晕", p) || contains("下塌地闭霉", q)) return "dao3";
        break;
    case U'切':
        if (contains("菜肉片开成块丝断割", q)) return "qie1";
        break;
    }
    return NULL;
}

static void disambiguate(Unit *u, int n) {
    for (int i = 0; i < n; i++) {
        if (!u[i].han) continue;
        const char *s = context_reading(i > 1 ? u[i - 2].han : 0, i ? u[i - 1].han : 0, u[i].han,
                                       i + 1 < n ? u[i + 1].han : 0, n - i > 2 ? u[i + 2].han : 0);
        if (!s) continue;
        size_t len = strlen(s) - 1;
        int id = pinyin_id(s, len);
        if (id >= 0) set_reading(&u[i], id * 5 + s[len] - '0');
    }
}
