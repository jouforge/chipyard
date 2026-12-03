#ifndef V80_TILE_H
#define V80_TILE_H

#include <stdint.h>

enum { V80_HEADS = 16, V80_BLOCK = 32 };

struct v80_tile {
    int8_t a[V80_HEADS][V80_BLOCK];
    int8_t b[V80_BLOCK][V80_HEADS];
    int32_t c[V80_HEADS][V80_HEADS];
};

#ifdef __cplusplus
extern "C" {
#endif
const char *v80_tile_backend(void);
struct v80_tile *v80_open_tile(void);
void v80_mul_tile(struct v80_tile *tile, unsigned tokens);
void v80_close_tile(struct v80_tile *tile);
void v80_profile_begin(void);
void v80_profile_report(unsigned step);
extern uint64_t v80_projection_calls, v80_projection_tiles;
#ifdef __cplusplus
}
#endif
#endif
