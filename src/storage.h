/*
 * storage.h - SD card and ROM loading.
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

/** Mounts the SD card at SD_MOUNT (SPI or SDMMC, see board.h). Returns false when there is no card. */
bool storage_init(void);

/** Finds the first game (.bin .md .gen .smd) in SD_ROM_DIR and writes its path to `path`. */
bool storage_find_first_rom(char *path, size_t path_len);

/** Loads a ROM file into PSRAM (size rounded up to 64 KB). Returns the buffer or NULL; *size = file size. */
void *storage_load_rom(const char *path, size_t *size);

/** Loads the game from the "romtest" flash partition (written with esptool) when there is no SD card. */
void *storage_load_rom_partition(size_t *size);
