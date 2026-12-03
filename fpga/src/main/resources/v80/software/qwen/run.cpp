#include "llama.h"
#include "v80-tile.h"
#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;
static double since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

struct Conversation {
    int evaluated = 0;
    llama_token pending = LLAMA_TOKEN_NULL; // Last sampled token has not entered the cache yet.
};

static int generate(llama_context *ctx, const llama_vocab *vocab, Conversation &session,
                    const std::string &prompt, bool append, bool profile, bool regression) {
    const auto received = Clock::now();
    std::vector<llama_token> tokens(llama_n_ctx(ctx));
    int n = llama_tokenize(vocab, prompt.data(), prompt.size(), tokens.data(), tokens.size(), !append, false);
    if (n <= 0 || (append && session.pending == LLAMA_TOKEN_NULL)) return 5;
    tokens.resize(n);
    if (append) tokens.insert(tokens.begin(), session.pending);
    constexpr int output_limit = 3;
    if ((append ? session.evaluated : 0) + tokens.size() + output_limit > llama_n_ctx(ctx)) return 5;
    if (!append && session.evaluated) {
        llama_memory_clear(llama_get_memory(ctx), true);
        session = {};
    }
    printf("PROMPT %s input_ids", prompt.c_str());
    for (auto token : tokens) printf(" %d", token);
    puts("");
    for (int step = 1; step <= output_limit; ++step) {
        const auto packed_calls = v80_packed_calls;
        const auto dispatches = v80_packed_dispatches;
        const auto calls = v80_projection_calls;
        const auto tiles = v80_projection_tiles;
        const auto start = Clock::now();
        if (profile) v80_profile_begin();
        for (size_t offset = 0; offset < tokens.size();) {
            const int batch = std::min<size_t>(tokens.size() - offset, llama_n_batch(ctx));
            if (llama_decode(ctx, llama_batch_get_one(tokens.data() + offset, batch)) != 0) return 6;
            offset += batch;
            session.evaluated += batch;
        }
        const float *logits = llama_get_logits_ith(ctx, -1);
        const int count = llama_vocab_n_tokens(vocab);
        if (!logits || count <= 0) return 7;
        for (int i = 0; i < count; ++i) if (!std::isfinite(logits[i])) return 8;
        llama_token next = std::max_element(logits, logits + count) - logits;
        std::vector<char> piece(128);
        int len = llama_token_to_piece(vocab, next, piece.data(), piece.size(), 0, true);
        if (len < 0) {
            piece.resize(-len);
            len = llama_token_to_piece(vocab, next, piece.data(), piece.size(), 0, true);
        }
        if (len < 0) return 9;
        const double forward_s = since(start);
        const double request_s = since(received);
        printf("TOKEN step=%d id=%d piece_hex=", step, next);
        for (int i = 0; i < len; ++i) printf("%02x", static_cast<unsigned char>(piece[i]));
        printf(" forward_s=%.3f projections=%" PRIu64 " tiles=%" PRIu64 "\n",
               forward_s, v80_projection_calls - calls, v80_projection_tiles - tiles);
        if (v80_packed_calls != packed_calls)
            printf("PACKED step=%d projections=%" PRIu64 " dispatches=%" PRIu64 "\n",
                   step, v80_packed_calls - packed_calls, v80_packed_dispatches - dispatches);
        if (!regression && step == 1) printf("FIRST_TOKEN request_s=%.3f\n", request_s);
        if (profile) v80_profile_report(step);
        const int expected[] = {19, 198, 17};
        if (regression && (next != expected[step-1] || v80_projection_calls - calls != 36 ||
                           v80_projection_tiles - tiles != 36 * 32)) return 11;
        session.pending = next;
        tokens.assign(1, next);
        if (llama_vocab_is_eog(vocab, next)) break;
    }
    return 0;
}

int main(int argc, char **argv) {
    bool resident = false, profile = false;
    for (int i = 1; i < argc - 1; ++i) {
        if (!strcmp(argv[i], "--resident")) resident = true;
        else if (!strcmp(argv[i], "--profile")) profile = true;
        else return 2;
    }
    if (argc < 2 || argv[argc-1][0] == '-') {
        std::fprintf(stderr, "usage: v80-qwen [--resident] [--profile] model.gguf\n");
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    auto *tile = v80_open_tile();
    for (int k = 0; k < V80_BLOCK; ++k) {
        tile->a[0][k] = k - 16;
        for (int h = 0; h < V80_HEADS; ++h) tile->b[k][h] = h + 1;
    }
    v80_mul_tile(tile, 1);
    for (int h = 0; h < V80_HEADS; ++h) if (tile->c[0][h] != -16 * (h+1)) return 10;
    v80_close_tile(tile);
    printf("V80 signed INT8 tile PASS backend=%s\n", v80_tile_backend());
    const char *packed = std::getenv("V80_PACKED_WEIGHTS");
    if (packed && v80_map_weights(packed)) { std::perror("packed weights"); return 12; }
    llama_backend_init();
    auto mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    mp.use_mmap = true;
    mp.use_extra_bufts = false;
    auto *model = llama_model_load_from_file(argv[argc-1], mp);
    if (!model) return 3;
    auto cp = llama_context_default_params();
    cp.n_ctx = 64;
    cp.n_batch = 16;
    cp.n_ubatch = 8;
    cp.n_threads = cp.n_threads_batch = 1;
    auto *ctx = llama_init_from_model(model, cp);
    if (!ctx) return 4;
    const auto *vocab = llama_model_get_vocab(model);
    Conversation session;
    int rc = 0;
    if (resident) {
        puts("QWEN_RESIDENT_READY");
        std::string line;
        while (std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line == "QUIT") break;
            const bool append = line.compare(0, 5, "CONT ") == 0;
            if (!append && line.compare(0, 4, "NEW ") != 0) {
                puts("QWEN_REQUEST_ERROR expected NEW <text>, CONT <text>, or QUIT");
                continue;
            }
            rc = generate(ctx, vocab, session, line.substr(append ? 5 : 4), append, profile, false);
            if (rc == 5) {
                puts("QWEN_REQUEST_ERROR empty input, missing conversation, or context limit");
                rc = 0;
                continue;
            }
            printf("QWEN_REQUEST_DONE rc=%d\n", rc);
            if (rc) break;
        }
    } else {
        rc = generate(ctx, vocab, session, "2+2=", false, profile, true);
    }
    llama_free(ctx);
    llama_model_free(model);
    llama_backend_free();
    if (!rc) puts("QWEN_INFERENCE_DONE");
    return rc;
}
