#include "v80-tile.h"
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#ifndef V80_BARE
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#ifdef V80_GEMMINI
#include "include/gemmini.h"
_Static_assert(DIM == V80_HEADS && sizeof(elem_t) == 1 && sizeof(acc_t) == 4,
               "V80 Qwen requires a 16x16 INT8 Gemmini with INT32 accumulators");
#endif

uint64_t v80_projection_calls, v80_projection_tiles;

const char *v80_tile_backend(void) {
#ifdef V80_GEMMINI
    return "Gemmini";
#else
    return "host-reference";
#endif
}

#ifndef V80_BARE
static const struct v80_pack_header *weights;
uint64_t v80_packed_calls, v80_packed_dispatches;

int v80_map_weights(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) < 0 || st.st_size < (off_t)sizeof(*weights)) {
        close(fd);
        errno = EINVAL;
        return -1;
    }
    struct v80_pack_header *header = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (header == MAP_FAILED) return -1;
    uint64_t offset = sizeof(*header);
    if (memcmp(header->magic, V80_PACK_MAGIC, sizeof(header->magic)) ||
        !header->count || header->count > V80_PACK_LIMIT) goto invalid;
    for (unsigned i = 0; i < header->count; ++i) {
        const struct v80_pack_entry *entry = &header->entries[i];
        if (!memchr(entry->name, 0, sizeof(entry->name)) || entry->offset != offset ||
            !entry->inputs || entry->inputs % V80_BLOCK ||
            !entry->outputs || entry->outputs % V80_COLUMNS) goto invalid;
        uint64_t blocks = (uint64_t)(entry->inputs / V80_BLOCK) * (entry->outputs / V80_COLUMNS);
        if (blocks > ((uint64_t)st.st_size - offset) / sizeof(struct v80_weight_block)) goto invalid;
        offset += blocks * sizeof(struct v80_weight_block);
    }
    if (offset != (uint64_t)st.st_size) goto invalid;
    weights = header;
    return 0;
invalid:
    munmap(header, st.st_size);
    errno = EINVAL;
    return -1;
}

const struct v80_weight_block *v80_find_weights(const char *name, int64_t inputs, int64_t outputs) {
    if (!weights) return NULL;
    for (unsigned i = 0; i < weights->count; ++i) {
        const struct v80_pack_entry *entry = &weights->entries[i];
        if (entry->inputs == inputs && entry->outputs == outputs && !strcmp(entry->name, name))
            return (const struct v80_weight_block *)((const char *)weights + entry->offset);
    }
    return NULL;
}

static void *allocate_tile(size_t size) {
    void *tile = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tile == MAP_FAILED) {
        perror("V80 tile mmap");
        abort();
    }
#ifdef V80_GEMMINI
    if (mlock(tile, size) != 0) {
        perror("V80 Gemmini DMA mlock");
        abort();
    }
    gemmini_flush(0);
#endif
    return tile;
}

struct v80_tile *v80_open_tile(void) {
    return allocate_tile(sizeof(struct v80_tile));
}

struct v80_wide_tile *v80_open_wide_tile(void) {
    return allocate_tile(sizeof(struct v80_wide_tile));
}

void v80_close_wide_tile(struct v80_wide_tile *tile) {
    munmap(tile, sizeof(*tile));
}

void v80_mul_wide_tile(struct v80_wide_tile *tile, unsigned tokens) {
#ifdef V80_GEMMINI
    tiled_matmul_auto(tokens, V80_COLUMNS, V80_BLOCK, tile->a[0], tile->b[0],
                      NULL, tile->c[0], V80_BLOCK, V80_COLUMNS, V80_COLUMNS, V80_COLUMNS,
                      MVIN_SCALE_IDENTITY, MVIN_SCALE_IDENTITY, MVIN_SCALE_IDENTITY,
                      NO_ACTIVATION, ACC_SCALE_IDENTITY, 0, false, false, false,
                      true, false, 0, WS);
    gemmini_fence();
#else
    for (unsigned t = 0; t < tokens; ++t) {
        for (unsigned h = 0; h < V80_COLUMNS; ++h) {
            int32_t sum = 0;
            for (unsigned k = 0; k < V80_BLOCK; ++k)
                sum += tile->a[t][k] * tile->b[k][h];
            tile->c[t][h] = sum;
        }
    }
#endif
}

#endif

void v80_mul_tile(struct v80_tile *tile, unsigned tokens) {
#ifdef V80_GEMMINI
    tiled_matmul_auto(tokens, V80_HEADS, V80_BLOCK, tile->a[0], tile->b[0],
                      NULL, tile->c[0], V80_BLOCK, V80_HEADS, V80_HEADS, V80_HEADS,
                      MVIN_SCALE_IDENTITY, MVIN_SCALE_IDENTITY, MVIN_SCALE_IDENTITY,
                      NO_ACTIVATION, ACC_SCALE_IDENTITY, 0, false, false, false,
                      true, false, 0, WS);
    gemmini_fence();
#else
    for (unsigned t = 0; t < tokens; ++t) {
        for (unsigned h = 0; h < V80_HEADS; ++h) {
            int32_t sum = 0;
            for (unsigned k = 0; k < V80_BLOCK; ++k) {
                sum += tile->a[t][k] * tile->b[k][h];
            }
            tile->c[t][h] = sum;
        }
    }
#endif
}

#ifndef V80_BARE
void v80_close_tile(struct v80_tile *tile) {
    munmap(tile, sizeof(*tile));
}
#endif
