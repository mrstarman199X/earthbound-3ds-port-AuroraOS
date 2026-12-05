#include "platform/platform.h"
#include <aurora_app.h>
#include <stdio.h>

#define SAVE_BYTES 8192

static char save_path[FS_NAME_MAX];

bool platform_save_init(void) {
    const char *dir = app_dir();
    if (!dir || !*dir || !fs_available() || !fs_mkdir(dir))
        return false;
    int n = snprintf(save_path, sizeof(save_path), "%s/earthbound.sram", dir);
    return n > 0 && (size_t)n < sizeof(save_path);
}

size_t platform_save_read(void *dst, size_t offset, size_t size) {
    if (!dst || offset >= SAVE_BYTES || size == 0)
        return 0;
    if (size > SAVE_BYTES - offset)
        size = SAVE_BYTES - offset;

    FILE *f = fopen(save_path, "rb");
    if (!f)
        return 0;
    size_t count = 0;
    if (fseek(f, (long)offset, SEEK_SET) == 0)
        count = fread(dst, 1, size, f);
    fclose(f);
    return count;
}

bool platform_save_write(const void *src, size_t offset, size_t size) {
    if (!src || offset >= SAVE_BYTES || size == 0 || size > SAVE_BYTES - offset)
        return false;

    FILE *f = fopen(save_path, "r+b");
    if (!f)
        f = fopen(save_path, "w+b");
    if (!f)
        return false;

    bool ok = fseek(f, (long)offset, SEEK_SET) == 0 &&
              fwrite(src, 1, size, f) == size &&
              fflush(f) == 0;
    if (fclose(f) != 0)
        ok = false;
    return ok;
}
