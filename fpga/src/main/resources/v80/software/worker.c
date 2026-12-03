// The Linux test uses process-owned memory. The bare-metal diagnostic owns
// the whole DRAM and samples the start and end of every physical GiB.
#include <stdint.h>

#ifdef __linux__
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    const size_t words = 1u << 20;
    volatile uint64_t *buf = malloc(words * sizeof(*buf));
    if (!buf) return 1;
    for (size_t i = 0; i < words; ++i) buf[i] = 33 * i + 11;
    for (size_t i = 0; i < words; ++i) {
        if (buf[i] != 33 * i + 11) {
            fputs("V80 Linux RAM FAIL\n", stderr);
            free((void *)buf);
            return 1;
        }
    }
    free((void *)buf);
    puts("V80 Linux RAM PASS");
    return 0;
}
#else
static void message(const char *s) {
    volatile uint32_t *uart = (void *)0x10020000UL;
    uart[6] = (50000000u + 57600u) / 115200u - 1u;
    uart[2] = 1;
    while (*s) {
        while ((int32_t)uart[0] < 0) {}
        uart[0] = *s++;
    }
}

static volatile uint64_t *sample(unsigned bank, unsigned end) {
    uintptr_t base = 0x80000000UL + ((uintptr_t)bank << 30);
    // The first page of bank zero contains the executing program.
    return (void *)(base + (end ? (1UL << 30) - 8 : bank ? 0 : 0x100000));
}

int main(void) {
    for (unsigned bank = 0; bank < 32; ++bank) {
        *sample(bank, 0) = 0xabcd0000UL + bank;
        *sample(bank, 1) = ~(0xabcd0000UL + bank);
    }
    for (unsigned bank = 0; bank < 32; ++bank) {
        if (*sample(bank, 0) != 0xabcd0000UL + bank ||
            *sample(bank, 1) != ~(0xabcd0000UL + bank)) {
            message("V80 bare RAM FAIL\r\n");
            return 1;
        }
    }
    message("V80 bare RAM PASS\r\n");
    return 0;
}
#endif
