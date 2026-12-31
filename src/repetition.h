// Resolve reduplication inside one uninterrupted Han clause, before tone sandhi.
static void repetitions(Unit *u, int n) {
    for (int i = 1; i < n; ++i) {
        unsigned c = u[i].han;
        if (!c) continue;
        // A repeated measure phrase can modify the following verb.
        if (c == U'地' && i + 1 < n && i >= 4 && u[i - 2].han == U'一') {
            int j = i - 3;
            if (j >= 2 && contains("接又连", u[j].han)) --j;
            if (u[j - 1].han == U'一' && u[j].han && u[j].han == u[i - 1].han)
                set_reading(&u[i], pinyin_id("de", 2) * 5 + 5);
        }
        if (u[i - 1].han != c) continue;
        // In a numeral + doubled classifier, the second syllable keeps the
        // contextual reading of the first, even if it has other dictionary senses.
        if (i >= 2 && u[i - 2].han == U'一' && contains("行只排座层张条颗片朵本块串道把阵双件家扇辆", c)) {
            u[i].id = u[i - 1].id;
            u[i].tone = u[i - 1].tone;
            continue;
        }
        const char *kin = "爸妈哥姐弟妹爷奶叔伯婶姑舅娃星婆嫂姨宝";
        if (contains(kin, c)) {
            u[i].tone = 5;
            continue;
        }
        // Keep longer strings and parallel AA-BB forms on their lexical tones.
        unsigned before = i > 1 ? u[i - 2].han : 0;
        unsigned after = i + 1 < n ? u[i + 1].han : 0;
        // A verb next to an address term does not form a parallel AA-BB word.
        if (contains(kin, before)) before = 0;
        if (contains(kin, after)) after = 0;
        if (before == c || after == c || (before && i > 2 && u[i - 3].han == before) ||
            (after && i + 2 < n && u[i + 2].han == after))
            continue;
        if (!contains("走看听说想问等试坐笑读聊玩歇瞧尝闻跑找讲洗写选数逛转比买喝吃猜查摸抱哄"
                      "教谈帮拍算挑理练学擦吹抬敲跳翻换搜推拿掂挪剪举摆刷喊摇念穿拉打品踢采"
                      "放晒忍望唱取捏点扫收揉捡按切捶挤拖", c))
            continue;
        u[i].repeat = 1;
        // A low-tone pair needs the rising lead-in. Reduce its second beat
        // acoustically instead of substituting the neutral kinship ending.
        if (u[i - 1].tone != 3) u[i].tone = 5;
    }
}
