#include "ggml.h"
#include "gguf.h"
#include "v80-tile.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

static bool pack(std::istream &in, std::ostream &out, const ggml_tensor *w) {
    const bool q4 = w->type == GGML_TYPE_Q4_0;
    const size_t blocks = w->ne[0] / V80_BLOCK;
    const size_t bytes = ggml_type_size(w->type);
    if (bytes != (q4 ? 18u : 34u)) return false;
    std::vector<uint8_t> rows(V80_COLUMNS * blocks * bytes);
    for (int64_t row = 0; row < w->ne[1]; row += V80_COLUMNS) {
        if (!in.read(reinterpret_cast<char *>(rows.data()), rows.size())) return false;
        for (size_t b = 0; b < blocks; ++b) {
            v80_weight_block packed;
            for (int h = 0; h < V80_COLUMNS; ++h) {
                const auto *src = rows.data() + (h * blocks + b) * bytes;
                ggml_fp16_t scale;
                std::memcpy(&scale, src, sizeof(scale));
                packed.scale[h] = ggml_fp16_to_fp32(scale);
                const auto *qs = src + sizeof(scale);
                for (int k = 0; k < V80_BLOCK; ++k) {
                    if (q4) {
                        const auto byte = qs[k % 16];
                        packed.b[k][h] = (k < 16 ? byte & 15 : byte >> 4) - 8;
                    } else {
                        std::memcpy(&packed.b[k][h], qs + k, 1);
                    }
                }
            }
            if (!out.write(reinterpret_cast<const char *>(&packed), sizeof(packed))) return false;
        }
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    ggml_context *tensors = nullptr;
    auto *meta = gguf_init_from_file(argv[1], {true, &tensors});
    if (!meta) return 1;
    std::ifstream in(argv[1], std::ios::binary);
    std::ofstream out(argv[2], std::ios::binary);
    v80_pack_header header{};
    std::memcpy(header.magic, V80_PACK_MAGIC, sizeof(header.magic));
    out.seekp(sizeof(header));
    for (int64_t id = 0; id < gguf_get_n_tensors(meta); ++id) {
        const char *name = gguf_get_tensor_name(meta, id);
        const auto *w = ggml_get_tensor(tensors, name);
        if ((w->type != GGML_TYPE_Q4_0 && w->type != GGML_TYPE_Q8_0) ||
            ggml_n_dims(w) != 2 || w->ne[0] % V80_BLOCK || w->ne[1] % V80_COLUMNS) continue;
        if (header.count == V80_PACK_LIMIT || std::strlen(name) >= sizeof(header.entries[0].name))
            return 1;
        auto &entry = header.entries[header.count++];
        std::strcpy(entry.name, name);
        entry.offset = static_cast<uint64_t>(out.tellp());
        entry.inputs = w->ne[0];
        entry.outputs = w->ne[1];
        in.seekg(gguf_get_data_offset(meta) + gguf_get_tensor_offset(meta, id));
        if (!pack(in, out, w)) return 1;
    }
    out.seekp(0);
    out.write(reinterpret_cast<const char *>(&header), sizeof(header));
    out.close();
    gguf_free(meta);
    ggml_free(tensors);
    std::printf("Packed %u matrices\n", header.count);
    return out.fail() || !header.count;
}
