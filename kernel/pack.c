#include "w12_pack.h"
#include <stddef.h>

struct limine_file {
    uint64_t revision;
    void *address;
    uint64_t size;
    char *path;
    char *string;
    uint32_t media_type;
    uint32_t unused;
};
struct limine_module_response {
    uint64_t revision;
    uint64_t module_count;
    struct limine_file **modules;
};

#define W12_PACK_CACHE_CAPACITY (2U * 1024U * 1024U)
#define W12_PACK_MAX_ENTRIES 128U

typedef struct {
    char name[33];
    const uint8_t *data;
    uint32_t size;
} pack_entry_t;

/* Limine modules are already memory-resident. Copy the complete package into
   a private immutable cache once, then all app and page opens are RAM-only. */
static uint8_t pack_cache[W12_PACK_CACHE_CAPACITY];
static uint32_t pack_size;
static uint32_t pack_entry_count;
static pack_entry_t pack_entries[W12_PACK_MAX_ENTRIES];
static int pack_is_ready;

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}
static int path_contains(const char *path, const char *needle) {
    unsigned i, j;
    if (!path || !needle) return 0;
    for (i = 0; path[i]; i++) {
        for (j = 0; needle[j] && path[i + j] == needle[j]; j++) {}
        if (!needle[j]) return 1;
    }
    return 0;
}
static int name_equal(const char *a, const char *b) {
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
    }
    return *a == 0 && *b == 0;
}

void w12_pack_init(struct limine_module_response *response) {
    uint64_t i;
    pack_size = 0;
    pack_entry_count = 0;
    pack_is_ready = 0;
    if (!response || !response->modules) return;

    for (i = 0; i < response->module_count; i++) {
        struct limine_file *file = response->modules[i];
        const uint8_t *source;
        uint32_t count, j;
        uint64_t table_end;
        if (!file || !file->address || !file->path ||
            !path_contains(file->path, "W12PACK.DAT")) continue;
        if (file->size < 16 || file->size > W12_PACK_CACHE_CAPACITY) continue;
        source = (const uint8_t *)file->address;
        if (source[0] != 'W' || source[1] != '1' || source[2] != '2' ||
            source[3] != 'P' || source[4] != 'A' || source[5] != 'C' ||
            source[6] != 'K' || source[7] != '1' || rd32(source + 8) != 1) continue;
        count = rd32(source + 12);
        if (count == 0 || count > W12_PACK_MAX_ENTRIES) continue;
        table_end = 16ULL + (uint64_t)count * 48ULL;
        if (table_end > file->size) continue;

        for (j = 0; j < (uint32_t)file->size; j++) pack_cache[j] = source[j];
        pack_size = (uint32_t)file->size;
        pack_entry_count = 0;
        for (j = 0; j < count; j++) {
            const uint8_t *entry = pack_cache + 16 + j * 48U;
            uint64_t offset = rd64(entry + 32);
            uint64_t size = rd64(entry + 40);
            unsigned k;
            pack_entry_t *cached = &pack_entries[pack_entry_count];
            for (k = 0; k < 32; k++) cached->name[k] = (char)entry[k];
            cached->name[32] = 0;
            if (offset < table_end || offset > pack_size || size > pack_size - offset ||
                size > 0xFFFFFFFFULL || cached->name[0] == 0) {
                pack_entry_count = 0;
                pack_size = 0;
                break;
            }
            cached->data = pack_cache + (uint32_t)offset;
            cached->size = (uint32_t)size;
            pack_entry_count++;
        }
        if (pack_entry_count == count) pack_is_ready = 1;
        else pack_entry_count = 0;
        return;
    }
}

w12_blob_t w12_pack_find(const char *name) {
    w12_blob_t blob;
    uint32_t i;
    blob.data = NULL;
    blob.size = 0;
    if (!pack_is_ready || !name) return blob;
    for (i = 0; i < pack_entry_count; i++) {
        if (name_equal(pack_entries[i].name, name)) {
            blob.data = pack_entries[i].data;
            blob.size = pack_entries[i].size;
            return blob;
        }
    }
    return blob;
}

int w12_pack_image(const uint8_t **data, uint32_t *size) {
    if (!data || !size || !pack_is_ready || pack_size == 0) return 0;
    *data = pack_cache;
    *size = pack_size;
    return 1;
}

int w12_pack_ready(void) { return pack_is_ready; }
