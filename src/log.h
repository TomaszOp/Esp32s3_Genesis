/*
 * log.h - serial console logs, switched on and off per group (as in Esp32s3_c64Frodo).
 *
 * Every group has a switch in board.h, e.g. #define LOG_SOUND "sound".
 * LOGF_SOUND("Volume %d", v) prints "[sound] Volume 8" (the macro adds the newline).
 * A commented-out switch makes the macro empty: the program contains no code for
 * that log and its arguments are not evaluated.
 *
 * Errors (LOGE) and warnings (LOGW) depend only on LOG_ERRORS, so disabling a group
 * never hides e.g. a missing SD card. Their tag is a string: LOGE("sd", "...").
 */
#pragma once
#include <stdio.h>
#include "board.h"

// Prints "[tag] message\n"; tag must be a string literal
#define LOG_PRINT_(tag, fmt, ...)   printf("[" tag "] " fmt "\n", ##__VA_ARGS__)
// Empty statement used for disabled groups (arguments are dropped)
#define LOG_NONE_(...)              do { } while (0)

// One LOGF_<GROUP>(fmt, ...) macro per group in board.h

#ifdef LOG_SYS
#define LOGF_SYS(fmt, ...)      LOG_PRINT_(LOG_SYS, fmt, ##__VA_ARGS__)
#else
#define LOGF_SYS(...)           LOG_NONE_()
#endif
#ifdef LOG_SETTINGS
#define LOGF_SETTINGS(fmt, ...) LOG_PRINT_(LOG_SETTINGS, fmt, ##__VA_ARGS__)
#else
#define LOGF_SETTINGS(...)      LOG_NONE_()
#endif
#ifdef LOG_SD
#define LOGF_SD(fmt, ...)       LOG_PRINT_(LOG_SD, fmt, ##__VA_ARGS__)
#else
#define LOGF_SD(...)            LOG_NONE_()
#endif
#ifdef LOG_EMU
#define LOGF_EMU(fmt, ...)      LOG_PRINT_(LOG_EMU, fmt, ##__VA_ARGS__)
#else
#define LOGF_EMU(...)           LOG_NONE_()
#endif
#ifdef LOG_SOUND
#define LOGF_SOUND(fmt, ...)    LOG_PRINT_(LOG_SOUND, fmt, ##__VA_ARGS__)
#else
#define LOGF_SOUND(...)         LOG_NONE_()
#endif
#ifdef LOG_LCD
#define LOGF_LCD(fmt, ...)      LOG_PRINT_(LOG_LCD, fmt, ##__VA_ARGS__)
#else
#define LOGF_LCD(...)           LOG_NONE_()
#endif
#ifdef LOG_INPUT
#define LOGF_INPUT(fmt, ...)    LOG_PRINT_(LOG_INPUT, fmt, ##__VA_ARGS__)
#else
#define LOGF_INPUT(...)         LOG_NONE_()
#endif
#ifdef LOG_MENU
#define LOGF_MENU(fmt, ...)     LOG_PRINT_(LOG_MENU, fmt, ##__VA_ARGS__)
#else
#define LOGF_MENU(...)          LOG_NONE_()
#endif
#ifdef LOG_WIFI
#define LOGF_WIFI(fmt, ...)     LOG_PRINT_(LOG_WIFI, fmt, ##__VA_ARGS__)
#else
#define LOGF_WIFI(...)          LOG_NONE_()
#endif
#ifdef LOG_WEBPAD
#define LOGF_WEBPAD(fmt, ...)   LOG_PRINT_(LOG_WEBPAD, fmt, ##__VA_ARGS__)
#else
#define LOGF_WEBPAD(...)        LOG_NONE_()
#endif
#ifdef LOG_STAT
#define LOGF_STAT(fmt, ...)     LOG_PRINT_(LOG_STAT, fmt, ##__VA_ARGS__)
#else
#define LOGF_STAT(...)          LOG_NONE_()
#endif
// Interval of the periodic [stat] log, if board.h does not set it
#ifndef LOG_INTERVAL_MS
#define LOG_INTERVAL_MS 5000
#endif

// LOGE = error, LOGW = warning; printed with a BŁĄD: / UWAGA: prefix
#ifdef LOG_ERRORS
#define LOGE(tag, fmt, ...)     LOG_PRINT_(tag, "BŁĄD: " fmt, ##__VA_ARGS__)
#define LOGW(tag, fmt, ...)     LOG_PRINT_(tag, "UWAGA: " fmt, ##__VA_ARGS__)
#else
#define LOGE(...)               LOG_NONE_()
#define LOGW(...)               LOG_NONE_()
#endif
