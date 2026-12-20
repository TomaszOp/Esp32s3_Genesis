/*
 * storage.h - game storage and ROM loading.
 *
 * STORAGE in board.h selects where games (ROM_DIR) and save states (SAVE_DIR) are:
 *   STORAGE_SD    - SD card mounted at /sd
 *   STORAGE_FLASH - LittleFS partition "storage" mounted at /flash (no SD card)
 * The rest of the program only uses ROM_DIR / SAVE_DIR and these functions.
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

/** Mounts the game storage: the SD card (SPI or SDMMC, see board.h) or the flash
 *  LittleFS partition. Returns false when there is no card / partition. */
bool storage_init(void);

/** Size and free space of the game storage in bytes. false = not mounted. */
bool storage_space(unsigned long long *total, unsigned long long *free_b);

/** Finds the first game (.bin .md .gen .smd) in ROM_DIR and writes its path to `path`. */
bool storage_find_first_rom(char *path, size_t path_len);

/** Loads a ROM file into PSRAM (size rounded up to 64 KB). Returns the buffer or NULL; *size = file size. */
void *storage_load_rom(const char *path, size_t *size);
