/*
 * menu.h - on-screen emulator menu (like NAV in the C64 emulator): game list,
 * save/load state, reset, settings and information. It opens with a short press of
 * MENU (device button or web pad).
 */
#pragma once

/** Runs the menu. Called from the emulation task; blocks until the player returns to the game. */
void menu_run(void);
