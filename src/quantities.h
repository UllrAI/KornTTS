// Consume the entire measurement or leave the generic number and word paths untouched.
static int data_quantity(Text *a, const char **cursor, const char *end) {
    const char *s = *cursor;
    if (end - s > 12) return 0;
    int n = (int)(end - s);
    char grouped[12];
    if (*end == ',' && n <= 3) {
        memcpy(grouped, s, n);
        while (*end == ',' && number(end[1])) {
            if (n > 9 || !number(end[2]) || !number(end[3]) || number(end[4])) return 0;
            memcpy(grouped + n, end + 1, 3);
            n += 3;
            end += 4;
        }
        s = grouped;
    }
    const char *fraction = end;
    if (*fraction == '.' && number(fraction[1])) {
        ++fraction;
        while (number(*fraction)) ++fraction;
    }
    const char *p = skip_space(fraction);
    static const char prefixes[] = "kmgtp";
    const char *prefix = strchr(prefixes, *p | 32);
    if (!prefix) return 0;
    ++p;
    int binary = *p == 'i';
    p += binary;
    if (*p != 'B' && *p != 'b') return 0;
    int bits = *p++ == 'b';
    int rate = (*p == '/' || *p == 'p') && (p[1] == 's' || p[1] == 'S');
    p += 2 * rate;
    if (alpha(*p) || number(*p) || *p == '_' || !chinese_context(a, p, 1)) return 0;

    if (rate && (add_han(a, U'每') < 0 || add_han(a, U'秒') < 0)) return -1;
    if (n > 1 && *s == '0') {
        if (!zh_digits(a, s, s + n)) return -1;
    } else if (!zh_integer(a, s, s + n, n == 1 && end == fraction)) return -1;
    if (fraction != end && (add_han(a, U'点') < 0 || !zh_digits(a, end + 1, fraction))) return -1;

    int k = (int)(prefix - prefixes);
    if (binary) {
        char label[] = {*prefix, 'i', bits ? 0 : 'b', 0};
        if (!initials(a, label)) return -1;
        if (bits && (add_han(a, U'比') < 0 || add_han(a, U'特') < 0)) return -1;
    } else if (bits || rate) {
        if (add_han(a, U"千兆吉太拍"[k]) < 0 ||
            add_han(a, bits ? U'比' : U'字') < 0 || add_han(a, bits ? U'特' : U'节') < 0)
            return -1;
    } else {
        static const char short_name[][6] = {"kei1", "zhao4", "ji4", "ti1", "pi1"};
        if (!spoken_name(a, short_name[k])) return -1;
    }
    *cursor = p;
    return 1;
}
