/* openvelo: see ov_tr.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "l10n.h"
#include "ov_tr.h"

static const struct { const char *it, *en, *ru; } k_tr[] = {
#define T(it, en, ru) { it, en, ru },
#include "ov_tr.inc"
#undef T
};

const char *ov_tr(const char *italian)
{
    language_t lang = l10n_current();
    if (!italian || lang == LANG_IT) return italian;
    for (size_t i = 0; i < sizeof k_tr / sizeof k_tr[0]; i++)
        if (!strcmp(italian, k_tr[i].it)) return lang == LANG_RU ? k_tr[i].ru : k_tr[i].en;
    return italian;
}
