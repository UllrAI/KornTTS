// The shared parser already identified the end of the integer and decimal
// parts. Expand only unambiguous Chinese quantities, dates and clock times.
static int zh_digits(Text *a, const char *s, const char *end) {
    while (s < end) {
        if (add_han(a, U"零一二三四五六七八九"[*s++ - '0']) != 1) return 0;
        a->data[a->n - 1].han = 0; // No lexical sandhi on serial digits.
    }
    return 1;
}

// Group from the right in fours. A run of zeroes contributes one 零 only
// when another nonzero digit follows, even across a 万 or 亿 boundary.
static int zh_integer(Text *a, const char *s, const char *end, int measure) {
    int started = 0, group = 0, gap = 0;
    while (s < end) {
        int d = *s++ - '0';
        int left = (int)(end - s), place = left % 4;
        if (!d) {
            gap = started;
        } else {
            if (gap && add_han(a, U'零') < 0) return 0;
            gap = 0;
            if (started || d != 1 || place != 1) {
                unsigned han =
                    d == 2 && measure && !started && !left ? U'两' : U"零一二三四五六七八九"[d];
                if (add_han(a, han) != 1) return 0;
                if (!measure && !left && d == 1) a->data[a->n - 1].han = 0;
            }
            if (place && add_han(a, U" 十百千"[place]) < 0) return 0;
            started = group = 1;
        }
        if (!place && left && group) {
            if (add_han(a, left == 8 ? U'亿' : U'万') < 0) return 0;
            group = 0;
        }
    }
    return started || add_han(a, U'零') > 0;
}

static int two_digits(const char *s) {
    return 10 * (s[0] - '0') + s[1] - '0';
}

// Return zero to let the original parser handle an unmatched pattern, one
// if consumed, or -1 on allocation failure. Do all validation before emitting.
static int zh_clock(Text *a, const char **cursor, const char *end) {
    const char *s = *cursor, *minute = end + 1;
    if (end - s > 2 || (end - s == 2 && two_digits(s) > 23) || !number(minute[0]) ||
        !number(minute[1]) || number(minute[2]) || two_digits(minute) >= 60)
        return 0;
    const char *last = minute;
    if (minute[2] == ':') {
        last += 3;
        if (!number(last[0]) || !number(last[1]) || number(last[2]) || two_digits(last) >= 60)
            return 0;
    }
    if (!zh_integer(a, s, end, 1) || add_han(a, U'点') < 0) return -1;
    if (last == minute && !two_digits(minute)) {
        if (add_han(a, U'整') < 0) return -1;
    } else {
        for (const char *part = minute;; part += 3) {
            if (*part == '0' && part[1] != '0' && add_han(a, U'零') < 0) return -1;
            if (!zh_integer(a, part, part + 2, 0) || add_han(a, part == minute ? U'分' : U'秒') < 0)
                return -1;
            if (part == last) break;
        }
    }
    *cursor = last + 2;
    return 1;
}

static int zh_date(Text *a, const char **cursor, const char *end) {
    const char *year = *cursor, *month = end + 1;
    if (end - year != 4 || *year == '0' || !number(*month)) return 0;
    const char *sep = month + 1 + number(month[1]);
    if (*sep != *end || !number(sep[1])) return 0;
    const char *day = sep + 1, *stop = day + 1 + number(day[1]);
    int m = sep - month == 2 ? two_digits(month) : *month - '0';
    int d = stop - day == 2 ? two_digits(day) : *day - '0';
    int y = two_digits(year) * 100 + two_digits(year + 2);
    static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
    if (number(*stop) || !m || m > 12 || !d || d > days[m] + (m == 2 && leap)) return 0;
    if (!zh_digits(a, year, end) || add_han(a, U'年') < 0 || !zh_integer(a, month, sep, 0) ||
        add_han(a, U'月') < 0 || !zh_integer(a, day, stop, 0) || add_han(a, U'日') < 0)
        return -1;
    *cursor = stop;
    return 1;
}

static int zh_negative(const Text *a, const char *s) {
    if (a->n) {
        const Unit *prev = a->data + a->n - 1;
        if (prev->english || (!prev->pause && !prev->han)) return 0;
    }
    while (number(*s)) s++;
    if (*s == '.' && number(s[1])) {
        s++;
        while (number(*s)) s++;
    }
    while (*s == ' ') s++;
    return !alpha(*s) && (*s != '-' && *s != '/') && (a->n || (*s && (unsigned char)*s >= 128));
}

static int parse_number(Text *a, const char **cursor, const char *end, const char *suffix) {
    const char *s = *cursor;
    if (*end == ':') return zh_clock(a, cursor, end);
    if (*end == '-' || *end == '/') return zh_date(a, cursor, end);
    if (end - s > 12 || (*suffix == '.' && number(suffix[1]))) return 0;
    const char *next = suffix;
    while (*next == ' ') next++;
    unsigned q = *next ? next_char(&next) : 0;
    unsigned p = a->n && !a->data[a->n - 1].pause ? a->data[a->n - 1].han : 0;
    int ordinal = p == U'第';
    int calendar = (q == U'月' && p == U'年') || (contains("号日", q) && p == U'月');
    if (!ordinal && ((q == U'年' && end - s >= 3) || (q == U'号' && end - s >= 3) ||
                     (end - s > 1 && *s == '0' && !(calendar && end - s == 2))))
        return 0;

    unsigned r = q && *next ? next_char(&next) : 0;
    int measure = contains("个只位件本张份条天年周次遍台套辆趟场杯盒包双家名间门岁人元块角毛斤吨克"
                           "米升里层座册万亿千百倍种页组首封瓶节班行点秒朵棵支把颗匹艘",
                           q) ||
                  (q == U'公' && contains("里斤顷尺", r)) || (q == U'小' && r == U'时') ||
                  (q == U'分' && r == U'钟');
    if (q == U'秒' && p == U'分') measure = 0;
    if (!measure && !ordinal && suffix == end && !contains("月日号时分秒楼度℃°章级", q)) return 0;
    if (!zh_integer(a, s, end, measure && !ordinal && suffix == end)) return -1;
    if (suffix != end && (add_han(a, U'点') < 0 || !zh_digits(a, end + 1, suffix))) return -1;
    if (q == U'°' && r == 'C') {
        if (add_han(a, U'摄') < 0 || add_han(a, U'氏') < 0 || add_han(a, U'度') < 0) return -1;
        suffix = next;
    }
    *cursor = suffix;
    return 1;
}
