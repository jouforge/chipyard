// Exercise the same Gemmini command stream and layout as the Linux Qwen projections.
// The last GiB of native RAM detects DMA address truncation above 4 GiB.
#include "v80-tile.h"

static void print_uart(const char *s) {
    volatile uint32_t *uart = (void *)0x10020000UL;
    uart[6] = (50000000u + 57600u) / 115200u - 1u;
    uart[2] = 1;
    while (*s) {
        while ((int32_t)uart[0] < 0) {}
        uart[0] = *s++;
    }
}

int main(void) {
    uintptr_t status = (3ul << 13) | (3ul << 15);
    __asm__ volatile("csrs mstatus, %0" :: "r"(status) : "memory");
    struct v80_tile *tile = (void *)(0x80000000ul + (31ul << 30));
    for (unsigned t = 0; t < 4; ++t) {
        for (int k = 0; k < V80_BLOCK; ++k) tile->a[t][k] = k - 16 + (int)t;
    }
    for (unsigned h = 0; h < V80_HEADS; ++h) {
        for (int k = 0; k < V80_BLOCK; ++k) tile->b[k][h] = h + 1;
    }
    v80_mul_tile(tile, 4);
    for (unsigned t = 0; t < 4; ++t) {
        for (unsigned h = 0; h < V80_HEADS; ++h) {
            if (tile->c[t][h] != (-16 + 32*(int)t) * ((int)h+1)) {
                print_uart("V80 Gemmini INT8 DMA FAIL\r\n");
                return 1;
            }
        }
    }
    print_uart("V80 Gemmini INT8 DMA PASS\r\n");
    return 0;
}
