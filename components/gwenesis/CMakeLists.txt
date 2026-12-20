# Gwenesis (https://github.com/bzhxx/gwenesis), wersja z retro-go
# Licencja: AGPL-3.0 (patrz LICENSE)
idf_component_register(
    SRC_DIRS "src/bus" "src/cpus/M68K" "src/cpus/Z80" "src/io" "src/savestate" "src/sound" "src/vdp"
    INCLUDE_DIRS "." "src/bus" "src/cpus/M68K" "src/cpus/Z80" "src/io" "src/savestate" "src/sound" "src/vdp"
    PRIV_REQUIRES esp_timer
)
# RETRO_GO: load_cartridge() używa bufora ROM bez kopiowania (oszczędza 4 MB PSRAM)
target_compile_definitions(${COMPONENT_LIB} PRIVATE RETRO_GO=1)
# Duże tablice YM2612 trafiają do PSRAM przez EXT_RAM_BSS_ATTR (patrz ym2612.c)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -w -std=gnu17 -Wno-incompatible-pointer-types -Wno-int-conversion)
