/*
 * storage.c - SD card mounting and ROM loading (see storage.h).
 */
#include "storage.h"
#include "board.h"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "sdmmc_cmd.h"
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "log.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define ROM_MAX_SIZE  (4 * 1024 * 1024)   // largest supported ROM (no mapper for bigger games)

bool storage_init(void)
{
    // FAT mount options: never format automatically, up to 4 open files at once
    esp_vfs_fat_sdmmc_mount_config_t mount = {
        .format_if_mount_failed = false,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };
    sdmmc_card_t *card;
    esp_err_t err;

#if SD_USE_SPI
    // SD card on its own SPI bus (SPI3), separate from the LCD
    spi_bus_config_t bus = {
        .mosi_io_num = SD_PIN_MOSI,
        .miso_io_num = SD_PIN_MISO,
        .sclk_io_num = SD_PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    gpio_set_pull_mode(SD_PIN_MISO, GPIO_PULLUP_ONLY);   // SD cards need a pull-up on DO
    err = spi_bus_initialize(SD_SPI_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        LOGE("sd", "SPI3 init: %s", esp_err_to_name(err));
        return false;
    }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SD_SPI_HOST;
    host.max_freq_khz = SD_FREQ_KHZ;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.gpio_cs = SD_PIN_CS;
    slot.host_id = SD_SPI_HOST;
    err = esp_vfs_fat_sdspi_mount(SD_MOUNT, &host, &slot, &mount, &card);
    const char *mode = "SPI";
#else
    // SD card on the SDMMC controller (bare microSD socket)
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SD_FREQ_KHZ;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = SD_BUS_WIDTH;
    slot.clk = SD_PIN_CLK;
    slot.cmd = SD_PIN_CMD;
    slot.d0 = SD_PIN_D0;
#if SD_BUS_WIDTH == 4
    slot.d1 = SD_PIN_D1;
    slot.d2 = SD_PIN_D2;
    slot.d3 = SD_PIN_D3;
#endif
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    err = esp_vfs_fat_sdmmc_mount(SD_MOUNT, &host, &slot, &mount, &card);
    const char *mode = SD_BUS_WIDTH == 4 ? "SDMMC 4-bit" : "SDMMC 1-bit";
#endif

    if (err != ESP_OK) {
        // Explain the most common causes in the log
        LOGE("sd", "Karta SD: błąd 0x%x (%s), tryb %s, %d kHz",
                 err, esp_err_to_name(err), mode, SD_FREQ_KHZ);
        if (err == ESP_ERR_TIMEOUT)
            LOGE("sd", "Karta nie odpowiada: sprawdź przewody, zasilanie modułu i czy MISO/MOSI nie są zamienione");
        else if (err == ESP_ERR_INVALID_RESPONSE || err == ESP_ERR_INVALID_CRC)
            LOGE("sd", "Zakłócenia na liniach: skróć przewody, zmniejsz SD_FREQ_KHZ");
        else if (err == ESP_FAIL)
            LOGE("sd", "Karta odpowiada, ale nie ma systemu plików FAT32 (sformatuj kartę)");
        return false;
    }
    LOGF_SD("Karta SD zamontowana (%s)", mode);
    sdmmc_card_print_info(stdout, card);
    // the save state folder must exist before the menu writes to it
    mkdir(SD_MOUNT "/saves", 0777);
    mkdir(SD_SAVE_DIR, 0777);
    return true;
}

// True for Mega Drive ROM file extensions (.bin .md .gen .smd)
static bool is_rom(const char *name)
{
    const char *ext = strrchr(name, '.');
    return ext && (!strcasecmp(ext, ".bin") || !strcasecmp(ext, ".md") ||
                   !strcasecmp(ext, ".gen") || !strcasecmp(ext, ".smd"));
}

bool storage_find_first_rom(char *path, size_t path_len)
{
    DIR *dir = opendir(SD_ROM_DIR);
    if (!dir) {
        LOGW("sd", "Brak katalogu %s", SD_ROM_DIR);
        return false;
    }
    struct dirent *e;
    bool found = false;
    while ((e = readdir(dir))) {
        if (e->d_type == DT_REG && is_rom(e->d_name)) {
            snprintf(path, path_len, "%s/%s", SD_ROM_DIR, e->d_name);
            found = true;
            break;
        }
    }
    closedir(dir);
    return found;
}

// Allocates a ROM buffer in PSRAM, rounded up to 64 KB and filled with 0xFF.
static void *alloc_rom(size_t size)
{
    // 64 KB alignment: Gwenesis reads the ROM without checking the end of a bank
    size_t alloc = (size & ~0xFFFF) + 0x10000;
    void *buf = heap_caps_malloc(alloc, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (buf)
        memset(buf, 0xFF, alloc);
    return buf;
}

void *storage_load_rom(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    size_t len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len == 0 || len > ROM_MAX_SIZE) {
        LOGE("sd", "Nieobsługiwany rozmiar ROM: %u", (unsigned)len);
        fclose(f);
        return NULL;
    }
    void *buf = alloc_rom(len);
    if (buf && fread(buf, 1, len, f) != len) {
        heap_caps_free(buf);
        buf = NULL;
    }
    fclose(f);
    *size = len;
    LOGF_SD("Wczytano %s (%u KB)", path, (unsigned)(len / 1024));
    return buf;
}

void *storage_load_rom_partition(size_t *size)
{
    const esp_partition_t *p = esp_partition_find_first(0x40, ESP_PARTITION_SUBTYPE_ANY, "romtest");
    if (!p)
        return NULL;
    // Mega Drive header: the ROM end address is at 0x1A4 (big-endian)
    uint8_t hdr[4];
    if (esp_partition_read(p, 0x1A4, hdr, 4) != ESP_OK)
        return NULL;
    size_t len = ((hdr[0] << 24) | (hdr[1] << 16) | (hdr[2] << 8) | hdr[3]) + 1;
    if (len < 0x200 || len > p->size || len > ROM_MAX_SIZE) {
        LOGW("sd", "Partycja romtest pusta albo bez nagłówka");
        return NULL;
    }
    void *buf = alloc_rom(len);
    if (!buf || esp_partition_read(p, 0, buf, len) != ESP_OK)
        return NULL;
    *size = len;
    LOGF_SD("Wczytano ROM z partycji romtest (%u KB)", (unsigned)(len / 1024));
    return buf;
}
