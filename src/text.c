#include "text.h"
#include <limits.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "data/mandarin.h"
#include "data/english.h"
#include "lookup.h"

static int pinyin_id(const char *s, size_t length) {
    const char *p = syllables;
    for (int id = 0; *p; id++) {
        size_t n = strlen(p);
        if (n == length && !memcmp(s, p, n)) return id;
        p += n + 1;
    }
    return -1;
}

static unsigned next_char(const char **text) {
    const unsigned char *p = (const unsigned char *)*text;
    if (*p < 128) {
        (*text)++;
        return *p;
    }
    if (*p >= 0xc2 && *p <= 0xdf && (p[1] & 192) == 128) {
        *text += 2;
        return (p[0] & 31) * 64 + (p[1] & 63);
    }
    if (*p >= 0xf0 && *p <= 0xf4 && (p[1] & 192) == 128 &&
        (p[2] & 192) == 128 && (p[3] & 192) == 128) {
        unsigned cp = (p[0] & 7) * 262144 + (p[1] & 63) * 4096 + (p[2] & 63) * 64 + (p[3] & 63);
        if (cp < 0x10000 || cp > 0x10ffff) return 0;
        *text += 4;
        return cp;
    }
    if ((*p & 0xf0) != 0xe0 || (p[1] & 192) != 128 || (p[2] & 192) != 128) return 0;
    unsigned cp = (p[0] & 15) * 4096 + (p[1] & 63) * 64 + (p[2] & 63);
    if (cp < 2048 || (cp >= 0xd800 && cp <= 0xdfff)) return 0;
    *text += 3;
    return cp >= 0xff01 && cp <= 0xff5e ? cp - 0xfee0 : cp;
}

static int pause_ms(unsigned c) {
    switch (c) {
    case ',':
    case ':':
        return 165;
    case '-':
    case 0x2013:
    case 0x2014:
    case '/':
    case 0x2010:
    case 0x2011:
    case 0x2212:
    case 0x3001:
        return 95;
    case ';':
        return 240;
    case '?':
    case '!':
    case '.':
    case 0x3002:
    case 0x2026:
    case '\n':
        return 330;
    case '\t':
    case '\r':
    case ' ':
    case '"':
    case 0x201c:
    case 0x201d:
    case 0x2018:
    case 0x2019:
    case 0xb7:
    case 0xfeff:
    case 39:
    case '[':
    case ']':
    case 0x3010:
    case 0x3011:
    case '(':
    case ')':
    case 0x300a:
    case 0x300b:
        return 0;
    default:
        return -1;
    }
}

static void set_reading(Unit *unit, int code) {
    unit->id = (code - 1) / 5;
    unit->tone = (code - 1) % 5 + 1;
}

static int contains(const char *list, unsigned c) {
    while (*list)
        if (next_char(&list) == c) return 1;
    return 0;
}

#include "words.h"
#include "repetition.h"

static void sandhi(Unit *u, int n) {
    for (int i = 0; i + 1 < n; i++) {
        unsigned a = u[i].han, b = u[i + 1].han;
        if (!a || !b) continue;
        for (size_t j = 0; j < sizeof pairs / sizeof *pairs; j++) {
            if (pairs[j][0] != a || pairs[j][1] != b) continue;
            if (pairs[j][2]) set_reading(u + i, pairs[j][2]);
            if (pairs[j][3]) set_reading(u + i + 1, pairs[j][3]);
            break;
        }
    }
    disambiguate(u, n);
    repetitions(u, n);
    for (int i = 0; i + 1 < n; i++) {
        int next = u[i + 1].tone;
        unsigned prev = i ? u[i - 1].han : 0;
        int between = prev && prev == u[i + 1].han;
        if (!u[i].han) continue;
        // The second number in 一 + measure + 一 + measure keeps its sandhi.
        if (i > 1 && u[i - 2].han == U'一') between = 0;
        if (between && contains("一不", u[i].han)) {
            u[i].tone = 5;
        } else if (u[i].han == 0x4e00 && !contains("第初周期", prev)) {
            u[i].tone = next == 4 ? 2 : 4; // 一
        } else if (u[i].han == 0x4e0d && next == 4) {
            u[i].tone = 2; // 不
        }
        // The second beat ends this verb group even before another low tone.
        if (u[i].repeat) continue;
        // In a subject + two-syllable predicate, the last two tones form a group.
        if (i + 2 < n && contains("我你", u[i].han) && u[i + 1].han && u[i + 2].han &&
            next == 3 && u[i + 2].tone == 3)
            continue;
        if (u[i].tone == 3 && next == 3) u[i].tone = 2;
    }
}

