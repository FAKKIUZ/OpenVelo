/* Map names to the ASCII of the built-in font. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../app/main/mapnames.h"
#include "../../app/main/mapfold.inc"

static int check(const char *in, size_t size, const char *want)
{
    char out[64];
    mapnames_fold(out, in, size);
    if (!strcmp(out, want)) return 0;
    printf("FAIL: \"%s\" -> \"%s\", expected \"%s\"\n", in, out, want);
    return 1;
}

int main(void)
{
    int bad = 0;
    bad += check("Curno", 32, "Curno");
    bad += check("Cant\xc3\xb9", 32, "Cantu");
    bad += check("Sant\xe2\x80\x99" "Antonio", 32, "Sant'Antonio");
    bad += check("Łódź", 32, "Lodz");
    bad += check("Škofja Loka", 32, "Skofja Loka");
    bad += check("București Brașov", 32, "Bucuresti Brasov");
    bad += check("Санкт-Петербург", 32, "Sankt-Peterburg");
    bad += check("Київ", 32, "Kiyiv");
    bad += check("Αθήνα", 32, "Athina");
    bad += check("北京", 32, "");
    bad += check("Via 北京", 32, "");
    bad += check("Via Roma ★", 32, "Via Roma ");
    bad += check("Улица №5", 32, "Ulitsa N5");
    bad += check("Parco 🌳", 32, "Parco ");
    bad += check("Gəncə", 32, "Gence");
    bad += check("Roma\rde\bRom", 32, "Roma");
    bad += check("Щука", 4, "Shc");
    bad += check("Ab\xd0", 32, "Ab");
    bad += check("A\x80z", 32, "Az");
    if (bad) return 1;
    puts("test_mapnames_fold: ok");
    return 0;
}
