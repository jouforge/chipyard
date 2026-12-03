#ifndef V80_TILE_H
#define V80_TILE_H

#include <stdint.h>

enum { V80_HEADS = 16, V80_BLOCK = 32 };

// The sidecar stores groups of 128 adjacent output channels per quantization block.
enum { V80_COLUMNS = 128, V80_PACK_LIMIT = 256 };
#define V80_PACK_MAGIC "V80QPK1"
struct v80_pack_entry {
    char name[64];
    uint64_t offset;
    uint32_t inputs, outputs;
};
struct v80_pack_header {
    char magic[8];
    uint32_t count;
    uint8_t reserved[52];
    struct v80_pack_entry entries[V80_PACK_LIMIT];
};
struct v80_weight_block {
    int8_t b[V80_BLOCK][V80_COLUMNS];
    float scale[V80_COLUMNS];
};
struct v80_wide_tile {
    int8_t a[V80_HEADS][V80_BLOCK];
    int8_t b[V80_BLOCK][V80_COLUMNS];
    int32_t c[V80_HEADS][V80_COLUMNS];
};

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
int v80_map_weights(const char *path);
const struct v80_weight_block *v80_find_weights(const char *name, int64_t inputs, int64_t outputs);
struct v80_wide_tile *v80_open_wide_tile(void);
void v80_mul_wide_tile(struct v80_wide_tile *tile, unsigned tokens);
void v80_close_wide_tile(struct v80_wide_tile *tile);
extern uint64_t v80_packed_calls, v80_packed_dispatches;
void v80_profile_begin(void);
void v80_profile_report(unsigned step);
extern uint64_t v80_projection_calls, v80_projection_tiles;
#ifdef __cplusplus
}
#endif
#endif
