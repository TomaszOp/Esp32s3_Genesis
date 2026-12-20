# littlefs_image.py - PlatformIO extra script: builds the LittleFS image for
# "pio run -t buildfs" / "pio run -t uploadfs" with littlefs-python instead of the
# old mklittlefs from the PlatformIO registry (that one allows only 31-character
# file names, too short for most game names, and the limit would also stay in the
# flash file system for files uploaded from the web page later).
#
# The image matches the esp_littlefs settings on the ESP32: 4096-byte blocks,
# 128-byte read/program size, file names up to 255 characters.
# littlefs-python is installed into the PlatformIO Python on first use.
Import("env")

import os
from SCons.Action import Action

BLOCK_SIZE = 4096
IO_SIZE = 128   # CONFIG_LITTLEFS_READ_SIZE / CONFIG_LITTLEFS_WRITE_SIZE


def build_littlefs(target, source, env):
    try:
        from littlefs import LittleFS
    except ImportError:
        env.Execute(env.VerboseAction('"$PYTHONEXE" -m pip install "littlefs-python>=0.12"',
                                      "Installing littlefs-python"))
        from littlefs import LittleFS

    size = int(env["FS_SIZE"])
    src = str(source[0])
    fs = LittleFS(block_size=BLOCK_SIZE, block_count=size // BLOCK_SIZE,
                  read_size=IO_SIZE, prog_size=IO_SIZE, name_max=255)
    used = 0
    for root, dirs, files in os.walk(src):
        dirs.sort()
        rel = os.path.relpath(root, src).replace(os.sep, "/")
        folder = "" if rel == "." else "/" + rel
        if folder:
            fs.makedirs(folder, exist_ok=True)
        for name in sorted(files):
            with open(os.path.join(root, name), "rb") as f:
                data = f.read()
            with fs.open(folder + "/" + name, "wb") as f:
                f.write(data)
            used += len(data)
            print("  %s/%s (%d KB)" % (folder, name, (len(data) + 1023) // 1024))
    with open(str(target[0]), "wb") as f:
        f.write(fs.context.buffer)
    print("LittleFS: %d KB of files in a %d KB image" % (used // 1024, size // 1024))
    return 0


# The platform has already created the image target (with mklittlefs) when this
# script runs; only the action of that target is replaced. FS_SIZE still comes
# from the filesystem partition in partitions.csv.
if set(["buildfs", "uploadfs", "uploadfsota"]) & set(COMMAND_LINE_TARGETS):
    image = env.File(os.path.join(env.subst("$BUILD_DIR"), env.subst("${ESP32_FS_IMAGE_NAME}.bin")))
    image.get_executor().set_action_list(
        [Action(build_littlefs, "Building LittleFS image from '$SOURCES' to $TARGET")])
