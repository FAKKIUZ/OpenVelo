/* openvelo: see ov_t9.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "ov_t9.h"

/* the letters come first, then the digit, then the accented letters (left out when ascii) */
static const char *const k_keys[10] = {
    " 0", ".,?!1'-_@#&()/:;+*=%$\"<>[]{}\\|^~`", "abc2\xC3\xA0", "def3\xC3\xA8\xC3\xA9", "ghi4\xC3\xAC",
    "jkl5", "mno6\xC3\xB2", "pqrs7", "tuv8\xC3\xB9", "wxyz9",
};

static size_t char_len(const char *p) { return (unsigned char)p[0] >= 0xC0 ? 2 : 1; }

/* the start of the last character of the text */
static size_t last_at(const char *s)
{
    size_t n = strlen(s);
    while (n && ((unsigned char)s[--n] & 0xC0) == 0x80) {}
    return n;
}

static int choices(int key, bool ascii)
{
    int n = 0;
    for (const char *p = k_keys[key]; *p && !(ascii && (unsigned char)*p >= 0x80); p += char_len(p)) n++;
    return n;
}

/* writes choice `pos` of `key` at byte `at`, cased for the mode; false when it does not fit */
static bool put(ov_t9_t *t, size_t at, int key, int pos)
{
    const char *p = k_keys[key];
    while (pos--) p += char_len(p);
    size_t l = char_len(p);
    if (at + l > t->max) return false;
    bool first = at == 0 || t->text[at - 1] == ' ';
    bool up = t->mode == OV_T9_UPPER || (t->mode == OV_T9_ABC_FIRST && first);
    memcpy(t->text + at, p, l);
    if (up && l == 1 && *p >= 'a' && *p <= 'z') t->text[at] = (char)(*p - 32);
    if (up && l == 2) t->text[at + 1] = (char)((unsigned char)p[1] - 32);
    t->text[at + l] = 0;
    return true;
}

void ov_t9_init(ov_t9_t *t, const char *text, size_t max, bool ascii, uint8_t mode)
{
    memset(t, 0, sizeof *t);
    t->max = max > OV_T9_MAX ? OV_T9_MAX : max;
    t->ascii = ascii;
    t->mode = mode < OV_T9_MODES ? mode : OV_T9_ABC_FIRST;
    t->key = -1;
    if (text) strncpy(t->text, text, t->max);
}

void ov_t9_commit(ov_t9_t *t) { t->key = -1; }

bool ov_t9_pending(const ov_t9_t *t, uint32_t now_ms) { return t->key >= 0 && now_ms - t->at < OV_T9_WAIT_MS; }

void ov_t9_digit(ov_t9_t *t, int key)
{
    if (key < 0 || key > 9) return;
    t->key = -1;
    size_t n = strlen(t->text);
    if (n + 1 > t->max) return;
    t->text[n] = (char)('0' + key);
    t->text[n + 1] = 0;
}

void ov_t9_key(ov_t9_t *t, int key, uint32_t now_ms)
{
    if (key < 0 || key > 9) return;
    if (t->mode == OV_T9_DIGITS) { ov_t9_digit(t, key); return; }
    if (t->key == key && ov_t9_pending(t, now_ms)) {
        int n = choices(key, t->ascii), pos = (t->pos + 1) % n;
        size_t at = last_at(t->text);
        char old[3] = "";
        strncpy(old, t->text + at, 2);
        if (put(t, at, key, pos)) t->pos = (uint8_t)pos;
        else { strcpy(t->text + at, old); t->pos = 0; put(t, at, key, 0); }   /* no room for an accent */
    } else {
        t->key = -1;
        if (!put(t, strlen(t->text), key, 0)) return;
        t->key = (int8_t)key;
        t->pos = 0;
    }
    t->at = now_ms;
}

void ov_t9_back(ov_t9_t *t)
{
    t->key = -1;
    t->text[last_at(t->text)] = 0;
}

void ov_t9_next_mode(ov_t9_t *t)
{
    t->key = -1;
    t->mode = (uint8_t)((t->mode + 1) % OV_T9_MODES);
}

int ov_t9_length(const ov_t9_t *t)
{
    int n = 0;
    for (const char *p = t->text; *p; p++) n += ((unsigned char)*p & 0xC0) != 0x80;
    return n;
}
