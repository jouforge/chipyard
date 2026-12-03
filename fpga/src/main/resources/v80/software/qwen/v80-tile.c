#include "v80-tile.h"
#include <stdio.h>
#include <stdlib.h>
#ifndef V80_BARE
#include <sys/mman.h>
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
struct v80_tile *v80_open_tile(void) {
    struct v80_tile *tile = mmap(NULL, sizeof(*tile), PROT_READ | PROT_WRITE,
                                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (tile == MAP_FAILED) {
        perror("V80 tile mmap");
        abort();
    }
#ifdef V80_GEMMINI
    if (mlock(tile, sizeof(*tile)) != 0) {
        perror("V80 Gemmini DMA mlock");
        abort();
    }
    gemmini_flush(0);
#endif
    return tile;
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
