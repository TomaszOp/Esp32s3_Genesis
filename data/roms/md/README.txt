PL: Wrzuć tu gry (.bin .md .gen .smd, do 4 MB) i wgraj je do flash poleceniem
    pio run -t uploadfs
    Działa, gdy w src/board.h jest  #define STORAGE STORAGE_FLASH.
    UWAGA: uploadfs kasuje całą partycję flash, także zapisy stanu (/flash/saves/md).
EN: Put games here (.bin .md .gen .smd, up to 4 MB) and write them to flash with
    pio run -t uploadfs
    Used when src/board.h has  #define STORAGE STORAGE_FLASH.
    NOTE: uploadfs erases the whole flash partition, save states too (/flash/saves/md).
