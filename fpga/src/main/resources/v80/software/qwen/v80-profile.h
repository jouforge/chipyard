#ifndef V80_PROFILE_H
#define V80_PROFILE_H

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Included once by the single-threaded V80 ggml CPU backend.
static const char *const projection_names[] = {
    "ffn_up", "ffn_gate", "ffn_down", "output",
    "attn_qkv", "attn_gate", "ssm_out", "ssm_alpha", "ssm_beta",
    "attn_q", "attn_k", "attn_v", "attn_output",
};
enum { profile_groups = GGML_OP_COUNT + sizeof(projection_names) / sizeof(*projection_names) };
static struct { int64_t us; unsigned calls; } node_times[profile_groups];
static bool profile_active;
static int64_t tile_elapsed_us;

void v80_profile_begin(void) {
    memset(node_times, 0, sizeof(node_times));
    tile_elapsed_us = 0;
    profile_active = true;
}

static unsigned v80_node_group(const struct ggml_tensor *node) {
    if (node->op != GGML_OP_MUL_MAT) return node->op;
    const char *weight = node->src[0]->name;
    if (!strcmp(node->name, "result_output") || !strcmp(weight, "token_embd.weight"))
        weight = "output.weight";
    else if (!strncmp(weight, "blk.", 4)) {
        const char *layer_end = strchr(weight + 4, '.');
        if (layer_end) weight = layer_end + 1;
    }
    for (unsigned i = 0; i < profile_groups - GGML_OP_COUNT; ++i) {
        size_t n = strlen(projection_names[i]);
        if (!strncmp(weight, projection_names[i], n) && !strcmp(weight + n, ".weight"))
            return GGML_OP_COUNT + i;
    }
    return node->op;
}

static void v80_record_node(const struct ggml_tensor *node, int64_t us) {
    unsigned group = v80_node_group(node);
    node_times[group].us += us;
    ++node_times[group].calls;
}

void v80_profile_report(unsigned step) {
    profile_active = false;
    int64_t total_us = 0;
    for (unsigned i = 0; i < profile_groups; ++i) {
        if (!node_times[i].calls) continue;
        const char *name = i < GGML_OP_COUNT ? ggml_op_name((enum ggml_op)i) : projection_names[i-GGML_OP_COUNT];
        printf("OP_TIME step=%u group=%s calls=%u us=%" PRId64 "\n", step, name, node_times[i].calls, node_times[i].us);
        total_us += node_times[i].us;
    }
    // Tile dispatch through completion is a subset of ssm_alpha + ssm_beta.
    printf("OP_TOTAL step=%u node_us=%" PRId64 " tile_call_us=%" PRId64 "\n", step, total_us, tile_elapsed_us);
}
#endif
