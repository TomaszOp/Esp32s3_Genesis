/*
 * lang.c - string table and language selection (the strings themselves are in lang.h).
 */
#include "lang.h"
#include "settings.h"
#include <strings.h>

// lang_table[id][language], built from LANG_STRINGS in lang.h
#define LANG_ROW_(id, pl, en) { pl, en },
static const char *const lang_table[L_COUNT][LANG_COUNT] = { LANG_STRINGS(LANG_ROW_) };
#undef LANG_ROW_

const char *T(lang_str_t id)
{
    const int l = (settings.lang >= 0 && settings.lang < LANG_COUNT) ? settings.lang : LANG_PL;
    return (id >= 0 && id < L_COUNT) ? lang_table[id][l] : "?";
}

const char *lang_code(void) { return settings.lang == LANG_EN ? "en" : "pl"; }

int lang_from_code(const char *code)
{
    if (!strncasecmp(code, "pl", 2)) return LANG_PL;
    if (!strncasecmp(code, "en", 2)) return LANG_EN;
    return -1;
}
