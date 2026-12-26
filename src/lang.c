/*
 * lang.c - string table and language selection (the strings themselves are in lang.h).
 */
#include "lang.h"
#include "settings.h"
#include <strings.h>

// lang_table[id][language], built from LANG_STRINGS in lang.h
#define LANG_ROW_(id, pl, en, es, fr, de, cs, ru) { pl, en, es, fr, de, cs, ru },
static const char *const lang_table[L_COUNT][LANG_COUNT] = { LANG_STRINGS(LANG_ROW_) };
#undef LANG_ROW_

// language codes, in the order of LANG_xx
static const char *const lang_codes[LANG_COUNT] = { "pl", "en", "es", "fr", "de", "cs", "ru" };

// Current language, Polish if settings.lang is out of range
static int cur_lang(void)
{
    return (settings.lang >= 0 && settings.lang < LANG_COUNT) ? settings.lang : LANG_PL;
}

const char *T(lang_str_t id)
{
    return (id >= 0 && id < L_COUNT) ? lang_table[id][cur_lang()] : "?";
}

const char *lang_code(void) { return lang_codes[cur_lang()]; }

int lang_from_code(const char *code)
{
    for (int i = 0; i < LANG_COUNT; i++)
        if (!strncasecmp(code, lang_codes[i], 2)) return i;
    return -1;
}
