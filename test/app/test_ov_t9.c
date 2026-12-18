/* openvelo: multi-tap text entry. SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ov_t9.h"

int main(void)
{
    ov_t9_t t;
    ov_t9_init(&t, "", 23, false, OV_T9_ABC_FIRST);
    ov_t9_key(&t, 6, 0);                                   /* M */
    ov_t9_key(&t, 2, 100);                                 /* a */
    ov_t9_key(&t, 7, 200); ov_t9_key(&t, 7, 300); ov_t9_key(&t, 7, 400);   /* r */
    assert(!strcmp(t.text, "Mar"));
    ov_t9_key(&t, 0, 500); ov_t9_key(&t, 2, 600);          /* capital again after a space */
    assert(!strcmp(t.text, "Mar A"));

    /* the same key after the wait writes a new character */
    ov_t9_init(&t, "", 23, false, OV_T9_LOWER);
    ov_t9_key(&t, 2, 0); ov_t9_key(&t, 2, 5000);
    assert(!strcmp(t.text, "aa"));

    /* accented letters, in both cases, removed as one character */
    ov_t9_init(&t, "", 23, false, OV_T9_UPPER);
    for (int i = 0; i < 5; i++) ov_t9_key(&t, 2, i * 10);
    assert(!strcmp(t.text, "\xC3\x80") && ov_t9_length(&t) == 1);
    ov_t9_back(&t);
    assert(!t.text[0]);
    ov_t9_back(&t);
    assert(!t.text[0]);

    /* ascii: no accents, the cycle goes back to the first letter */
    ov_t9_init(&t, "", 63, true, OV_T9_LOWER);
    for (int i = 0; i < 5; i++) ov_t9_key(&t, 2, i * 10);
    assert(!strcmp(t.text, "a"));

    /* digits mode and long press */
    ov_t9_init(&t, "x", 63, true, OV_T9_DIGITS);
    ov_t9_key(&t, 2, 0); ov_t9_key(&t, 2, 10);
    ov_t9_digit(&t, 7);
    assert(!strcmp(t.text, "x227"));

    /* the limit is in bytes and never cuts a character */
    ov_t9_init(&t, "ab", 3, false, OV_T9_LOWER);
    for (int i = 0; i < 5; i++) ov_t9_key(&t, 2, i * 10);   /* the accent does not fit */
    assert(!strcmp(t.text, "aba"));
    ov_t9_key(&t, 3, 9000);
    assert(!strcmp(t.text, "aba"));

    ov_t9_next_mode(&t);
    assert(t.mode == OV_T9_UPPER && !ov_t9_pending(&t, 0));
    puts("PASS: multi-tap keyboard");
    return 0;
}
