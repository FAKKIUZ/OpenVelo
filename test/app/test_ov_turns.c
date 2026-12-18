/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ov_turns.h"

int main(void)
{
    /* 1 px = 1 m: 200 m north, then east */
    int32_t x[41], y[41];
    float cum[41];
    for (int i = 0; i <= 40; i++) {
        x[i] = i <= 20 ? 0 : (i - 20) * 10;
        y[i] = i <= 20 ? -i * 10 : -200;
        cum[i] = i * 10.0f;
    }
    ov_turn_t t;
    assert(ov_turn_next(x, y, cum, 41, 0, 1000, &t));
    assert(fabsf(t.at_m - 200) < 11 && fabsf(t.angle - 90) < 1 && fabsf(t.out - 90) < 1);
    assert(!ov_turn_next(x, y, cum, 41, 240, 1000, &t));       /* already passed */
    assert(!ov_turn_next(x, y, cum, 41, 0, 150, &t));          /* too far ahead */
    assert(!ov_turn_next(x, y, cum, 2, 0, 1000, &t));

    /* a bend: one road coming from the south and leaving east */
    float be[] = { 0, 0, 100 }, bn[] = { -100, 0, 0 };
    ov_arms_t a = { 0 };
    ov_arms_way(&a, be, bn, 3, "Via Curva");
    assert(a.n == 2 && !ov_arms_junction(&a));

    /* a crossing road makes it a junction; its name is given with an English variant */
    float ce[] = { -100, 100 }, cn[] = { 0, 0 };
    memset(&a, 0, sizeof a);
    ov_arms_way(&a, be, bn, 2, "Via Sud");
    ov_arms_way(&a, ce, cn, 2, "Via Roma\ren");
    assert(a.n == 3 && ov_arms_junction(&a));
    assert(!strcmp(ov_arms_name(&a, 90), "Via Roma"));
    assert(!strcmp(ov_arms_name(&a, 0), ""));

    /* a road 50 m away is ignored */
    float fn[] = { 50, 50 };
    ov_arms_way(&a, ce, fn, 2, "Lontana");
    assert(a.n == 3);
    /* straight on, going north: nothing ahead, or a name missing with three roads: silent */
    assert(!ov_arms_straight(&a, 0, 0));
    float ne[] = { 0, 0 }, nn[] = { 0, 100 };
    ov_arms_way(&a, ne, nn, 2, "Via Nord");
    assert(a.n == 4 && ov_arms_straight(&a, 0, 0));     /* the road changes its name */
    /* same name before and after: silent, even with four roads */
    ov_arms_t b = { 0 };
    float se[] = { 0, 0 }, sn[] = { -100, 0 };
    ov_arms_way(&b, se, sn, 2, "Via Dritta");
    ov_arms_way(&b, ne, nn, 2, "Via Dritta");
    ov_arms_way(&b, ce, cn, 2, "Via Laterale");
    assert(b.n == 4 && !ov_arms_straight(&b, 0, 0));
    /* a name missing: three roads silent, four announce */
    ov_arms_t c = { 0 };
    ov_arms_way(&c, se, sn, 2, "Via Dritta");
    ov_arms_way(&c, ne, nn, 2, NULL);
    ov_arms_way(&c, ce, cn, 2, "Via Laterale");
    assert(c.n == 4 && ov_arms_straight(&c, 0, 0));
    ov_arms_t d = { 0 };
    ov_arms_way(&d, se, sn, 2, "Via Dritta");
    ov_arms_way(&d, ne, nn, 2, NULL);
    assert(d.n == 2 && !ov_arms_straight(&d, 0, 0));
    ov_turn_t st;
    float qx, qy;
    assert(ov_turn_at(x, y, cum, 41, 105, &st, &qx, &qy) && st.index == 10 && fabsf(st.angle) < 1 && fabsf(st.out) < 1);
    assert(fabsf(qx) < 0.5f && fabsf(qy + 105) < 0.5f);          /* between two points */
    assert(ov_turn_at(x, y, cum, 41, 200, &st, &qx, &qy) && fabsf(st.angle - 90) < 1);
    assert(!ov_turn_at(x, y, cum, 41, -1, &st, &qx, &qy) && !ov_turn_at(x, y, cum, 41, 401, &st, &qx, &qy));
    assert(!ov_turn_at(x, y, cum, 2, 5, &st, &qx, &qy));
    /* words of the rejoin card: 45 keep, 90 turn, 135 hairpin, 180 turn around; sign = side */
    assert(!strcmp(ov_turn_text(45), "Tieni la destra") && !strcmp(ov_turn_text(-45), "Tieni la sinistra"));
    assert(!strcmp(ov_turn_text(90), "Svolta a destra") && !strcmp(ov_turn_text(-90), "Svolta a sinistra"));
    assert(!strcmp(ov_turn_text(135), "Tornante a destra") && !strcmp(ov_turn_text(-135), "Tornante a sinistra"));
    assert(!strcmp(ov_turn_text(180), "Torna indietro") && !strcmp(ov_turn_text(-180), "Torna indietro"));
    assert(!strcmp(ov_turn_text(67), "Tieni la destra") && !strcmp(ov_turn_text(68), "Svolta a destra"));
    assert(!strcmp(ov_turn_text(-112), "Svolta a sinistra") && !strcmp(ov_turn_text(-113), "Tornante a sinistra"));
    assert(!strcmp(ov_turn_text(157), "Tornante a destra") && !strcmp(ov_turn_text(158), "Torna indietro"));
    assert(!strcmp(ov_turn_text(0), "Tieni la destra"));
    /* card closed by a tap: hidden for that turn, back at 50 m if closed further away */
    ov_dismiss_t dm = { false, 0 };
    assert(!ov_dismiss_step(&dm, true, 190, 230, 50));
    ov_dismiss_tap(&dm);
    assert(ov_dismiss_step(&dm, true, 150, 230, 50));
    assert(ov_dismiss_step(&dm, true, 52, 230, 50));
    assert(!ov_dismiss_step(&dm, true, 48, 230, 50));            /* near the turn: shown again */
    ov_dismiss_tap(&dm);
    assert(ov_dismiss_step(&dm, true, 30, 230, 50));             /* closed at 50 m or less: stays hidden */
    assert(ov_dismiss_step(&dm, true, 10, 230, 50));
    assert(!ov_dismiss_step(&dm, true, 180, 230, 50));           /* jump up: another turn */
    ov_dismiss_tap(&dm);
    assert(ov_dismiss_step(&dm, true, 185, 230, 50));            /* GPS noise: still hidden */
    assert(!ov_dismiss_step(&dm, false, 0, 230, 50));            /* no turn: forgotten */
    assert(!ov_dismiss_step(&dm, true, 150, 230, 50));
    puts("turns: ok");
    return 0;
}
