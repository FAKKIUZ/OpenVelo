/* mapnames_fold, included by mapnames.c (and by its host test). SPDX-License-Identifier: GPL-3.0-or-later */

/* ASCII for the code point `c` (>= 0x80): "" = left out, NULL = a letter of a script we cannot write. */
static const char *fold_cp(uint32_t c, char one[2])
{
    static const char latin1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";   /* U+00C0..00FF */
    static const char latin_a[] =                                                                        /* U+0100..017F */
        "AaAaAaCcCcCcCcDd" "DdEeEeEeEeEeGgGg" "GgGgHhHhIiIiIiIi" "IiIiJjKkkLlLlLlL"
        "lLlNnNnNnnNnOoOo" "OoOoRrRrRrSsSsSs" "SsTtTtTtUuUuUuUu" "UuUuWwYyYZzZzZzs";
    _Static_assert(sizeof latin1 == 65 && sizeof latin_a == 129, "one letter per code point");
    static const char *const cyr_up[32] = {   /* U+0410..042F */
        "A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
        "R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "", "Y", "", "E", "Yu", "Ya" };
    static const char *const cyr_low[32] = {  /* U+0430..044F */
        "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
        "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya" };
    static const char *const gr_up[25] = {    /* U+0391..03A9 */
        "A", "V", "G", "D", "E", "Z", "I", "Th", "I", "K", "L", "M", "N", "X", "O", "P",
        "R", "", "S", "T", "Y", "F", "Ch", "Ps", "O" };
    static const char *const gr_low[25] = {   /* U+03B1..03C9 */
        "a", "v", "g", "d", "e", "z", "i", "th", "i", "k", "l", "m", "n", "x", "o", "p",
        "r", "s", "s", "t", "y", "f", "ch", "ps", "o" };
    static const struct { uint16_t cp; char to[3]; } other[] = {
        { 0x18F, "E" }, { 0x259, "e" }, { 0x2116, "N" },
        { 0x218, "S" }, { 0x219, "s" }, { 0x21A, "T" }, { 0x21B, "t" },
        { 0x386, "A" }, { 0x388, "E" }, { 0x389, "I" }, { 0x38A, "I" }, { 0x38C, "O" }, { 0x38E, "Y" }, { 0x38F, "O" },
        { 0x390, "i" }, { 0x3AA, "I" }, { 0x3AB, "Y" }, { 0x3AC, "a" }, { 0x3AD, "e" }, { 0x3AE, "i" }, { 0x3AF, "i" },
        { 0x3B0, "y" }, { 0x3CA, "i" }, { 0x3CB, "y" }, { 0x3CC, "o" }, { 0x3CD, "y" }, { 0x3CE, "o" },
        { 0x401, "E" }, { 0x402, "Dj" }, { 0x404, "Ye" }, { 0x406, "I" }, { 0x407, "Yi" }, { 0x408, "J" }, { 0x409, "Lj" },
        { 0x40A, "Nj" }, { 0x40B, "C" }, { 0x40E, "U" }, { 0x40F, "Dz" },
        { 0x451, "e" }, { 0x452, "dj" }, { 0x454, "ye" }, { 0x456, "i" }, { 0x457, "yi" }, { 0x458, "j" }, { 0x459, "lj" },
        { 0x45A, "nj" }, { 0x45B, "c" }, { 0x45E, "u" }, { 0x45F, "dz" }, { 0x490, "G" }, { 0x491, "g" },
        { 0x2019, "'" },
    };
    for (size_t i = 0; i < sizeof other / sizeof *other; i++)
        if (other[i].cp == c) return other[i].to;
    one[1] = 0;
    if (c >= 0xC0 && c <= 0xFF) { one[0] = latin1[c - 0xC0]; return one; }
    if (c >= 0x100 && c <= 0x17F) { one[0] = latin_a[c - 0x100]; return one; }
    if (c >= 0x391 && c <= 0x3A9) return gr_up[c - 0x391];
    if (c >= 0x3B1 && c <= 0x3C9) return gr_low[c - 0x3B1];
    if (c >= 0x410 && c <= 0x42F) return cyr_up[c - 0x410];
    if (c >= 0x430 && c <= 0x44F) return cyr_low[c - 0x430];
    /* left out, the rest of the name stays: signs, accents, punctuation, symbols, emoji */
    if (c < 0xC0 || (c >= 0x2B0 && c <= 0x36F) || (c >= 0x2000 && c <= 0x2BFF) || (c >= 0xFE00 && c <= 0xFE0F) ||
        (c >= 0x1F000 && c <= 0x1FFFF)) return "";
    return NULL;
}

/* The built-in font has ASCII only: accents are dropped, Cyrillic and Greek are written in Latin letters. A name with
 * letters of any other script comes out empty, so it is not drawn at all rather than in pieces. */
void mapnames_fold(char *dst, const char *src, size_t size)
{
    size_t n = 0;
    const unsigned char *s = (const unsigned char *)src;
    while (*s && *s != '\r' && n + 1 < size) {
        if (*s < 0x80) {
            dst[n++] = (char)*s++;
            continue;
        }
        int len = *s >= 0xF0 ? 4 : *s >= 0xE0 ? 3 : *s >= 0xC0 ? 2 : 1;
        uint32_t c = *s++ & (0x7F >> len);
        int got = 1;
        for (; got < len && (*s & 0xC0) == 0x80; got++) c = c << 6 | (*s++ & 0x3F);
        if (len == 1 || got < len) continue;   /* stray or cut-off bytes */
        char one[2];
        const char *t = fold_cp(c, one);
        if (!t) { n = 0; break; }
        while (*t && n + 1 < size) dst[n++] = *t++;
    }
    dst[n] = 0;
}
