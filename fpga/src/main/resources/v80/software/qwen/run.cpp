#include "llama.h"
#include "v80-tile.h"
#include <cinttypes>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using Clock = std::chrono::steady_clock;
static double since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: v80-qwen Qwen3.5-0.8B-Q4_0.gguf\n");
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    // A wrong address translation or truncated accumulator must fail before inference.
    auto *tile = v80_open_tile();
    for (int k = 0; k < V80_BLOCK; ++k) {
        tile->a[0][k] = k - 16;
        for (int h = 0; h < V80_HEADS; ++h) tile->b[k][h] = h + 1;
    }
    v80_mul_tile(tile, 1);
    for (int h = 0; h < V80_HEADS; ++h) if (tile->c[0][h] != -16 * (h+1)) return 10;
    v80_close_tile(tile);
    printf("V80 signed INT8 tile PASS backend=%s\n", v80_tile_backend());
    llama_backend_init();
    auto mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    mp.use_mmap = true;
    mp.use_extra_bufts = false;
    auto *model = llama_model_load_from_file(argv[1], mp);
    if (!model) return 3;
    const auto *vocab = llama_model_get_vocab(model);
    auto cp = llama_context_default_params();
    cp.n_ctx = 64;
    cp.n_batch = 16;
    cp.n_ubatch = 8;
    cp.n_threads = cp.n_threads_batch = 1;
    auto *ctx = llama_init_from_model(model, cp);
    if (!ctx) return 4;
    const char prompt[] = "2+2=";
    std::vector<llama_token> tokens(16);
    const int n = llama_tokenize(vocab, prompt, strlen(prompt), tokens.data(), tokens.size(), true, false);
    if (n < 1 || n > 16) return 5;
    tokens.resize(n);
    printf("PROMPT %s input_ids", prompt);
    for (auto token : tokens) printf(" %d", token);
    puts("");
    for (int step = 0; step < 3; ++step) {
        auto calls = v80_projection_calls;
        auto tiles = v80_projection_tiles;
        auto start = Clock::now();
        if (llama_decode(ctx, llama_batch_get_one(tokens.data(), tokens.size())) != 0) return 6;
        const float *logits = llama_get_logits_ith(ctx, -1);
        const int count = llama_vocab_n_tokens(vocab);
        if (!logits || count <= 0) return 7;
        for (int i = 0; i < count; ++i) if (!std::isfinite(logits[i])) return 8;
        llama_token next = std::max_element(logits, logits + count) - logits;
        char piece[128];
        const int len = llama_token_to_piece(vocab, next, piece, sizeof(piece), 0, true);
        if (len < 0) return 9;
        printf("TOKEN step=%d id=%d piece_hex=", step + 1, next);
        for (int i = 0; i < len; ++i) printf("%02x", static_cast<unsigned char>(piece[i]));
        printf(" forward_s=%.3f projections=%" PRIu64 " tiles=%" PRIu64 "\n",
               since(start), v80_projection_calls - calls, v80_projection_tiles - tiles);
        const int expected[] = {19, 198, 17};
        // The pinned model has 18 recurrent layers and two gate projections per layer.
        if (next != expected[step] || v80_projection_calls - calls != 36 ||
            v80_projection_tiles - tiles != 36 * 32) return 11;
        tokens.assign(1, next);
        if (llama_vocab_is_eog(vocab, next)) break;
    }
    llama_free(ctx);
    llama_model_free(model);
    llama_backend_free();
    puts("QWEN_INFERENCE_DONE");
    return 0;
}
