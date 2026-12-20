/*
 * emu.h - glue between the Gwenesis core and this hardware: the frame loop on core 1,
 * YM2612 offload to core 0, save states, game loading and the API used by the menu
 * and the web server.
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>

/**
 * Prepares the console: allocates VRAM, loads the ROM into Gwenesis, sets the region,
 * starts the YM2612 task and resets the emulation.
 * @param rom          ROM image (byte-swapped in place by Gwenesis)
 * @param rom_size     ROM size in bytes
 * @param path         file path of the ROM ("" if unknown)
 * @param rom_on_heap  true if `rom` was allocated with heap_caps_malloc and may be freed later
 * @return false when there is not enough memory
 */
bool emu_init(void *rom, size_t rom_size, const char *path, bool rom_on_heap);
/* rom may be NULL: then no game runs and the emulator task starts with the menu. */

/** Starts the emulation task on core 1 (CORE_EMU). */
void emu_start_task(void);

/** Saves the complete console state to a file. Returns false on a write error. */
bool emu_save_state(const char *path);

/** Loads a console state from a file. On a bad file the game is reset. Returns false on error. */
bool emu_load_state(const char *path);

// --- For the menu (called from the emulation task while the game is paused) ---

/** Loads another game from the SD card, resets the console and remembers it as the last game. */
bool emu_load_game(const char *path);

/** True when a game is loaded. */
bool emu_has_game(void);

/** Path of the loaded game file ("" if none). */
const char *emu_game_path(void);

/** Size of the loaded ROM in bytes. */
size_t emu_game_size(void);

/** Resets the console (re-applies the region setting). */
void emu_reset(void);

/** Emulation speed measured over the last statistics interval [frames/s]. */
float emu_fps(void);

// --- From the web server (another task) ---

/** Asks the emulation task to load this game at the next frame (thread-safe, non-blocking). */
void emu_request_game(const char *path);

/** True while a game requested with emu_request_game() is waiting to be loaded. */
bool emu_game_pending(void);