typedef struct {
    Unit *data;
    int n, size;
} Text;

static Unit *push(Text *a, Unit unit) {
    if (a->n == a->size) {
        if (a->size > INT_MAX / 2) return NULL;
        int size = a->size ? 2 * a->size : 64;
        if ((size_t)size > SIZE_MAX / sizeof(Unit)) return NULL;
        Unit *p = realloc(a->data, (size_t)size * sizeof(Unit));
        if (!p) return NULL;
        a->data = p;
        a->size = size;
    }
    a->data[a->n] = unit;
    return &a->data[a->n++];
}

static int alpha(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

static int number(unsigned char c) { return c >= '0' && c <= '9'; }

// A small independent rANS stream per sorted block. Each symbol consumes a
// CDF interval and at most two input bytes. No expanded dictionary is kept.
typedef struct {
    uint32_t state;
    const uint8_t *data;
} WordReader;

static WordReader open_block(int i) {
    const uint8_t *p = entries + (blocks[i] & 0x3ffffu);
    uint32_t state = 0;
    for (int j = 0; j < 4; j++) state |= (uint32_t)p[j] << (8 * j);
    return (WordReader){state, p + 4};
}

static int symbol(WordReader *r, int ctx) {
    const uint16_t *cdf = word_cdf + word_base[ctx];
    uint32_t slot = r->state & ((1u << WORD_BITS) - 1);
    int v = 0;
    while (slot >= cdf[v + 1]) v++;
    r->state = (r->state >> WORD_BITS) * (cdf[v + 1] - cdf[v]) + slot - cdf[v];
    while (r->state < (1u << 23)) r->state = (r->state << 8) | *r->data++;
    return v;
}

static int rank(char c) { return c == '\'' ? 0 : c - 'a' + 1; }

static int spelling(WordReader *r, char *word, int old) {
    int i = old ? symbol(r, 30 + (old < 12 ? old : 12)) : 0;
    int len = i + symbol(r, old ? 29 : 30);
    // The first differing letter is coded as a positive lexical advance.
    if (i < old) {
        word[i] = 'a' - 1 + rank(word[i]) + symbol(r, 28);
        i++;
    }
    for (; i < len; i++) {
        int c = symbol(r, i ? rank(word[i - 1]) + 1 : 0);
        word[i] = c ? 'a' + c - 1 : '\'';
    }
    word[len] = 0;
    return len;
}

static int predict(const char *w, int len, uint8_t *out);

// The top 14 bits of a block offset encode a sortable prefix. Decode
// the first spelling only if that prefix is ambiguous.
static unsigned head_key(const char *w) {
    unsigned key = 0;
    for (int j = 0; j < 3; j++) {
        key *= 28;
        if (*w) key += 1 + rank(*w++);
    }
    return key >> 1;
}

static int lookup(const char *w, uint8_t *out) {
    int left = 0, right = (int)(sizeof blocks / sizeof *blocks);
    char word[32];
    unsigned needle = head_key(w);
    while (left + 1 < right) {
        int i = (left + right) / 2;
        unsigned tag = blocks[i] >> 18;
        int less = needle < tag;
        if (tag == needle) {
            WordReader head = open_block(i);
            spelling(&head, word, 0);
            less = strcmp(w, word) < 0;
        }
        if (less) right = i;
        else left = i;
    }
    WordReader r = open_block(left);
    int len = 0;
    for (int i = 0; i < TTS_WORD_BLOCK && left * TTS_WORD_BLOCK + i < WORD_COUNT; i++) {
        len = spelling(&r, word, len);
        int cmp = strcmp(w, word);
        if (cmp < 0) break;
        // Only the matching entry requires a walk through the spelling tree.
        int n = cmp ? 0 : predict(w, len, out);
        int edits = symbol(&r, len <= 5 ? 43 : 44);
        int pos = 0;
        for (int j = 0; j < edits; j++) {
            int step = symbol(&r, j ? 46 : 45);
            int op = step % 3;
            int code = op == 1 ? 0 : symbol(&r, op ? 48 : 47);
            if (cmp) continue;
            // Skip unchanged phones, then delete, insert or replace one.
            pos += step / 3;
            if (op == 1) {
                n--;
                memmove(out + pos, out + pos + 1, (size_t)(n - pos));
            } else {
                if (op == 2) {
                    memmove(out + pos + 1, out + pos, (size_t)(n - pos));
                    n++;
                }
                if (code) out[pos] = code <= 40 ? code : code + 24;
                else out[pos] ^= 64;  // Stress change on the same vowel.
                pos++;
            }
        }
        if (!cmp) return n;
    }
    return 0;
}

static int letter(char c) { return c == '\'' ? 27 : c - 'a' + 1; }

static int vowel(char c) { return strchr("aeiouy", c) != NULL; }

static int predict(const char *w, int len, uint8_t *out) {
    int n = 0, before = 0, after = 0;
    for (int i = 0; i < len; i++) after += vowel(w[i]);
    for (int i = 0; i < len; i++) {
        after -= vowel(w[i]);
        int node = roots[letter(w[i])];
        while (node >= 256) {
            const uint8_t *p = rules + (node - 256) * 3;
            int j = p[0] / 28;
            int d = i + (j % 2 ? 1 : -1) * (1 + j / 2);
            int value = j == 6              ? (before > 4 ? 4 : before)
                        : j == 7            ? (after > 4 ? 4 : after)
                        : d < 0 || d >= len ? 0
                                            : letter(w[d]);
            int dest = p[value == p[0] % 28 ? 1 : 2];
            if (dest < 96)
                node = dest;
            else if (dest < 224)
                node -= dest - 95;
            else
                node = targets[branch_base[(node - 256) / 32] + dest - 224];
        }
        for (int j = 0; j < 2; j++)
            if (letters[2 * node + j]) out[n++] = letters[2 * node + j];
        before += vowel(w[i]);
    }
    return n;
}

static int phones(Text *a, const uint8_t *p, int n) {
    for (int i = 0; i < n && p[i]; i++)
        if (!push(a, (Unit){.english = 1, .id = p[i] & 63, .stress = p[i] >> 6, .word = i == 0}))
            return 0;
    return 1;
}

#include "letters.h"

static int spell_english(Text *a, const char *word) {
    for (; *word; ++word)
        if (*word != '\'' && !phones(a, names + 7 * (*word - 'a'), 7)) return 0;
    return 1;
}

static int english_word(Text *a, const char *word, int upper, const char *rest) {
    int len = (int)strlen(word);
    uint8_t scratch[64];
    int n = lookup(word, scratch);
    int acronym = upper && len <= 5 &&
                  (!n || !strpbrk(word, "aeiouy") || !strcmp(word, "ai") || !strcmp(word, "us") ||
                   !strcmp(word, "uk") || !strcmp(word, "usb") || !strcmp(word, "cpu") ||
                   !strcmp(word, "api") || !strcmp(word, "esp") || !strcmp(word, "tts"));
    if (len == 1) acronym = (rest && !a->n && !*rest) || *word != 'a';
    if (upper && (acronym || len == 1) && chinese_context(a, rest, 0)) {
        // An English clause may start with the article A or the pronoun I.
        if (len != 1 || (*word != 'a' && *word != 'i') || !alpha(*skip_space(rest)))
            return initials(a, word);
    }
    if (!n) {
        n = predict(word, len, scratch);
        int sound = 0;
        for (int j = 0; j < n; j++)
            if ((scratch[j] & 63) <= 16) sound = 1;
        if (!sound) acronym = 1;
    }
    if (acronym) return spell_english(a, word);
    return phones(a, scratch, n);
}

static const char *const digits[] = {"zero", "one", "two",   "three", "four",
                                     "five", "six", "seven", "eight", "nine"};
static int say(Text *a, const char *word) { return english_word(a, word, 0, NULL); }
static int cardinal(Text *a, int v) {
    static const char *const teens[] = {"ten",     "eleven",  "twelve",    "thirteen", "fourteen",
                                        "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static const char *const tens[] = {"",      "",      "twenty",  "thirty", "forty",
                                       "fifty", "sixty", "seventy", "eighty", "ninety"};
    if (v < 10) return say(a, digits[v]);
    if (v < 20) return say(a, teens[v - 10]);
    int scale = v >= 1000000 ? 1000000 : v >= 1000 ? 1000 : v >= 100 ? 100 : 10;
    if (scale == 10) {
        if (!say(a, tens[v / 10])) return 0;
    } else if (!cardinal(a, v / scale) || !say(a, scale == 100    ? "hundred"
                                                  : scale == 1000 ? "thousand"
                                                                  : "million"))
        return 0;
    return !(v % scale) || cardinal(a, v % scale);
}

static int add_han(Text *a, unsigned c) {
    int reading = reading_for(c);
    if (!reading) return 0;
    Unit *u = push(a, (Unit){.han = c});
    if (!u) return -1;
    set_reading(u, reading);
    return 1;
}

#include "numbers.h"
#include "quantities.h"

// Remove separators only in complete runs of three-digit groups. A comma
// followed by a space or a shorter number is still a prosodic boundary.
static void ungroup(char *s) {
    char *out = s;
    while (*s) {
        if (!number(*s)) {
            *out++ = *s++;
            continue;
        }
        char *p = s;
        while (number(*p)) ++p;
        int valid = p - s <= 3;
        while (*p == ',' && number(p[1])) {
            char *start = ++p;
            while (number(*p)) ++p;
            if (p - start != 3) valid = 0;
        }
        while (s != p) {
            if (!valid || *s != ',') *out++ = *s;
            ++s;
        }
    }
    *out = 0;
}

// The normalized spelling never uses more bytes than the UTF-8 input.
static char *normalize(const char *text) {
    char *copy = malloc(strlen(text) + 1);
    if (!copy) return NULL;
    char *dest = copy;
    while (*text) {
        const char *start = text;
        unsigned c = next_char(&text);
        if (!c) {
            *dest++ = (char)0xff;
            break;
        }
        if (c == 0x3000 || c == 0x202f) c = ' ';
        if (c < 128)
            *dest++ = (char)c;
        else if (c == 0xa0)
            *dest++ = ' ';
        else if (c >= 0xc0 && c < 0x100) {
            static const char latin[] =
                "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPSaaaaaaaceeeeiiiidnooooo/ouuuuypy";
            *dest++ = latin[c - 0xc0];
        } else
            while (start < text) *dest++ = *start++;
    }
    *dest = 0;
    if (strchr(copy, ',')) ungroup(copy);
    return copy;
}

static int parse(const char *s, Text *a) {
    static const unsigned digit_han[] = {0x96f6, 0x4e00, 0x4e8c, 0x4e09, 0x56db,
                                         0x4e94, 0x516d, 0x4e03, 0x516b, 0x4e5d};
    int fraction = 0;
    while (*s) {
        if (alpha(*s)) {
            char word[32];
            int len = 0, upper = 1, lower = 1;
            while (len < 31 && alpha(*s)) {
                // Recover word boundaries in compounds and acronym prefixes.
                if (*s < 'a' && ((len >= 3 && s[-1] >= 'a') ||
                                  (upper && len >= 2 && s[1] >= 'a' && s[1] <= 'z')))
                    break;
                upper &= *s < 'a';
                lower &= *s >= 'a';
                word[len++] = *s++ | 32;
                if (len < 30) {
                    int q = *s == '\'' ? 1 : !strncmp(s, "’", 3) ? 3 : 0;
                    if (q && alpha(s[q])) {
                        word[len++] = '\'';
                        s += q;
                    }
                }
            }
            // Periods between capital initials are not sentence breaks.
            if (upper && len == 1) {
                while (len < 31 && *s == '.' && s[1] >= 'A' && s[1] <= 'Z' && !alpha(s[2])) {
                    word[len++] = s[1] | 32;
                    s += 2;
                }
                if (len > 1) {
                    word[len] = 0;
                    if (*s == '.') {
                        const char *next = skip_space(s + 1);
                        if ((*next >= 'a' && *next <= 'z') || (unsigned char)*next >= 128) ++s;
                    }
                    if (!(chinese_context(a, s, 0) ? initials(a, word) : spell_english(a, word))) return -1;
                    continue;
                }
            }
            word[len] = 0;
            int id = lower && number(*s) && !number(s[1]) ? pinyin_id(word, (size_t)len) : -1;
            if (id >= 0 && *s >= '1' && *s <= '5') {
                if (!push(a, (Unit){.id = id, .tone = *s++ - '0'})) return -1;
            } else {
                if (id >= 0 && *s == '0' && !s[1]) break;
                if (!english_word(a, word, upper, s)) return -1;
                // Keep the word boundary but omit a breath inside a hyphenated compound.
                if (*s) {
                    const char *next = s;
                    unsigned c = next_char(&next);
                    if ((c == '-' || c == 0x2010 || c == 0x2011) && alpha(*next)) s = next;
                }
            }
            continue;
        }
        if (number(*s)) {
            const char *end = s;
            while (number(*end)) end++;
            if (!fraction) {
                int parsed = data_quantity(a, &s, end);
                if (parsed < 0) return -1;
                if (parsed) continue;
            }
            const char *suffix = end;
            if (*suffix == '.' && number(suffix[1])) {
                suffix++;
                while (number(*suffix)) suffix++;
            }
            const char *next = skip_space(suffix + (*suffix == '%'));
            const Unit *prev = a->n ? a->data + a->n - 1 : NULL;
            int en = prev && (fraction || prev->pause < 165) ? prev->english
                                                              : !chinese_context(a, next, 1);
            if (!en && !fraction && *suffix != '%') {
                int parsed = parse_number(a, &s, end, suffix);
                if (parsed < 0) return -1;
                if (parsed) continue;
            }
            if (!en && !fraction && *suffix == '%') {
                const char *prefix = "百分之";
                while (*prefix)
                    if (add_han(a, next_char(&prefix)) < 0) return -1;
                if (end - s <= 12) {
                    if (!zh_integer(a, s, end, 0)) return -1;
                    if (end < suffix && (add_han(a, U'点') < 0 || !zh_digits(a, end + 1, suffix)))
                        return -1;
                    s = suffix + 1;
                    continue;
                }
            }
            if (en && !fraction && end - s <= 9 && *s != '0') {
                int value = 0;
                while (s < end) value = value * 10 + *s++ - '0';
                if (!cardinal(a, value)) return -1;
            } else
                while (s < end) {
                    int digit = *s++ - '0';
                    if (en) {
                        if (!say(a, digits[digit])) return -1;
                    } else {
                        Unit *u = push(a, (Unit){0});
                        if (!u) return -1;
                        set_reading(u, reading_for(digit_han[digit]));
                    }
                }
            if (!en && *s == '%') s++;
            fraction = *s == '.' && number(s[1]);
            if (fraction) {
                if (en) {
                    if (!say(a, "point")) return -1;
                } else if (add_han(a, 0x70b9) < 0)
                    return -1;
                s++;
            }
            continue;
        }
        unsigned c = next_char(&s);
        if (!c) return 0; // Malformed UTF-8 did not advance the cursor.
        if ((c == '-' || c == 0x2212) && number(*s) && zh_negative(a, s)) {
            if (add_han(a, U'负') < 0) return -1;
            continue;
        }
        const char *spoken = NULL;
        const char *han = NULL;
        switch (c) {
        case '%':
            spoken = "percent";
            han = "百分之";
            break;
        case '+':
            spoken = "plus";
            han = "加";
            break;
        case '=':
            spoken = "equals";
            han = "等于";
            break;
        case '&':
            spoken = "and";
            han = "和";
            break;
        case '@':
            spoken = "at";
            break;
        case '#':
            spoken = "hash";
            break;
        case '_':
            spoken = "underscore";
            break;
        case '$':
            spoken = "dollar";
            break;
        case 0xb0:
            spoken = "degrees";
            han = "度";
            break;
        case 0x2103:
            spoken = "celsius";
            han = "摄氏度";
            break;
        }
        if (spoken) {
            if (!han || !a->n || a->data[a->n - 1].english) {
                if (!say(a, spoken)) return -1;
            } else
                while (*han) {
                    if (add_han(a, next_char(&han)) < 0) return -1;
                }
            continue;
        }
        int ms = pause_ms(c);
        if (ms >= 0) {
            if (a->n) {
                Unit *prev = a->data + a->n - 1;
                if (ms > prev->pause) prev->pause = ms;
                if (c == '?') prev->question = 1;
                if (c == '!') prev->exclamation = 1;
            }
            continue;
        }
        // An unmapped code point emits no unit. Keep parsing the rest.
        if (add_han(a, c) < 0) return -1;
    }
    return a->n > 0;
}

const char *parse_text(const char *text, Unit **out, int *length) {
    Text a = {0};
    char *normal = normalize(text);
    if (!normal) return "Out of memory";
    int ok = parse(normal, &a);
    free(normal);
    if (ok <= 0) {
        free(a.data);
        return ok < 0 ? "Out of memory" : "Use Mandarin, English, numbers or tone-numbered pinyin";
    }
    for (int i = 0; i < a.n;) {
        int j = i + 1;
        Unit *u = a.data + i;
        while (j < a.n && !a.data[j - 1].pause && a.data[j].english == u->english) j++;
        if (j < a.n && !a.data[j - 1].pause) a.data[j - 1].pause = 65;
        if (!u->english) sandhi(u, j - i);
        i = j;
    }
    *out = a.data;
    *length = a.n;
    return NULL;
}
