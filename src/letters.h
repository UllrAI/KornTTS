// Only spell out initials in Mandarin when they border a Chinese phrase.
static const char *skip_space(const char *s) {
    while (*s == ' ' || *s == '\t') ++s;
    return s;
}

static int chinese_context(const Text *a, const char *after, int fallback) {
    const Unit *prev = a->n ? &a->data[a->n - 1] : NULL;
    after = skip_space(after);
    // A comma may introduce a quote. Let the next clause choose its own language.
    if (prev && prev->pause >= 165 && alpha(*after)) return 0;
    if (prev && !prev->english && prev->pause < 300) return 1;
    if ((unsigned char)*after >= 128) {
        const char *p = after;
        if (reading_for(next_char(&p))) return 1;
    }
    if (prev && prev->pause < 300) return 0;
    return fallback && !alpha(*after);
}

// Letter names do not take part in lexical tone changes.
static int spoken_name(Text *a, const char *s) {
    while (*s) {
        const char *tone = s;
        while (alpha(*tone)) ++tone;
        int id = pinyin_id(s, (size_t)(tone - s));
        if (id < 0 || !push(a, (Unit){.id = id, .tone = *tone - '0'})) return 0;
        s = tone + 1;
    }
    return 1;
}

static int initials(Text *a, const char *word) {
#ifdef __APPLE__
    __attribute__((section("__DATA_CONST,__lexicon")))
#endif
    static const char names_zh[26][12] = {
        "ei1", "bi1", "xi1", "di1", "yi1", "ai4fu5", "ji1", "ei1chi5", "ai1",
        "jie1", "kei1", "ai4ou5", "ai4mu5", "en1", "ou1", "pi1", "qiu1", "a1er5",
        "ei1si5", "ti1", "you1", "wei1", "da2bu5liu1", "ai4ke5si5", "wai1", "zei4"
    };
    for (; *word; ++word)
        if (*word != '\'' && !spoken_name(a, names_zh[*word - 'a'])) return 0;
    return 1;
}
