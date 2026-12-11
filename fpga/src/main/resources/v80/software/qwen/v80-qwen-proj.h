#ifndef V80_QWEN_PROJ_H
#define V80_QWEN_PROJ_H

#include "v80-tile.h"
#include "v80-profile.h"
#include <string.h>

// Included by ggml-cpu.c after its pinned CPU type and quantization headers.
static bool v80_packed_projection(const struct ggml_tensor *w, const struct ggml_tensor *x,
                                  struct ggml_tensor *dst, ggml_from_float_t quantize) {
    if (!quantize || (w->type != GGML_TYPE_Q4_0 && w->type != GGML_TYPE_Q8_0) ||
        x->type != GGML_TYPE_F32 || dst->type != GGML_TYPE_F32 || x->nb[0] != sizeof(float) ||
        dst->nb[0] != sizeof(float) || x->ne[0] != w->ne[0] || x->ne[1] < 1 ||
        x->ne[1] > V80_HEADS || ggml_nrows(x) != x->ne[1] ||
        ggml_nelements(dst) != w->ne[1] * x->ne[1] || dst->ne[0] != w->ne[1] ||
        w->ne[2] != 1 || w->ne[3] != 1) return false;
    const char *name = !strcmp(dst->name, "result_output") ? "token_embd.weight" : w->name;
    const struct v80_weight_block *packed = v80_find_weights(name, w->ne[0], w->ne[1]);
    if (!packed) return false;
    const size_t blocks = w->ne[0] / V80_BLOCK;
    const unsigned tokens = x->ne[1];
    block_q8_0 *input = malloc(tokens * blocks * sizeof(*input));
    GGML_ASSERT(input);
    for (unsigned t = 0; t < tokens; ++t) {
        quantize((const float *)((const char *)x->data + t*x->nb[1]), input + t*blocks, w->ne[0]);
        memset((char *)dst->data + t*dst->nb[1], 0, w->ne[1] * sizeof(float));
    }
    struct v80_wide_tile *tile = v80_open_wide_tile();
    for (int64_t row = 0; row < w->ne[1]; row += V80_COLUMNS) {
        for (size_t b = 0; b < blocks; ++b, ++packed) {
            for (unsigned t = 0; t < tokens; ++t)
                memcpy(tile->a[t], input[t*blocks+b].qs, V80_BLOCK);
            memcpy(tile->b, packed->b, sizeof(tile->b));
            v80_mul_wide_tile(tile, tokens);
            for (unsigned t = 0; t < tokens; ++t) {
                const float scale = GGML_CPU_FP16_TO_FP32(input[t*blocks+b].d);
                float *out = (float *)((char *)dst->data + t*dst->nb[1]) + row;
                for (int h = 0; h < V80_COLUMNS; ++h)
                    out[h] += tile->c[t][h] * (scale * packed->scale[h]);
            }
        }
    }
#ifdef V80_VERIFY_PROJECTIONS
    // Verify every logit and intermediate projection against the original GGUF.
    for (unsigned t = 0; t < tokens; ++t) {
        const float *out = (const float *)((const char *)dst->data + t*dst->nb[1]);
        for (int64_t row = 0; row < w->ne[1]; ++row) {
            float ref;
            const char *weight = (const char *)w->data + row*w->nb[1];
            if (w->type == GGML_TYPE_Q4_0)
                ggml_vec_dot_q4_0_q8_0_generic(w->ne[0], &ref, 0, weight, 0, input+t*blocks, 0, 1);
            else
                ggml_vec_dot_q8_0_q8_0_generic(w->ne[0], &ref, 0, weight, 0, input+t*blocks, 0, 1);
            GGML_ASSERT(fabsf(out[row]-ref) <= 1e-5f*(1+fabsf(ref)));
        }
    }
#endif
    v80_close_wide_tile(tile);
    free(input);
    ++v80_packed_calls;
    v80_packed_dispatches += w->ne[1] / V80_COLUMNS * blocks;
    return true;
}

static bool v80_qwen_projection(const struct ggml_tensor *w,
                                const struct ggml_tensor *x,
                                struct ggml_tensor *dst,
                                ggml_from_float_t quantize) {
    if (v80_packed_projection(w, x, dst, quantize)) return true;
    const char *suffix = strchr(w->name, '.');
    if (!suffix || strncmp(w->name, "blk.", 4) != 0) return false;
    suffix = strchr(suffix + 1, '.');
    if (!suffix || (strcmp(suffix, ".ssm_alpha.weight") &&
                    strcmp(suffix, ".ssm_beta.weight"))) return false;
    enum { embedding = 1024, blocks = embedding / V80_BLOCK };
    if (w->type != GGML_TYPE_Q4_0 || x->type != GGML_TYPE_F32 ||
        dst->type != GGML_TYPE_F32 || !quantize ||
        w->ne[0] != embedding || w->ne[1] != V80_HEADS ||
        x->ne[0] != embedding || x->ne[1] < 1 || x->ne[1] > V80_HEADS ||
        w->ne[2] != 1 || w->ne[3] != 1 || x->ne[2] != 1 || x->ne[3] != 1 ||
        w->nb[0] != sizeof(block_q4_0) || x->nb[0] != sizeof(float) ||
        dst->nb[0] != sizeof(float)) return false;

    const unsigned tokens = (unsigned)x->ne[1];
    struct v80_tile *tile = v80_open_tile();
    block_q8_0 activation[V80_HEADS][blocks];
    for (unsigned t = 0; t < tokens; ++t) {
        quantize((float *)((char *)x->data + t*x->nb[1]), activation[t], embedding);
        memset((char *)dst->data + t*dst->nb[1], 0, V80_HEADS*sizeof(float));
    }
    for (unsigned b = 0; b < blocks; ++b) {
        float weight_scale[V80_HEADS];
        for (unsigned h = 0; h < V80_HEADS; ++h) {
            const block_q4_0 *row = (const block_q4_0 *)((char *)w->data + h*w->nb[1]);
            weight_scale[h] = GGML_CPU_FP16_TO_FP32(row[b].d);
            for (unsigned k = 0; k < V80_BLOCK/2; ++k) {
                const uint8_t packed = row[b].qs[k];
                tile->b[k][h] = (packed & 15) - 8;
                tile->b[k + V80_BLOCK/2][h] = (packed >> 4) - 8;
            }
        }
        for (unsigned t = 0; t < tokens; ++t) {
            memcpy(tile->a[t], activation[t][b].qs, V80_BLOCK);
        }
        int64_t start = profile_active ? ggml_time_us() : 0;
        v80_mul_tile(tile, tokens);
        if (profile_active) tile_elapsed_us += ggml_time_us() - start;
        for (unsigned t = 0; t < tokens; ++t) {
            float *out = (float *)((char *)dst->data + t*dst->nb[1]);
            float scale = GGML_CPU_FP16_TO_FP32(activation[t][b].d);
            for (unsigned h = 0; h < V80_HEADS; ++h) {
                out[h] += tile->c[t][h] * weight_scale[h] * scale;
            }
        }
        ++v80_projection_tiles;
    }
#ifdef V80_VERIFY_PROJECTIONS
    // Check every host projection output against the pinned ggml dot product.
    for (unsigned t = 0; t < tokens; ++t) {
        const float *out = (const float *)((const char *)dst->data + t*dst->nb[1]);
        for (unsigned h = 0; h < V80_HEADS; ++h) {
            const void *row = (const char *)w->data + h*w->nb[1];
            float reference;
            ggml_vec_dot_q4_0_q8_0_generic(embedding, &reference, 0, row, 0,
                                          activation[t], 0, 1);
            GGML_ASSERT(fabsf(out[h] - reference) <= 1e-5f * (1 + fabsf(reference)));
        }
    }
#endif
    ++v80_projection_calls;
    v80_close_tile(tile);
    return true;
}
#endif
